// USB ship systems display for ESP32-3248S035, no external GPIO wiring.
// Libraries: LovyanGFX 1.3+, ArduinoJson 7. Classic ESP32 Dev Module board.
// Resistive touch: hold onboard BOOT for 2 seconds to calibrate, then reconnect.
#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "board_config.h"

class ShipDisplay : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 panel;
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;
  lgfx::Touch_GT911 capacitive;
  lgfx::Touch_XPT2046 resistive;
public:
  ShipDisplay(bool isCapacitive, uint8_t address) {
    { auto c = bus.config();
      c.spi_host = SPI2_HOST; c.spi_mode = 0;
      c.freq_write = 40000000; c.freq_read = 16000000;
      c.spi_3wire = false; c.use_lock = true; c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = LCD_SCLK; c.pin_mosi = LCD_MOSI; c.pin_miso = LCD_MISO;
      c.pin_dc = LCD_DC; bus.config(c); panel.setBus(&bus); }
    { auto c = panel.config();
      c.pin_cs = LCD_CS; c.pin_rst = -1; c.pin_busy = -1;
      c.panel_width = c.memory_width = 320;
      c.panel_height = c.memory_height = 480;
      c.offset_x = c.offset_y = c.offset_rotation = 0;
      c.readable = true; c.invert = false; c.rgb_order = true; c.bus_shared = true;
      panel.config(c); }
    { auto c = light.config(); c.pin_bl = LCD_BL; c.invert = false;
      c.freq = 44100; c.pwm_channel = 7; light.config(c); panel.setLight(&light); }
    if (isCapacitive) {
      auto c = capacitive.config();
      c.x_min = 0; c.x_max = 319; c.y_min = 0; c.y_max = 479;
      c.pin_int = -1; c.bus_shared = false; c.offset_rotation = 0;
      c.i2c_port = 1; c.i2c_addr = address;
      c.pin_sda = TOUCH_SDA; c.pin_scl = TOUCH_SCL; c.freq = 400000;
      capacitive.config(c); panel.setTouch(&capacitive);
    } else {
      auto c = resistive.config();
      c.spi_host = SPI2_HOST; c.freq = 1000000;
      c.pin_sclk = LCD_SCLK; c.pin_mosi = LCD_MOSI; c.pin_miso = LCD_MISO;
      c.pin_cs = TOUCH_CS; c.pin_int = -1; c.bus_shared = true;
      c.x_min = 300; c.x_max = 3900; c.y_min = 300; c.y_max = 3900;
      c.offset_rotation = 0; resistive.config(c); panel.setTouch(&resistive);
    }
    setPanel(&panel);
  }
};

ShipDisplay *lcd = nullptr;
Preferences storage;
bool isCapacitive = false, calibrated = false, usbLinked = false;
bool alarmActive = false, commsAcknowledged = false, touchHeld = false;
bool bootConsumed = false;
int throttle = 0, speed = 0, speedRange = 1;
bool solar = false, boundary = false;
double speedKm = 0, acceleration = 0, altitude = 0, sunDistance = 0, jumpDistance = 0;
double coordX = 0, coordY = 0, coordZ = 0;
String location, jumpTarget, jumpState;
int stickX = 0, stickY = 0, stickTwist = 0, stickSlider = 0;
String page = "overview", message = "SYSTEMS ONLINE", lastEvent = "Waiting for computer";
char hardwareId[17], inputLine[1536];
size_t inputLength = 0;
bool droppingLine = false, dirty = true, layoutDirty = true;
unsigned long lastState = 0, lastHello = 0, bootHeld = 0, colorTestUntil = 0;
const uint16_t BG = 0x08A3, CARD = 0x19C7, FG = 0xEFFF, MUTED = 0xA5D8;
const uint16_t ACCENT = 0x6F1A, ALERT = 0xFC71;

