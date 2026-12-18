#pragma once

static void send(JsonDocument &packet) {
  packet["v"] = 1;
  packet["board"] = BOARD;
  serializeJson(packet, Serial);
  Serial.println();
}

bool screenFound = false;
bool online = false;
bool explicitLampFrame = false;
bool localLamps[sizeof(outputs) / sizeof(outputs[0])] = {};
bool lampCommand = false;
int throttle = 0;
double speedKm = 0;
int flightRange = 1;
unsigned stations = 0;
bool dashboard = false;
bool booting = false;
unsigned long bootStarted = 0;
int hull = 100, shields = 100;
bool redLamp = false;
bool panel1[5] = {};
JsonDocument lampOutputs;
String message, action;
unsigned long lastDisplay = 0;
unsigned long lastHello = 0;
unsigned long lastReport = 0;

void hello() {
  JsonDocument packet;
  packet["type"] = "hello";
  packet["name"] = NAME;
  packet["fw"] = "cockpit_dual_011";
  char uid[17];
  snprintf(uid, sizeof(uid), "%012llX", (unsigned long long)ESP.getEfuseMac());
  packet["uid"] = uid;
  JsonArray caps = packet["caps"].to<JsonArray>();
  caps.add(ROLE);
  caps.add("standalone");
  packet["mode"] = online ? "host" : "standalone";
#if BENCH_BOARD == 2
  caps.add("lamp");
#endif
  send(packet);
}

// Local test behavior is used only while no host is sending command frames.
void standalonePress(unsigned inputIndex) {
#if BENCH_BOARD == 2
  if (inputIndex == 0) {
    const bool on = !localLamps[1];
    for (unsigned i = 1; i < sizeof(outputs) / sizeof(outputs[0]); ++i) localLamps[i] = on;
  }
#elif BENCH_BOARD == 3
  if (inputIndex >= 1 && inputIndex <= 4) {
    const unsigned lamp = inputIndex + 1;
    localLamps[lamp] = !localLamps[lamp];
    if (inputIndex == 4) localLamps[6] = localLamps[lamp];
  }
#elif BENCH_BOARD == 4
  const unsigned lamp = inputIndex < 8 ? inputIndex % 4 : esp_random() % 4;
  localLamps[lamp] = !localLamps[lamp];
#endif
}

bool standaloneOutput(unsigned index) {
#if BENCH_BOARD == 1
  return inputs[outputs[index].source].on;
#elif BENCH_BOARD == 2
  if (index == 0) return inputs[1].on;
#elif BENCH_BOARD == 3
  if (index < 2) return inputs[0].on;
#endif
  return localLamps[index];
}

void updateOutputs() {
  unsigned index = 0;
  for (auto &output : outputs) {
    bool on = false;
#if BENCH_BOARD == 1
    on = panel1[output.source];
#elif BENCH_BOARD == 2
    on = output.pin == 26 ? lampCommand :
         !dashboard && (stations & (output.source == 2 ? 2 : 8)) != 0;
#elif BENCH_BOARD == 3
    on = output.pin == 27 ? redLamp :
         !dashboard && (stations & (output.source == 0 ? 4 : 16)) != 0;
#elif BENCH_BOARD == 4
    on = !dashboard && (stations & 1) != 0;
#endif
#if BENCH_BOARD != 1
    if (booting) {
      on = ((millis() - bootStarted + index * 110) % 700) < 320;
#if BENCH_BOARD == 3
      if (output.pin == 27) on = false;
#endif
    }
#endif
    if (explicitLampFrame) on = lampOutputs[output.label] | false;
    output.on = online ? on : standaloneOutput(index);
    ++index;
    digitalWrite(output.pin, output.on ? HIGH : LOW);
  }
}

