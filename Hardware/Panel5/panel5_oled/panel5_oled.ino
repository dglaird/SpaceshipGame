// One SH1106 I2C OLED directly connected to a classic ESP32-WROOM board.
// GND -> GND, VCC -> 3V3, SCK/SCL -> GPIO22, SDA -> GPIO21.
// Normally-open button: one contact -> GPIO25 (D25), other contact -> GND.
// 12V lamp via MOSFET module: GPIO26 -> PWM+, ESP32 GND -> module signal GND.
// Lamp and module DC power use the separate fused 12V supply, never ESP32 power.
// GREEN GPIO26 -> PWM+; BLACK GND -> signal GND / adapter negative.
// RED fused +12V -> DC+, RED OUT+ -> X1; YELLOW OUT- -> X2 (switched return).
// Install U8g2 by oliver and ArduinoJson 7 by Benoit Blanchon.
#include <Wire.h>
#include <U8g2lib.h>
#include <ArduinoJson.h>

U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, 22, 21);
const char *SCREEN_ID = "panel_5_1in_screen_1";
const char *LAMP_ID = "panel_5_22mm_light_1";
const char *DEVICE_NAME = "Console Controls"; // Friendly firmware name; role stays ESP32_2.
const int BUTTON_PIN = 25;
const int LAMP_PIN = 26;
bool lampOn = false;
const unsigned long DEBOUNCE_MS = 30;
int lastRawButton = HIGH;
int stableButton = HIGH;
unsigned long lastButtonChange = 0;
unsigned long buttonPresses = 0;
char inputLine[1024];
size_t inputLength = 0;
bool droppingLine = false;
bool screenFound = false;
bool hadDisplay = false;
bool linkLost = false;
unsigned long lastDisplay = 0;
unsigned long lastHello = 0;

void showStatus(const char *first, const char *second) {
  if (!screenFound) return;
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 12, first);
  oled.drawStr(0, 28, second);
  oled.sendBuffer();
}

void hello() {
  JsonDocument msg;
  msg["v"] = 1;
  msg["type"] = "hello";
  msg["board"] = "ESP32_2";
  msg["name"] = DEVICE_NAME;
  char uid[17];
  snprintf(uid, sizeof(uid), "%012llX", (unsigned long long)ESP.getEfuseMac());
  msg["uid"] = uid;
  msg["fw"] = "panel5_oled_button_lamp_1.6";
  JsonArray caps = msg["caps"].to<JsonArray>();
  if (screenFound) caps.add("oled");
  caps.add("lamp");
  serializeJson(msg, Serial);
  Serial.println();
}

void errorMessage(const char *message) {
  JsonDocument msg;
  msg["v"] = 1;
  msg["type"] = "error";
  msg["message"] = message;
  serializeJson(msg, Serial);
  Serial.println();
}

