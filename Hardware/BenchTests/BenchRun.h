#pragma once

static void send(JsonDocument &packet) {
  packet["v"] = 1;
  packet["board"] = BOARD;
  serializeJson(packet, Serial);
  Serial.println();
}

bool screenFound = false;
bool online = false;
bool lampCommand = false;
int throttle = 0;
int speed = 0;
unsigned long lastDisplay = 0;
unsigned long lastHello = 0;
unsigned long lastReport = 0;

void hello() {
  JsonDocument packet;
  packet["type"] = "hello";
  packet["name"] = NAME;
  packet["fw"] = "cockpit_bench_1";
  char uid[17];
  snprintf(uid, sizeof(uid), "%012llX", (unsigned long long)ESP.getEfuseMac());
  packet["uid"] = uid;
  JsonArray caps = packet["caps"].to<JsonArray>();
  caps.add(ROLE);
#if BENCH_BOARD == 2
  caps.add("lamp");
#endif
  send(packet);
}

void updateOutputs() {
  for (auto &output : outputs) {
    output.on = output.source >= 0 && inputs[output.source].on;
#if BENCH_BOARD == 2
    if (output.pin == 26) output.on = online && lampCommand;
#endif
    digitalWrite(output.pin, output.on ? HIGH : LOW);
  }
}

void report() {
  JsonDocument packet;
  packet["type"] = "bench";
  packet["screen"] = screenFound;
  for (const auto &input : inputs) {
    packet["inputs"][input.label] = input.on;
    packet["presses"][input.label] = input.presses;
  }
  for (const auto &output : outputs) packet["outputs"][output.label] = output.on;
  for (const auto &analog : analogs) packet["analog"][analog.label] = analog.value;
  send(packet);
}

void showScreen() {
#if BENCH_SCREEN
  if (!screenFound) return;
  screen.clearBuffer();
  screen.setFont(u8g2_font_6x10_tf);
  char line[24];
#if BENCH_BOARD == 1
  screen.drawStr(0, 9, "PANEL 1 ROCKERS");
  for (unsigned i = 0; i < 5; ++i) {
    snprintf(line, sizeof(line), "Rocker %u: %s", i + 1, inputs[i].on ? "ON" : "OFF");
    screen.drawStr(0, 21 + i * 10, line);
  }
#elif BENCH_BOARD == 2
  if (online) {
    snprintf(line, sizeof(line), "THROTTLE %d%%", throttle);
    screen.drawStr(0, 19, line);
    screen.drawStr(0, 41, "SPEED");
    snprintf(line, sizeof(line), "%d cm/s", speed);
    screen.drawStr(0, 58, line);
  } else {
    screen.drawStr(0, 16, "CONSOLE CONTROLS");
    screen.drawStr(0, 34, "Simulator offline");
    screen.drawStr(0, 52, inputs[0].on ? "BUTTON: DOWN" : "BUTTON: UP");
  }
#elif BENCH_BOARD == 3
  screen.drawStr(0, 14, "PANELS 4 / 6");
  snprintf(line, sizeof(line), "P6 slider: %u", analogs[5].value);
  screen.drawStr(0, 34, line);
  snprintf(line, sizeof(line), "Buttons: %d %d %d %d", inputs[1].on, inputs[2].on, inputs[3].on, inputs[4].on);
  screen.drawStr(0, 54, line);
#endif
  screen.sendBuffer();
#endif
}

void handleLine(const char *line) {
  JsonDocument packet;
  if (deserializeJson(packet, line) || (packet["v"] | 0) != 1) return;
  const char *type = packet["type"] | "";
  if (!strcmp(type, "hello")) {
    hello();
    return;
  }
#if BENCH_BOARD == 2
  if (strcmp(type, "display") || strcmp(packet["id"] | "", "panel_5_1in_screen_1")) return;
  if (packet["lamp"]["on"].is<bool>() &&
      !strcmp(packet["lamp"]["id"] | "", "panel_5_22mm_light_1")) {
    lampCommand = packet["lamp"]["on"].as<bool>();
  } else {
    lampCommand = packet["lamp"].isNull() && (packet["alarm"] | false);
  }
  throttle = packet["throttle"] | 0;
  speed = packet["speed"] | 0;
  online = true;
  lastDisplay = millis();
  updateOutputs();
  JsonDocument ack;
  ack["type"] = "ack";
  ack["id"] = "panel_5_1in_screen_1";
  ack["lamp_on"] = outputs[0].on;
  send(ack);
#endif
}

void readSerial() {
  static char line[1024];
  static size_t length = 0;
  static bool discard = false;
  for (int i = 0; i < 256 && Serial.available(); ++i) {
    char ch = char(Serial.read());
    if (ch == '\n') {
      if (!discard && length) {
        line[length] = '\0';
        handleLine(line);
      }
      length = 0;
      discard = false;
    } else if (ch != '\r' && !discard) {
      if (length < sizeof(line) - 1) line[length++] = ch;
      else discard = true;
    }
  }
}

void setup() {
  for (const auto &output : outputs) {
    digitalWrite(output.pin, LOW);
    pinMode(output.pin, OUTPUT);
  }
  for (const auto &input : inputs) pinMode(input.pin, INPUT_PULLUP);
  analogReadResolution(12);
  for (const auto &analog : analogs) analogSetPinAttenuation(analog.pin, ADC_11db);
  Serial.begin(115200);
#if BENCH_SCREEN
#if BENCH_SCREEN == 1
  pinMode(23, OUTPUT);
  digitalWrite(23, LOW);
  delay(10);
  digitalWrite(23, HIGH);
  delay(25);
#endif
  Wire.begin(21, 22, 100000);
  for (uint8_t addr = 0x3C; addr <= 0x3D; ++addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      screen.setI2CAddress(addr << 1);
      screen.setBusClock(100000);
      screen.begin();
      screenFound = true;
      break;
    }
  }
#endif
  hello();
}

void loop() {
  readSerial();
  unsigned long now = millis();
  bool changed = false;
  for (auto &input : inputs) {
    const bool raw = digitalRead(input.pin) == LOW;
    if (raw != input.raw) {
      input.raw = raw;
      input.since = now;
    }
    if (raw != input.on && now - input.since >= 30) {
      input.on = raw;
      if (raw) ++input.presses;
      changed = true;
#if BENCH_BOARD == 2
      if (&input == &inputs[0] && raw) {
        JsonDocument event;
        event["type"] = "input";
        event["id"] = "panel_5_16mm_button_1";
        event["event"] = "press";
        send(event);
      }
#elif BENCH_BOARD == 4
      if (raw) {
        JsonDocument event;
        event["type"] = "bench_press";
        event["control"] = input.label;
        send(event);
      }
#endif
    }
  }
  if (online && now - lastDisplay >= 3000) online = false;
  updateOutputs();
  if (changed || now - lastReport >= 200) {
    for (auto &analog : analogs) {
      unsigned sum = 0;
      for (int sample = 0; sample < 8; ++sample) sum += analogRead(analog.pin);
      analog.value = sum / 8;
    }
    report();
    showScreen();
    lastReport = now;
  }
  if (now - lastHello >= 2000) {
    hello();
    lastHello = now;
  }
  delay(2);
}
