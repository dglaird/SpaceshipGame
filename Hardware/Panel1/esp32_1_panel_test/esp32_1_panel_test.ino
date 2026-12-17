// ESP32_1 bench test for Panel 1 and the Panel 6 SSD1309 OLED.
// Rocker NO to input, COM to GND. Each lamp pin drives its MOSFET PWM+.
// Power the lamps from the separate fused 12V supply per the wiring guide.
// OLED: D21 SDA, D22 SCL, D23 RES, 3V3 VCC, GND.
// Arduino library: U8g2. Serial Monitor: 115200 baud.
#include <Wire.h>
#include <U8g2lib.h>

constexpr uint8_t SDA_PIN = 21;
constexpr uint8_t SCL_PIN = 22;
constexpr uint8_t RESET_PIN = 23;
constexpr unsigned long DEBOUNCE_MS = 30;

struct Channel {
  uint8_t rockerPin;
  uint8_t lampPin;
  bool lastReading = false;
  bool on = false;
  unsigned long changedAt = 0;
};

Channel channels[] = {{32, 13}, {33, 14}, {25, 18}, {27, 19}, {4, 26}};

U8G2_SSD1309_128X64_NONAME2_F_HW_I2C oled(U8G2_R0, RESET_PIN, SCL_PIN, SDA_PIN);
bool screenFound = false;

bool beginScreen() {
  pinMode(RESET_PIN, OUTPUT);
  digitalWrite(RESET_PIN, LOW);
  delay(10);
  digitalWrite(RESET_PIN, HIGH);
  delay(25);
  Wire.begin(SDA_PIN, SCL_PIN, 100000);

  for (uint8_t address = 0x3C; address <= 0x3D; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      oled.setI2CAddress(address << 1);
      oled.setBusClock(100000);
      oled.begin();
      Serial.printf("Panel 6 OLED responded at 0x%02X\n", static_cast<unsigned>(address));
      return true;
    }
  }
  Serial.println("OLED missing at 0x3C and 0x3D. Lamps and serial test are active.");
  return false;
}

void showStates() {
  if (screenFound) {
    oled.clearBuffer();
    oled.setFont(u8g2_font_6x10_tf);
    oled.drawStr(0, 9, "PANEL 1 ROCKERS");
  }

  unsigned index = 0;
  for (const Channel &channel : channels) {
    char label[24];
    snprintf(label, sizeof(label), "Rocker %u: %s", ++index, channel.on ? "ON" : "OFF");
    Serial.println(label);
    if (screenFound) {
      oled.drawStr(0, 11 + 10 * index, label);
    }
  }

  if (screenFound) {
    oled.sendBuffer();
  }
}

void setup() {
  for (Channel &channel : channels) {
    pinMode(channel.lampPin, OUTPUT);
    digitalWrite(channel.lampPin, LOW);
    pinMode(channel.rockerPin, INPUT_PULLUP);
  }

  Serial.begin(115200);
  screenFound = beginScreen();

  // Start debouncing from the current switch positions; leave lamps off
  // until an ON position has held steady.
  for (Channel &channel : channels) {
    channel.lastReading = digitalRead(channel.rockerPin) == LOW;
    channel.changedAt = millis();
  }
  showStates();
}

void loop() {
  const unsigned long now = millis();
  bool anyChanged = false;

  for (Channel &channel : channels) {
    const bool reading = digitalRead(channel.rockerPin) == LOW;
    if (reading != channel.lastReading) {
      channel.lastReading = reading;
      channel.changedAt = now;
    }
    if (reading != channel.on && now - channel.changedAt >= DEBOUNCE_MS) {
      channel.on = reading;
      digitalWrite(channel.lampPin, channel.on ? HIGH : LOW);
      anyChanged = true;
    }
  }

  if (anyChanged) {
    showStates();
  }
  delay(2);
}
