// Cockpit bench test for ESP32_2. Serial: 115200.
#define BENCH_BOARD 2
#define BENCH_SCREEN 2
#include "BenchPanel.h"

constexpr char BOARD[] = "ESP32_2";
constexpr char ROLE[] = "oled";
constexpr char NAME[] = "Panels 3 + 5 Controls";

Input inputs[] = {
  {"P5 Button 1", 25},
  {"P5 Rocker 1", 27},
  {"P3 Rocker 1", 4}
};
Output outputs[] = {
  {"P5 22mm Light", 26, -1},
  {"P5 Light 1.1", 19, 0},
  {"P5 Light 1.2", 23, 0},
  {"P5 Light 2.1", 16, 1},
  {"P5 Light 2.2", 17, 1},
  {"P3 Light 1", 13, 2},
  {"P3 Light 2", 14, 2},
  {"P3 Light 3", 18, 2}
};
Analog analogs[] = {
  {"P5 Slider 1", 34},
  {"P5 Slider 2", 35},
  {"P5 Rotary", 36},
  {"P3 Rotary 1", 32},
  {"P3 Rotary 2", 33}
};

#include "BenchRun.h"
