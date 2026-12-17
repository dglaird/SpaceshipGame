// Cockpit flight firmware for ESP32_1. Serial: 115200.
#define BENCH_BOARD 1
#define BENCH_SCREEN 1
#include "FlightPanel.h"

constexpr char BOARD[] = "ESP32_1";
constexpr char ROLE[] = "panel1";
constexpr char NAME[] = "Panel 1 + Panel 6 OLED";

Input inputs[] = {
  {"P1 Rocker 1", 32},
  {"P1 Rocker 2", 33},
  {"P1 Rocker 3", 25},
  {"P1 Rocker 4", 27},
  {"P1 Rocker 5", 4}
};
Output outputs[] = {
  {"P1 Light 1", 13, 0},
  {"P1 Light 2", 14, 1},
  {"P1 Light 3", 18, 2},
  {"P1 Light 4", 19, 3},
  {"P1 Light 5", 26, 4}
};
std::array<Analog, 0> analogs{};

#include "FlightRun.h"
