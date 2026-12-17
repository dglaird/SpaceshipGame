// Standalone ESP32 test for one Panel 4 slider at a time.
// Terminal 1 -> 3V3, terminal 2 (wiper) -> D33/GPIO33, terminal 3 -> GND.
// Open Serial Monitor or Serial Plotter at 115200 baud.
constexpr uint8_t SLIDER_PIN = 33;
constexpr unsigned SAMPLE_COUNT = 8;

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(SLIDER_PIN, ADC_11db);
}

void loop() {
  unsigned sum = 0;
  for (unsigned sample = 0; sample < SAMPLE_COUNT; ++sample) {
    sum += analogRead(SLIDER_PIN);
    delay(2);
  }

  unsigned raw = sum / SAMPLE_COUNT;
  Serial.printf("Slider_ADC:%u\n", raw);
  delay(50);
}