uint8_t probeCapacitive() {
  // Some C boards ground the touch interrupt. Never drive that line.
  pinMode(TOUCH_RESET, OUTPUT); digitalWrite(TOUCH_RESET, LOW); delay(15);
  digitalWrite(TOUCH_RESET, HIGH); delay(100);
  TwoWire probe(1); probe.begin(TOUCH_SDA, TOUCH_SCL, 100000);
  uint8_t found = 0;
  const uint8_t addresses[] = {0x5D, 0x14};
  for (uint8_t address : addresses) {
    probe.beginTransmission(address); probe.write(0x81); probe.write(0x40);
    if (probe.endTransmission(false) == 0 && probe.requestFrom(address, (uint8_t)4) == 4) {
      char id[5] = {0}; for (int i = 0; i < 4; i++) id[i] = probe.read();
      if (id[0] == '9' && id[1] == '1' && id[2] == '1') { found = address; break; }
    }
  }
  probe.end(); return found;
}

void text(const String &value, int x, int y, int size = 2, uint16_t color = FG) {
  lcd->setTextSize(size); lcd->setTextColor(color, BG);
  const int available = max(0, (460 - x) / (6 * size));
  lcd->setCursor(x, y + 5); lcd->print(value.substring(0, available));
}

void field(String value, int width, int x, int y, int size = 2, uint16_t color = FG) {
  while (value.length() < width) value += ' ';
  text(value, x, y, size, color);
}

void drawAction(const char *label) {
  lcd->fillRoundRect(20, 228, 440, 40, 5, 0x226C);
  text(label, 32, 241, 2);
}

void gauge(const char *label, int value, int x) {
  text(label, x, 61, 2, MUTED);
  field(String(value) + "%", 4, x, 94, 4, ACCENT);
  const int filled = 132 * constrain(value, 0, 100) / 100;
  if (filled) lcd->fillRect(x, 138, filled, 10, ACCENT);
  if (filled < 132) lcd->fillRect(x + filled, 138, 132 - filled, 10, CARD);
}

bool cockpitVisible = true;
double radarRangeKm = 0;