void processLine() {
  JsonDocument msg;
  if (deserializeJson(msg, inputLine, inputLength)) {
    errorMessage("Invalid JSON");
    return;
  }
  if ((msg["v"] | 0) != 1) return;
  const char *type = msg["type"] | "";
  if (strcmp(type, "hello") == 0) { hello(); return; }
  if (strcmp(type, "display") != 0) return;
  if (!screenFound) { errorMessage("No OLED at 0x3C or 0x3D"); return; }
  if (strcmp(msg["id"] | "", SCREEN_ID) != 0) {
    errorMessage("Wrong screen ID"); return;
  }
  if (!msg["lines"].is<JsonArray>()) {
    errorMessage("Expected lines array"); return;
  }
  if (!msg["lamp"].isNull()) {
    if (!msg["lamp"].is<JsonObject>() || strcmp(msg["lamp"]["id"] | "", LAMP_ID) != 0 ||
        !msg["lamp"]["on"].is<bool>()) {
      lampOn = false; digitalWrite(LAMP_PIN, LOW);
      errorMessage("Invalid lamp command; output off"); return;
    }
    lampOn = msg["lamp"]["on"].as<bool>();
  } else {
    // Compatibility with earlier simulator versions; absent alarm defaults OFF.
    lampOn = msg["alarm"] | false;
  }
  digitalWrite(LAMP_PIN, lampOn ? HIGH : LOW);
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  if (msg["speed_km_s"].is<double>()) {
    String range = "RANGE " + String(msg["speed_range"] | 1);
    String throttle = "THROTTLE " + String(msg["throttle"] | 0) + "%";
    String speed = String(msg["speed_km_s"].as<double>(), 3) + " km/s";
    oled.drawStr(0, 15, range.c_str());
    oled.drawStr(0, 35, throttle.c_str());
    oled.drawStr(0, 55, speed.c_str());
  } else if (msg["throttle"].is<int>() && msg["speed"].is<int>()) {
    String throttleText = "THROTTLE " + String(msg["throttle"].as<int>()) + "%";
    String speedText = String(msg["speed"].as<int>()) + " cm/s";
    oled.drawStr(0, 19, throttleText.c_str());
    oled.drawStr(0, 41, "SPEED");
    oled.drawStr(0, 58, speedText.c_str());
  } else {
    int y = 10;
    for (JsonVariant line : msg["lines"].as<JsonArray>()) {
      if (y > 64) break;
      oled.drawStr(0, y, line.as<const char *>() ? line.as<const char *>() : "");
      y += 10;
    }
  }
  oled.sendBuffer();
  hadDisplay = true;
  linkLost = false;
  lastDisplay = millis();
  JsonDocument ack;
  ack["v"] = 1;
  ack["type"] = "ack";
  ack["id"] = SCREEN_ID;
  ack["lamp_on"] = lampOn;
  serializeJson(ack, Serial);
  Serial.println();
}

void setup() {
  digitalWrite(LAMP_PIN, LOW);
  pinMode(LAMP_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.begin(115200);
  Wire.begin(21, 22);
  for (uint8_t address : {uint8_t(0x3C), uint8_t(0x3D)}) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      oled.setI2CAddress(address << 1);
      screenFound = true;
      break;
    }
  }
  if (screenFound) {
    oled.begin();
    showStatus("CONSOLE CONTROLS", "Waiting for simulator");
  }
  hello();
  lastHello = millis();
}

void loop() {
  // Bound serial work so a busy connection cannot starve button/watchdog checks.
  for (int count = 0; count < 256 && Serial.available(); ++count) {
    char c = char(Serial.read());
    if (c == '\n') {
      if (!droppingLine && inputLength) processLine();
      inputLength = 0;
      droppingLine = false;
    } else if (c != '\r' && !droppingLine) {
      if (inputLength < sizeof(inputLine) - 1) {
        inputLine[inputLength++] = c;
        inputLine[inputLength] = '\0';
      } else {
        inputLength = 0;
        droppingLine = true;
        errorMessage("Input too long");
      }
    }
  }
  unsigned long now = millis();
  int raw = digitalRead(BUTTON_PIN);
  if (raw != lastRawButton) {
    lastRawButton = raw;
    lastButtonChange = now;
  }
  if (now - lastButtonChange >= DEBOUNCE_MS && raw != stableButton) {
    stableButton = raw;
    if (stableButton == LOW) {
      ++buttonPresses;
      JsonDocument event;
      event["v"] = 1;
      event["type"] = "input";
      event["board"] = "ESP32_2";
      event["id"] = "panel_5_16mm_button_1";
      event["event"] = "press";
      event["count"] = buttonPresses;
      serializeJson(event, Serial);
      Serial.println();
    }
  }
  if (hadDisplay && !linkLost && now - lastDisplay > 3000) {
    lampOn = false;
    digitalWrite(LAMP_PIN, LOW);
    linkLost = true;
    showStatus("SIMULATOR OFFLINE", "Light output OFF");
  }
  if (now - lastHello >= 2000) {
    hello();
    lastHello = now;
  }
}
