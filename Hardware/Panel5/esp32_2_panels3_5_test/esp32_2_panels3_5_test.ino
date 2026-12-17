// ESP32_2 standalone test, Panels 3 and 5. December 4 wiring workbook.
// USB Serial Monitor: 115200 baud. OLED library: U8g2.
// Lamp GPIOs drive the active-high MOSFET trigger inputs.
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

constexpr uint8_t OLED_SDA = 21;
constexpr uint8_t OLED_SCL = 22;
constexpr uint8_t PANEL5_SMALL_LIGHTS[] = {19, 23, 16, 17};
constexpr uint8_t PANEL5_LARGE_LIGHT = 26;
constexpr uint8_t PANEL3_LIGHTS[] = {13, 14, 18};
constexpr uint8_t PANEL5_ANALOG_PINS[] = {36, 34, 35};  // Dial (VP), sliders 1 and 2
constexpr unsigned long DEBOUNCE_MS = 30;
constexpr unsigned long SAMPLE_MS = 100;

struct SwitchInput {
  uint8_t pin;
  bool raw = false;
  bool on = false;
  unsigned long changedAt = 0;
};

SwitchInput panel5Button{25};
SwitchInput panel5Rocker{27};
bool smallLightsOn = false;
bool oledFound = false;
unsigned long lastSample = 0;
int lastOLEDReadings[] = {-1, -1, -1};

U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, OLED_SCL, OLED_SDA);

void setupOutput(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

bool updateSwitch(SwitchInput &input, unsigned long now) {
  const bool raw = digitalRead(input.pin) == LOW;
  if (raw != input.raw) {
    input.raw = raw;
    input.changedAt = now;
  }
  if (raw == input.on || now - input.changedAt < DEBOUNCE_MS) return false;
  input.on = raw;
  return true;
}

int readAnalog(uint8_t pin) {
  unsigned sum = 0;
  for (unsigned sample = 0; sample < 8; ++sample) sum += analogRead(pin);
  return sum / 8;
}

void setupOLED() {
  Wire.begin(OLED_SDA, OLED_SCL, 100000);
  for (uint8_t address = 0x3C; address <= 0x3D; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      oled.setI2CAddress(address << 1);
      oled.setBusClock(100000);
      oled.begin();
      oledFound = true;
      Serial.printf("Panel 5 OLED responded at 0x%02X\n", static_cast<unsigned>(address));
      return;
    }
  }
  Serial.println("No OLED response at 0x3C or 0x3D. Light controls are active.");
}

void updateAnalogReadings() {
  if (oledFound) {
    int values[3];
    bool changed = false;
    for (unsigned i = 0; i < 3; ++i) {
      values[i] = readAnalog(PANEL5_ANALOG_PINS[i]);
      changed |= values[i] != lastOLEDReadings[i];
      lastOLEDReadings[i] = values[i];
    }
    if (changed) {
      const char *labels[] = {"Dial", "Slider 1", "Slider 2"};
      oled.clearBuffer();
      oled.setFont(u8g2_font_6x10_tf);
      oled.drawStr(0, 10, "PANEL 5  ADC 0-4095");
      for (unsigned i = 0; i < 3; ++i) {
        char line[24];
        snprintf(line, sizeof(line), "%-8s %4d", labels[i], values[i]);
        oled.drawStr(0, 26 + 16 * i, line);
      }
      oled.sendBuffer();
    }
  }
}

void setup() {
  for (uint8_t pin : PANEL5_SMALL_LIGHTS) setupOutput(pin);
  setupOutput(PANEL5_LARGE_LIGHT);
  for (uint8_t pin : PANEL3_LIGHTS) setupOutput(pin);

  pinMode(panel5Button.pin, INPUT_PULLUP);
  pinMode(panel5Rocker.pin, INPUT_PULLUP);

  analogReadResolution(12);
  for (uint8_t pin : PANEL5_ANALOG_PINS) analogSetPinAttenuation(pin, ADC_11db);

  Serial.begin(115200);
  Serial.println("ESP32_2: Panels 3 and 5 bench test");
  setupOLED();
  updateAnalogReadings();
}

void loop() {
  const unsigned long now = millis();
  if (updateSwitch(panel5Button, now) && panel5Button.on) {
    smallLightsOn = !smallLightsOn;
    for (uint8_t pin : PANEL5_SMALL_LIGHTS) digitalWrite(pin, smallLightsOn ? HIGH : LOW);
    for (uint8_t pin : PANEL3_LIGHTS) digitalWrite(pin, smallLightsOn ? HIGH : LOW);
    Serial.printf("Panel 5 Button 1: all seven 6mm lights %s\n", smallLightsOn ? "ON" : "OFF");
  }
  if (updateSwitch(panel5Rocker, now)) {
    digitalWrite(PANEL5_LARGE_LIGHT, panel5Rocker.on ? HIGH : LOW);
    Serial.printf("Panel 5 rocker: 22mm light %s\n", panel5Rocker.on ? "ON" : "OFF");
  }
  if (now - lastSample >= SAMPLE_MS) {
    lastSample = now;
    updateAnalogReadings();
  }
  delay(2);
}
