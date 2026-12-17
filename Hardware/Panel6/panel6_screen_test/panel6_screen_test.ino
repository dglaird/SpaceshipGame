// ESP32_1 / panel_6_2in_screen_1: 2.4-inch SSD1309 I2C OLED.
// SDA -> D21, SCL -> D22, RES -> D23, VCC -> 3V3, GND -> GND.
// Library: U8g2. Open Serial Monitor at 115200 baud.
#include <Wire.h>
#include <U8g2lib.h>

constexpr uint8_t SDA_PIN = 21;
constexpr uint8_t SCL_PIN = 22;
constexpr uint8_t RESET_PIN = 23;

U8G2_SSD1309_128X64_NONAME2_F_HW_I2C oled(U8G2_R0, RESET_PIN, SCL_PIN, SDA_PIN);
bool screenFound = false;
unsigned long seconds = 0;

void setup() {
  Serial.begin(115200);
  pinMode(RESET_PIN, OUTPUT);
  digitalWrite(RESET_PIN, LOW);
  delay(10);
  digitalWrite(RESET_PIN, HIGH);
  delay(25);
  Wire.begin(SDA_PIN, SCL_PIN, 100000);

  for (uint8_t address = 0x3C; address <= 0x3D; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      Serial.printf("SSD1309 test: I2C response at 0x%02X\n", static_cast<unsigned>(address));
      oled.setI2CAddress(address << 1);  // U8g2 expects the shifted address.
      oled.setBusClock(100000);
      oled.begin();
      screenFound = true;
      break;
    }
  }
}

void loop() {
  if (!screenFound) {
    Serial.println("No device at 0x3C or 0x3D. Check wiring and I2C mode, then reset ESP32_1.");
    delay(2000);
    return;
  }

  char counter[24];
  snprintf(counter, sizeof(counter), "Count: %lu", seconds++);
  oled.clearBuffer();
  oled.drawFrame(0, 0, 128, 64);
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(8, 17, "PANEL 6 OLED TEST");
  oled.drawStr(8, 33, "ESP32_1 / SSD1309");
  oled.drawStr(8, 50, counter);
  oled.sendBuffer();
  Serial.println(counter);
  delay(1000);
}