void report() {
  JsonDocument packet;
  packet["type"] = "bench";
  packet["screen"] = screenFound;
  packet["mode"] = online ? "host" : "standalone";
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
  const bool visible = !online || (
#if BENCH_BOARD == 1
    !message.isEmpty()
#elif BENCH_BOARD == 2
    dashboard || (stations & 8)
#else
    dashboard || (stations & 4)
#endif
  );
  screen.setPowerSave(!visible);
  if (!visible) return;
  screen.clearBuffer();
  screen.setFont(u8g2_font_6x10_tf);
  if (!online) {
    char line[24];
#if BENCH_BOARD == 1
    screen.drawStr(0, 9, "PANEL 1 ROCKERS");
    for (unsigned i = 0; i < 5; ++i) {
      snprintf(line, sizeof(line), "Rocker %u: %s", i + 1, inputs[i].on ? "ON" : "OFF");
      screen.drawStr(0, 21 + i * 10, line);
    }
#elif BENCH_BOARD == 2
    screen.drawStr(0, 10, "PANEL 5 ADC 0-4095");
    snprintf(line, sizeof(line), "Dial     %u", analogs[2].value);
    screen.drawStr(0, 26, line);
    snprintf(line, sizeof(line), "Slider 1 %u", analogs[0].value);
    screen.drawStr(0, 42, line);
    snprintf(line, sizeof(line), "Slider 2 %u", analogs[1].value);
    screen.drawStr(0, 58, line);
#else
    screen.drawStr(0, 10, "PANEL 4 ADC 0-4095");
    snprintf(line, sizeof(line), "Dial %u", analogs[0].value);
    screen.drawStr(0, 30, line);
    snprintf(line, sizeof(line), "Lights %s", inputs[0].on ? "ON" : "OFF");
    screen.drawStr(0, 50, line);
#endif
    screen.sendBuffer();
    return;
  }
#if BENCH_BOARD == 1
  String text = message;
  if (!action.isEmpty()) text += " | " + action;
  int y = 11;
  while (!text.isEmpty() && y <= 61) {
    int cut = min(21, static_cast<int>(text.length()));
    if (text.length() > static_cast<unsigned>(cut)) {
      const int space = text.lastIndexOf(' ', cut);
      if (space > 0) cut = space;
    }
    screen.drawStr(0, y, text.substring(0, cut).c_str());
    text = text.substring(cut);
    text.trim();
    y += 12;
  }
#elif BENCH_BOARD == 2
  char line[24];
  snprintf(line, sizeof(line), "THROTTLE %d%%", throttle);
  screen.drawStr(0, 15, line);
  snprintf(line, sizeof(line), "FLIGHT RANGE %d", flightRange);
  screen.drawStr(0, 34, line);
  snprintf(line, sizeof(line), "SPEED %.3f km/s", speedKm);
  screen.drawStr(0, 54, line);
#else
  screen.drawStr(0, 14, "SHIP SYSTEMS");
  char line[24];
  snprintf(line, sizeof(line), "HULL %d%%", hull);
  screen.drawStr(0, 34, line);
  snprintf(line, sizeof(line), "SHIELDS %d%%", shields);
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
  lampCommand = packet["lamp"]["on"] | false;
  throttle = packet["throttle"] | 0;
  speedKm = packet["speed_km_s"] | ((packet["speed"] | 0) / 100000.0);
  flightRange = packet["speed_range"] | 1;
#else
  if (strcmp(type, "dashboard")) return;
  message = packet["message"] | "";
  action = packet["action"] | "";
  redLamp = packet["red_lamp"] | false;
  for (unsigned i = 0; i < 5; ++i) panel1[i] = packet["panel1"][i] | false;
#endif
  lampOutputs.clear();
  explicitLampFrame = packet["lamp_outputs"].is<JsonObject>();
  if (explicitLampFrame) lampOutputs.set(packet["lamp_outputs"]);
  const bool newBoot = packet["booting"] | false;
  if (newBoot && !booting) bootStarted = millis();
  booting = newBoot;
  hull = packet["hull"] | 100;
  shields = packet["shields"] | 100;
  stations = packet["stations"] | 0U;
  dashboard = packet["dashboard"] | true;
  if (!online) {
    for (bool &on : localLamps) on = false;
  }
  online = true;
  lastDisplay = millis();
  updateOutputs();
  JsonDocument ack;
  ack["type"] = "ack";
#if BENCH_BOARD == 2
  ack["id"] = "panel_5_1in_screen_1";
  ack["lamp_on"] = outputs[0].on;
#endif
  send(ack);
}

void readSerial() {
  static char line[2048];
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
  for (auto &input : inputs) {
    pinMode(input.pin, INPUT_PULLUP);
    input.raw = input.on = digitalRead(input.pin) == LOW;
  }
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
      screen.setPowerSave(1);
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
      if (raw) {
        ++input.presses;
        if (!online) standalonePress(&input - inputs);
      }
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
  if (online && now - lastDisplay >= 3000) {
    online = false;
    explicitLampFrame = false;
    lampOutputs.clear();
    changed = true;
  }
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
