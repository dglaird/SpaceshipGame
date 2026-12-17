# SpaceshipGame v0.1.3

## Physical cockpit

Use **Start Physical Cockpit.command**. The TV gets the full-screen flight view on external display 2, and the 7-inch HDMI display gets the borderless radar on external display 1. Crew selection stays in a regular window on the Mac. To change the display order, use the CockpitDisplay and RadarDisplay arguments in the launcher.

## USB firmware

A board running a standalone panel test can operate its own lights and screens without receiving any game messages. Install the corresponding flight sketch from this release's CockpitKit/Hardware/Flight folder to connect the four external controllers.

| Controller | Flight sketch | Main hardware |
|---|---|---|
| ESP32_1 | esp32_1_flight | Panel 1 rockers and lamps, Panel 6 crew message OLED |
| ESP32_2 | esp32_2_flight | Panels 3 and 5 indicators, Panel 5 OLED and relay input, radar sliders |
| ESP32_3 | esp32_3_flight | Panels 4 and 6, including throttle slider and large red lamp |
| ESP32_4 | esp32_4_flight | Panels 2, 5 and 6 buttons, including the large red launch switch |

The measured ESP32_4 pins are **RX2 (GPIO16)** for Panel 5 Button 2, **TX2 (GPIO17)** for Panel 5 Button 3, and **D23 (GPIO23)** for the big red Panel 6 switch. The red lamp remains on ESP32_3 D27.

The built-in ESP32 on the 3.5-inch touchscreen uses CockpitKit/Hardware/Panel5/panel5_systems. The cockpit test log for v0.1.2 already showed that touchscreen identifying itself. Upload a touchscreen sketch only if it needs updating.

Quit the game, simulator and Serial Monitor before uploading. Identify each board's USB port by unplugging and reconnecting that board alone, then select **ESP32 Dev Module** and its port in Arduino IDE. Keep each flight sketch in its supplied folder with the shared headers. After uploading, close Serial Monitor and reopen the physical cockpit. The game log reports the ESP32 role, port and firmware it received, or reports a USB port that opened without a board identity.

In Main Travel, start crew selection and verify the message OLED. At the launch prompt, flip the Panel 1 rockers and press the big red button when its lamp pulses. The v0.1.2 cockpit kit and keyboard controls also apply to this build.