void drawPage() {
  lcd->startWrite();
  // Live telemetry overwrites fields in place. Clear only for a layout change.
  if (layoutDirty) lcd->fillScreen(BG);
  text("SHIP SYSTEMS", 16, 12, 2);
  field(usbLinked ? (alarmActive ? "ALARM" : "NORMAL") : "OFFLINE", 7, 348, 12, 2,
       usbLinked ? (alarmActive ? ALERT : ACCENT) : MUTED);
  lcd->drawFastHLine(16, 40, 448, CARD);
  if (page == "overview") {
    gauge("THROTTLE", throttle, 16);
    text("SPEED", 190, 61, 2, MUTED);
    field(solar ? String(speedKm, 3) + " km/s" : String(speed) + " cm/s", 14, 190, 94, 3, ACCENT);
    field(solar ? "Range " + String(speedRange) + "  Accel " + String(acceleration, 2) + " km/s^2" : "", 43, 190, 133, 1, MUTED);
    field(message.substring(0, 28), 28, 16, 171, 2);
    field(lastEvent.substring(0, 42), 42, 16, 203, 1, MUTED);
    drawAction(usbLinked ? "ACKNOWLEDGE ALARM" : "CONNECT COMPUTER FOR ACTIONS");
  } else if (page == "engineering") {
    text("ENGINEERING", 16, 58, 2, ACCENT);
    field("Stick X       " + String(stickX) + "%", 20, 16, 101);
    field("Stick Y       " + String(stickY) + "%", 20, 16, 137);
    field("Twist         " + String(stickTwist) + "%", 20, 16, 173);
    field("Slider        " + String(stickSlider) + "%", 20, 16, 209);
  } else if (page == "comms") {
    text("COMMUNICATIONS", 16, 58, 2, ACCENT); text("INCOMING MESSAGE", 16, 103, 1, MUTED);
    field(message.substring(0, 28), 28, 16, 139, 2);
    field(commsAcknowledged ? "MESSAGE ACKNOWLEDGED" : "AWAITING ACKNOWLEDGMENT", 23, 16, 188, 1, MUTED);
    drawAction(usbLinked ? "ACKNOWLEDGE MESSAGE" : "CONNECT COMPUTER FOR ACTIONS");
  } else if (page == "navigation") {
    if (!usbLinked || !solar) {
      field("Solar System flight required", 35, 16, 68);
    } else {
      field(location + " / " + String(altitude, 0) + " km alt", 37, 16, 59, 1);
      field("Sun " + String(sunDistance, 0) + " km", 37, 16, 83, 1);
      field("X " + String(coordX, 0) + " km", 30, 16, 117);
      field("Y " + String(coordY, 0) + " km", 30, 16, 140);
      field("Radar " + String(radarRangeKm, 0) + " km  (tap)", 38, 16, 163, 1);
      field(boundary ? "Turn toward the flight area" : "Jump to " + jumpTarget + "  " + String(jumpDistance, 0) + " km", 38, 16, 193, 1);
      if (jumpState == "jumping") {
        drawAction("SLIP-SPACE");
      } else {
        lcd->fillRoundRect(20, 228, 212, 40, 5, CARD);
        lcd->fillRoundRect(244, 228, 216, 40, 5, 0x226C);
        text("NEXT TARGET", 32, 241, 2);
        text(jumpState == "armed" ? "PRESS RED BUTTON" : "ARM JUMP", 254, 241, 2);
      }
    }
  } else {
    text("DIAGNOSTICS", 16, 58, 2, ACCENT);
    field(usbLinked ? "USB LINK: CONNECTED" : "USB LINK: WAITING", 19, 16, 98);
    text(String("ID: ") + hardwareId, 16, 134, 1);
    text(String("TOUCH: ") + (isCapacitive ? "GT911 capacitive" : "XPT2046 resistive"), 16, 162, 1);
    text(String("UPTIME: ") + millis() / 1000 + "s  FW: systems_2.5", 16, 189, 1, MUTED);
    drawAction("TEST DISPLAY COLORS");
  }
  const char *pages[] = {"overview", "engineering", "comms", "diagnostics", "navigation"};
  const char *labels[] = {"FLIGHT", "AXES", "COMMS", "DIAG", "NAV"};
  for (int i = 0; i < 5; i++) {
    lcd->fillRect(i * 96, 280, 95, 40, page == pages[i] ? 0x330F : CARD);
    lcd->setTextColor(FG); lcd->setTextSize(2); lcd->setCursor(i * 96 + 9, 291); lcd->print(labels[i]);
  }
  if (!isCapacitive && !calibrated) {
    lcd->fillRect(0, 48, 480, 30, ALERT);
    lcd->setTextSize(2); lcd->setTextColor(BG); lcd->setCursor(6, 55);
    lcd->print("Touch setup: hold BOOT 2 seconds");
  }
  if ((long)(colorTestUntil - millis()) > 0) {
    lcd->fillRect(20, 85, 146, 118, TFT_RED);
    lcd->fillRect(166, 85, 146, 118, TFT_GREEN);
    lcd->fillRect(312, 85, 146, 118, TFT_BLUE);
  }
  lcd->endWrite(); dirty = false; layoutDirty = false;
}

void hello() {
  JsonDocument msg; msg["v"] = 1; msg["type"] = "hello";
  msg["board"] = "ESP32_SYSTEMS"; msg["name"] = DEVICE_NAME;
  msg["uid"] = hardwareId; msg["fw"] = "systems_2.5";
  msg["touch"] = isCapacitive ? "GT911 capacitive" : (calibrated ? "XPT2046 calibrated" : "XPT2046 needs calibration");
  msg["caps"].to<JsonArray>().add("systems");
  serializeJson(msg, Serial); Serial.println();
}

void sendTouch(const char *action, const char *newPage = nullptr) {
  JsonDocument msg; msg["v"] = 1; msg["type"] = "touch";
  msg["board"] = "ESP32_SYSTEMS"; msg["action"] = action;
  if (newPage) msg["page"] = newPage;
  serializeJson(msg, Serial); Serial.println();
}

