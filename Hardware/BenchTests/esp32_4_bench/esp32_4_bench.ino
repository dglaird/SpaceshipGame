// Cockpit bench test for ESP32_4. Serial: 115200.
#define BENCH_BOARD 4
#define BENCH_SCREEN 0
#include "BenchPanel.h"

constexpr char BOARD[] = "ESP32_4";
constexpr char ROLE[] = "panel4";
constexpr char NAME[] = "Panels 5 + 6 Buttons";

Input inputs[] = {
  {"P5 Button 2", 16},  // RX2
  {"P5 Button 3", 17},  // TX2
  {"P6 Large Button", 23}  // D23
};
std::array<Output, 0> outputs{};
std::array<Analog, 0> analogs{};

#include "BenchRun.h"
