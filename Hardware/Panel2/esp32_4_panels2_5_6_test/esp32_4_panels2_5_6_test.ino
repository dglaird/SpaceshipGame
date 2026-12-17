// ESP32_4 standalone bench test for Panels 2, 5, and 6.
// Pin assignments from the December 4 wiring workbook.
// Serial Monitor: 115200 baud. Switches close to GND.
// Lamp outputs are active-high signals to MOSFET triggers.
#include <Arduino.h>
#include <esp_random.h>

constexpr unsigned long DEBOUNCE_MS = 30;
constexpr uint8_t RANDOM_LIGHT = 0;
constexpr uint8_t LIGHT_PINS[] = {13, 14, 18, 19};
constexpr unsigned LIGHT_COUNT = sizeof(LIGHT_PINS) / sizeof(LIGHT_PINS[0]);

struct Button {
  const char *name;
  uint8_t pin;
  uint8_t lightNumber;
  bool rawPressed = false;
  bool pressed = false;
  unsigned long changedAt = 0;
};

Button buttons[] = {
  {"Panel 2 Button 1_1", 32, 1},
  {"Panel 2 Button 1_2", 33, 2},
  {"Panel 2 Button 1_3", 25, 3},
  {"Panel 2 Button 1_4", 26, 4},
  {"Panel 2 Button 2_1", 27, 1},
  {"Panel 2 Button 2_2", 4, 2},
  {"Panel 2 Button 2_3", 21, 3},
  {"Panel 2 Button 2_4", 22, 4},
  {"Panel 5 Button 2", 16, RANDOM_LIGHT},  // RX2
  {"Panel 5 Button 3", 17, RANDOM_LIGHT},  // TX2
  {"Panel 6 Big Red Button", 23, RANDOM_LIGHT},  // D23
};

bool lightsOn[LIGHT_COUNT] = {};

void setup() {
  for (uint8_t pin : LIGHT_PINS) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
  }
  for (Button &button : buttons) {
    pinMode(button.pin, INPUT_PULLUP);
    // A button held during reset must be released before it can toggle a light.
    button.rawPressed = button.pressed = digitalRead(button.pin) == LOW;
  }
  Serial.begin(115200);
  Serial.println("ESP32_4 bench test: all four Panel 2 lights OFF");
}

void loop() {
  const unsigned long now = millis();
  for (Button &button : buttons) {
    const bool rawPressed = digitalRead(button.pin) == LOW;
    if (rawPressed != button.rawPressed) {
      button.rawPressed = rawPressed;
      button.changedAt = now;
    }
    if (rawPressed == button.pressed || now - button.changedAt < DEBOUNCE_MS) continue;

    button.pressed = rawPressed;
    if (!button.pressed) continue;

    const bool chooseRandom = button.lightNumber == RANDOM_LIGHT;
    const unsigned light = chooseRandom ? esp_random() % LIGHT_COUNT : button.lightNumber - 1;
    lightsOn[light] = !lightsOn[light];
    digitalWrite(LIGHT_PINS[light], lightsOn[light] ? HIGH : LOW);
    Serial.printf("%s -> Panel 2 Light %u %s%s\n", button.name, light + 1,
                  lightsOn[light] ? "ON" : "OFF", chooseRandom ? " (random)" : "");
  }
  delay(2);
}