void processLine() {
  JsonDocument msg;
  if (deserializeJson(msg, inputLine, inputLength) || (msg["v"] | 0) != 1) return;
  if (strcmp(msg["type"] | "", "hello") == 0) { hello(); return; }
  if (strcmp(msg["type"] | "", "state") != 0 ||
      strcmp(msg["id"] | "", "panel_5_3in_screen_1") != 0 || !msg["state"].is<JsonObject>()) return;
  JsonObject state = msg["state"];
  const bool visible = state["dashboard"] | true;
  const double range = state["radar_range_km"] | 0.0;
  if (visible != cockpitVisible) {
    cockpitVisible = visible;
    lcd->setBrightness(visible ? 180 : 0);
    dirty = layoutDirty = true;
  }
  dirty |= radarRangeKm != range;
  radarRangeKm = range;
  int velocity = max(0, state["speed"] | 0);
  int x = constrain(state["stick_x"] | 0, -100, 100);
  int y = constrain(state["stick_y"] | 0, -100, 100);
  int twist = constrain(state["stick_twist"] | 0, -100, 100);
  int slider = constrain(state["stick_slider"] | 0, 0, 100);
  int t = constrain(state["throttle"] | 0, 0, 100);
  bool a = state["alarm"] | false, ack = state["comms_acknowledged"] | false;
  String m = state["message"] | "", e = state["last_event"] | "";
  String p = state["panel_page"] | "overview";
  if (p != "overview" && p != "engineering" && p != "comms" && p != "diagnostics" && p != "navigation") p = "overview";
  const bool incomingSolar = state["speed_km_s"].is<double>();
  const double newSpeed = state["speed_km_s"] | 0.0;
  const double newAcceleration = state["accel_km_s2"] | 0.0;
  const int newRange = state["speed_range"] | 1;
  const double newAltitude = state["altitude_km"] | 0.0;
  const double newSun = state["sun_distance_km"] | 0.0;
  const double newJump = state["jump_distance_km"] | 0.0;
  const double newX = state["x_km"] | 0.0, newY = state["y_km"] | 0.0, newZ = state["z_km"] | 0.0;
  const bool newBoundary = state["flight_boundary"] | false;
  const String newLocation = state["location"] | "", newTarget = state["jump_target"] | "", newState = state["jump_state"] | "";
  layoutDirty |= page != p || solar != incomingSolar;
  dirty |= layoutDirty || abs(speedKm - newSpeed) >= 0.0005 || abs(acceleration - newAcceleration) >= 0.005 ||
           speedRange != newRange || (p == "navigation" && (abs(altitude - newAltitude) >= 0.5 ||
           abs(sunDistance - newSun) >= 0.5 || abs(jumpDistance - newJump) >= 0.5 || abs(coordX - newX) >= 0.5 ||
           abs(coordY - newY) >= 0.5 || abs(coordZ - newZ) >= 0.5 || boundary != newBoundary ||
           location != newLocation || jumpTarget != newTarget || jumpState != newState));
  solar = incomingSolar; speedKm = newSpeed; acceleration = newAcceleration; speedRange = newRange;
  altitude = newAltitude; sunDistance = newSun; jumpDistance = newJump;
  coordX = newX; coordY = newY; coordZ = newZ; boundary = newBoundary;
  location = newLocation; jumpTarget = newTarget; jumpState = newState;
  dirty |= !usbLinked || speed != velocity || stickX != x || stickY != y || stickTwist != twist ||
           stickSlider != slider || throttle != t || alarmActive != a ||
           commsAcknowledged != ack || message != m || lastEvent != e || page != p;
  speed = velocity; stickX = x; stickY = y; stickTwist = twist; stickSlider = slider;
  throttle = t; alarmActive = a; commsAcknowledged = ack;
  message = m; lastEvent = e; page = p; usbLinked = true; lastState = millis();
  Serial.println("{\"v\":1,\"type\":\"ack\",\"id\":\"panel_5_3in_screen_1\"}");
}

void calibrate() {
  lcd->setBrightness(180);
  uint16_t data[8];
  lcd->fillScreen(BG); text("Touch each target as it appears", 12, 145, 2);
  lcd->calibrateTouch(data, uint16_t(TFT_WHITE), BG, 15);
  storage.putBytes("cal", data, sizeof(data));
  calibrated = true; dirty = layoutDirty = true; touchHeld = true;
  // Discard commands accumulated during calibration; do not replay actions.
  while (Serial.available()) Serial.read();
  inputLength = 0; droppingLine = false; usbLinked = false; hello();
}

