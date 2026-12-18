#pragma once
#include <Arduino.h>
#include <array>
#include <ArduinoJson.h>
#include <esp_random.h>

#if BENCH_SCREEN
#include <Wire.h>
#include <U8g2lib.h>
#if BENCH_SCREEN == 1
U8G2_SSD1309_128X64_NONAME2_F_HW_I2C screen(U8G2_R0, 23, 22, 21);
#else
U8G2_SH1106_128X64_NONAME_F_HW_I2C screen(U8G2_R0, U8X8_PIN_NONE, 22, 21);
#endif
#endif

struct Input {
  const char *label;
  uint8_t pin;
  bool raw = false;
  bool on = false;
  unsigned long since = 0;
  unsigned presses = 0;
};
struct Output {
  const char *label;
  uint8_t pin;
  int source = -1;
  bool on = false;
};
struct Analog {
  const char *label;
  uint8_t pin;
  unsigned value = 0;
};
