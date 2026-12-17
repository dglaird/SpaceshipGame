// Cockpit flight firmware for ESP32_3. Serial: 115200.
#define BENCH_BOARD 3
#define BENCH_SCREEN 3
#include "FlightPanel.h"

constexpr char BOARD[] = "ESP32_3";
constexpr char ROLE[] = "panel3";
constexpr char NAME[] = "Panels 4 + 6 Controls";

Input inputs[] = {
  {"P4 Rocker 1", 25},
  {"P6 Button 1", 5},
  {"P6 Button 2", 4},
  {"P6 Button 3", 16},
  {"P6 Button 4", 17}
};
Output outputs[] = {
  {"P4 Light 1", 13, 0},
  {"P4 Light 2", 14, 0},
  {"P6 Light 1", 18, 1},
  {"P6 Light 2", 19, 2},
  {"P6 Light 3", 23, 3},
  {"P6 Light 4", 26, 4},
  {"P6 Red Lamp", 27}
};
Analog analogs[] = {
  {"P4 Rotary", 32},
  {"P6 Slider", 39}
};

#include "FlightRun.h"
