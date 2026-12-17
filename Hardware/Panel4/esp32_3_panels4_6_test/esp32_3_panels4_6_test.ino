// Panels 4 and 6 stand-alone ESP32_3 test, December 4 wiring workbook.
// USB Serial Monitor: 115200 baud. No simulator required. Panel 4 OLED uses U8g2.
// Lamp outputs are active-high signals to the MOSFET modules.
// The large button's switch contact is on ESP32_4.
// On ESP32_3, the small Button 4 toggles the large button's lamp.

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

constexpr uint8_t SLIDER_PIN = 39;  // VN
constexpr uint8_t RED_LAMP_PIN = 27;
constexpr uint8_t BUTTON_4_PIN = 17;  // TX2

constexpr uint8_t PANEL4_ROCKER = 25;
constexpr uint8_t PANEL4_LIGHTS[] = {13, 14};
constexpr uint8_t PANEL4_DIAL = 32;
constexpr uint8_t OLED_SDA = 21;
constexpr uint8_t OLED_SCL = 22;

constexpr unsigned ADC_MAX = 4095;
constexpr bool TOP_IS_HIGH = true;
constexpr unsigned TOP_THRESHOLD = 4000;
constexpr unsigned long DEBOUNCE_MS = 30;
constexpr unsigned long SLIDER_SAMPLE_MS = 20;
constexpr unsigned long REPORT_MS = 250;

struct Channel {
  uint8_t buttonPin;
  uint8_t lightPin;
  bool lastReading = false;
  bool pressed = false;
  bool lightOn = false;
  unsigned long changedAt = 0;
};

Channel channels[] = {
  {5, 18},             // Button 1
  {4, 19},             // Button 2
  {16, 23},            // Button 3 (RX2)
  {BUTTON_4_PIN, 26},  // Button 4 (TX2)
};

U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, OLED_SCL, OLED_SDA);
bool oledFound = false;
bool panel4RockerRaw = false;
bool panel4RockerOn = false;
unsigned long panel4RockerChangedAt = 0;

unsigned sliderRaw = 0;
bool sliderAtTop = false;
bool redLampOn = false;
unsigned long lastSample = 0;
unsigned long lastReport = 0;

void configureOutput(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

unsigned readAverage(uint8_t pin) {
  unsigned sum = 0;
  for (unsigned i = 0; i < 8; ++i) sum += analogRead(pin);
  return sum / 8;
}

void setupPanel4OLED() {
  Wire.begin(OLED_SDA, OLED_SCL, 100000);
  for (uint8_t address = 0x3C; address <= 0x3D; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      oled.setI2CAddress(address << 1);
      oled.setBusClock(100000);
      oled.begin();
      oledFound = true;
      Serial.printf("Panel 4 OLED responded at 0x%02X\n", static_cast<unsigned>(address));
      return;
    }
  }
  Serial.println("Panel 4 OLED did not respond at 0x3C or 0x3D. Serial readings are active.");
}

void reportPanel4() {
  const unsigned dial = readAverage(PANEL4_DIAL);

  Serial.printf("P4 Dial %u | Rocker/lights %s\n", dial,
                panel4RockerOn ? "ON" : "OFF");
  if (!oledFound) return;

  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 10, "PANEL 4  ADC 0-4095");
  char line[24];
  snprintf(line, sizeof(line), "Dial %u", dial);
  oled.drawStr(0, 30, line);
  snprintf(line, sizeof(line), "Lights %s", panel4RockerOn ? "ON" : "OFF");
  oled.drawStr(0, 50, line);
  oled.sendBuffer();
}

void setup() {
  configureOutput(RED_LAMP_PIN);

  for (Channel &channel : channels) {
    configureOutput(channel.lightPin);
    pinMode(channel.buttonPin, INPUT_PULLUP);
  }

  for (uint8_t pin : PANEL4_LIGHTS) configureOutput(pin);
  pinMode(PANEL4_ROCKER, INPUT_PULLUP);

  analogReadResolution(12);
  analogSetPinAttenuation(PANEL4_DIAL, ADC_11db);
  analogSetPinAttenuation(SLIDER_PIN, ADC_11db);

  Serial.begin(115200);
  Serial.println("ESP32_3 Panels 4 and 6 test");
  setupPanel4OLED();
  Serial.println("Button 4 toggles Light 4 and the big red lamp");
  Serial.printf("Slider VN/GPIO39; top=%s ADC; threshold=%u\n",
                TOP_IS_HIGH ? "high" : "low", TOP_THRESHOLD);
}

void loop() {
  const unsigned long now = millis();
  unsigned index = 0;

  for (Channel &channel : channels) {
    ++index;
    const bool reading = digitalRead(channel.buttonPin) == LOW;

    if (reading != channel.lastReading) {
      channel.lastReading = reading;
      channel.changedAt = now;
    }

    if (reading != channel.pressed && now - channel.changedAt >= DEBOUNCE_MS) {
      channel.pressed = reading;

      if (channel.pressed) {
        channel.lightOn = !channel.lightOn;
        digitalWrite(channel.lightPin, channel.lightOn ? HIGH : LOW);

        if (channel.buttonPin == BUTTON_4_PIN) {
          redLampOn = channel.lightOn;
          digitalWrite(RED_LAMP_PIN, redLampOn ? HIGH : LOW);
        }
      }

      Serial.printf("Button %u %s | Light %u %s | Red lamp %s\n",
                    index, channel.pressed ? "PRESSED" : "RELEASED",
                    index, channel.lightOn ? "ON" : "OFF",
                    redLampOn ? "ON" : "OFF");
    }
  }

  const bool rockerReading = digitalRead(PANEL4_ROCKER) == LOW;
  if (rockerReading != panel4RockerRaw) {
    panel4RockerRaw = rockerReading;
    panel4RockerChangedAt = now;
  }
  if (rockerReading != panel4RockerOn && now - panel4RockerChangedAt >= DEBOUNCE_MS) {
    panel4RockerOn = rockerReading;
    for (uint8_t pin : PANEL4_LIGHTS) digitalWrite(pin, panel4RockerOn ? HIGH : LOW);
  }

  if (now - lastSample >= SLIDER_SAMPLE_MS) {
    lastSample = now;
    sliderRaw = readAverage(SLIDER_PIN);
    const unsigned towardTop = TOP_IS_HIGH ? sliderRaw : ADC_MAX - sliderRaw;
    sliderAtTop = towardTop >= TOP_THRESHOLD;
  }

  if (now - lastReport >= REPORT_MS) {
    lastReport = now;
    Serial.printf("Slider %u/%u | Top %s | Red lamp %s",
                  sliderRaw, ADC_MAX, sliderAtTop ? "YES" : "NO",
                  redLampOn ? "ON" : "OFF");

    index = 0;
    for (const Channel &channel : channels) {
      ++index;
      Serial.printf(" | B%u %s / L%u %s",
                    index, channel.pressed ? "DOWN" : "UP",
                    index, channel.lightOn ? "ON" : "OFF");
    }
    Serial.println();
    reportPanel4();
  }

  delay(2);
}
