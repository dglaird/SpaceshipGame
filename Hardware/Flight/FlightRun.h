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
  packet["fw"] = "cockpit_flight_010";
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
    ++index;
    if (lampOutputs[output.label].is<bool>()) on = lampOutputs[output.label].as<bool>();
    output.on = online && on;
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
  const bool visible = online && (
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
  if (packet["lamp_outputs"].is<JsonObject>()) lampOutputs.set(packet["lamp_outputs"]);
  const bool newBoot = packet["booting"] | false;
  if (newBoot && !booting) bootStarted = millis();
  booting = newBoot;
  hull = packet["hull"] | 100;
  shields = packet["shields"] | 100;
  stations = packet["stations"] | 0U;
  dashboard = packet["dashboard"] | true;
  online = true;
  lastDisplay = millis();
  updateOutputs();
  JsonDocument ack;
  ack["type"] = "ack";
#if BENCH_BOARD == 2
  ack["id"] = "panel_5_1in_screen_1";
  ack["lamp_on"] = lampCommand;
#endif
  send(ack);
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
