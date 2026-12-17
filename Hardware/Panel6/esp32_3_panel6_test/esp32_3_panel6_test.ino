// Panel 6 stand-alone ESP32_3 test, December 4 wiring workbook.
// USB Serial Monitor: 115200 baud. No simulator or screen required.
// Lamp outputs are active-high signals to the MOSFET modules.
// The large button's switch contact is on ESP32_4.
// On ESP32_3, the small Button 4 toggles the large button's lamp.

#include <Arduino.h>

constexpr uint8_t SLIDER_PIN = 39;  // VN
constexpr uint8_t RED_LAMP_PIN = 27;
constexpr uint8_t BUTTON_4_PIN = 17;  // TX2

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

unsigned sliderRaw = 0;
bool sliderAtTop = false;
bool redLampOn = false;
unsigned long lastSample = 0;
unsigned long lastReport = 0;

void configureOutput(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

void setup() {
  configureOutput(RED_LAMP_PIN);

  for (Channel &channel : channels) {
    configureOutput(channel.lightPin);
    pinMode(channel.buttonPin, INPUT_PULLUP);
  }

  analogReadResolution(12);
  analogSetPinAttenuation(SLIDER_PIN, ADC_11db);

  Serial.begin(115200);
  Serial.println("ESP32_3 Panel 6 test");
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

  if (now - lastSample >= SLIDER_SAMPLE_MS) {
    lastSample = now;
    unsigned sum = 0;

    for (unsigned i = 0; i < 8; ++i) {
      sum += analogRead(SLIDER_PIN);
    }

    sliderRaw = sum / 8;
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
  }

  delay(2);
}