#pragma once
// ESP32-3248S035 family: ST7796 LCD and GT911(C) / XPT2046(R) touch.
// 0 = probe GT911, otherwise use resistive profile; 1 = force C; 2 = force R.
#define TOUCH_VARIANT 0
#define SCREEN_ROTATION 1
// Change this friendly name freely. Keep the role ESP32_SYSTEMS unchanged.
#define DEVICE_NAME "Ship Systems Touchscreen"

// Board profile corroborated by openHASP's esp32-3248s035 setup.
#define LCD_SCLK 14
#define LCD_MOSI 13
#define LCD_MISO 12
#define LCD_CS 15
#define LCD_DC 2
#define LCD_BL 27
#define TOUCH_CS 33
#define TOUCH_SDA 33
#define TOUCH_SCL 32
#define TOUCH_RESET 25
