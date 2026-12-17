// Cockpit flight firmware for ESP32_4. Serial: 115200.
#define BENCH_BOARD 4
#define BENCH_SCREEN 0
#include "FlightPanel.h"

constexpr char BOARD[] = "ESP32_4";
constexpr char ROLE[] = "panel4";
constexpr char NAME[] = "Panels 5 + 6 Buttons";

Input inputs[] = {
  {"P2 Button 1_1", 32}, {"P2 Button 1_2", 33}, {"P2 Button 1_3", 25}, {"P2 Button 1_4", 26},
  {"P2 Button 2_1", 27}, {"P2 Button 2_2", 4}, {"P2 Button 2_3", 21}, {"P2 Button 2_4", 22},
  {"P5 Button 2", 16},  // RX2
  {"P5 Button 3", 17},  // TX2
  {"P6 Large Button", 23}  // D23
};
Output outputs[] = {{"P2 Light 1", 13}, {"P2 Light 2", 14}, {"P2 Light 3", 18}, {"P2 Light 4", 19}};
std::array<Analog, 0> analogs{};

#include "FlightRun.h"