void setup() {
  Serial.begin(115200); pinMode(0, INPUT_PULLUP);
  snprintf(hardwareId, sizeof(hardwareId), "%012llX", (unsigned long long)ESP.getEfuseMac());
  uint8_t address = TOUCH_VARIANT == 2 ? 0 : probeCapacitive();
  isCapacitive = TOUCH_VARIANT == 1 || address != 0;
  lcd = new ShipDisplay(isCapacitive, address ? address : 0x5D);
  lcd->init(); lcd->setRotation(SCREEN_ROTATION); lcd->setBrightness(180);
  storage.begin("ship-touch", false);
  if (!isCapacitive) {
    uint16_t data[8];
    if (storage.getBytesLength("cal") == sizeof(data)) {
      storage.getBytes("cal", data, sizeof(data)); lcd->setTouchCalibrate(data); calibrated = true;
    }
  } else calibrated = true;
  drawPage(); hello();
}

void loop() {
  for (int n = 0; Serial.available() && n < 384; n++) {
    char ch = Serial.read();
    if (ch == '\n') {
      if (!droppingLine && inputLength) { inputLine[inputLength] = '\0'; processLine(); }
      inputLength = 0; droppingLine = false;
    } else if (ch != '\r' && !droppingLine) {
      if (inputLength < sizeof(inputLine) - 1) inputLine[inputLength++] = ch;
      else { inputLength = 0; droppingLine = true; }
    }
  }
  if (!isCapacitive && digitalRead(0) == LOW && !bootConsumed) {
    if (!bootHeld) bootHeld = millis();
    if (millis() - bootHeld > 2000) { bootConsumed = true; calibrate(); lcd->setBrightness(cockpitVisible ? 180 : 0); bootHeld = 0; }
  } else if (digitalRead(0) == HIGH) { bootHeld = 0; bootConsumed = false; }
  int32_t x, y;
  bool touched = calibrated && lcd->getTouch(&x, &y);
  if (touched && !touchHeld && cockpitVisible) {
    if (page == "navigation" && usbLinked && y >= 155 && y < 190) sendTouch("radar_range");
    if (y >= 280 && y < 320 && x >= 0 && x < 480) {
      const char *pages[] = {"overview", "engineering", "comms", "diagnostics", "navigation"};
      dirty |= page != pages[x / 96];
      layoutDirty |= page != pages[x / 96];
      page = pages[x / 96];
      if (usbLinked) sendTouch("page", page.c_str());
    } else if (x >= 20 && x < 460 && y >= 228 && y < 268) {
      if (page == "overview" && usbLinked) sendTouch("ack_alarm");
      if (page == "comms" && usbLinked) sendTouch("ack_message");
      if (page == "navigation" && usbLinked && solar && jumpState != "jumping") {
        sendTouch(x < 238 ? "next_target" : jumpState == "armed" ? "confirm_jump" : "select_jump");
      }
      if (page == "diagnostics") { colorTestUntil = millis() + 2000; dirty = true; }
    }
  }
  touchHeld = touched;
  if (usbLinked && millis() - lastState > 3000) { usbLinked = false; cockpitVisible = true; lcd->setBrightness(180);
    throttle = speed = stickX = stickY = stickTwist = stickSlider = 0;
    alarmActive = commsAcknowledged = solar = boundary = false;
    speedKm = acceleration = altitude = sunDistance = jumpDistance = radarRangeKm = 0;
    coordX = coordY = coordZ = 0; speedRange = 1;
    location = jumpTarget = jumpState = "";
    message = "STANDALONE"; lastEvent = "Waiting for computer";
    dirty = layoutDirty = true; }
  static unsigned long lastSecond = 0;
  if (millis() - lastSecond >= 1000) { lastSecond = millis(); if (page == "diagnostics") dirty = true; }
  if (colorTestUntil && (long)(millis() - colorTestUntil) >= 0) { colorTestUntil = 0; dirty = layoutDirty = true; }
  if (dirty) drawPage();
  if (millis() - lastHello >= 1000) { lastHello = millis(); hello(); }
  delay(5);
}
