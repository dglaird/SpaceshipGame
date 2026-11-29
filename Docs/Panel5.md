# Panel 5 integration

- [OLED, button, and lamp firmware](../Hardware/Panel5/panel5_oled/panel5_oled.ino)
- [Systems touchscreen firmware](../Hardware/Panel5/panel5_systems/panel5_systems.ino)
- [Python bench simulator and upload instructions](../Tools/CockpitSimulator/README.md)
- [Unreal serial connection and pulse](../Source/SpaceshipGame/SpacePilotCockpit.cpp)

The Mac game owns flight state and opens the ESP32 serial ports directly. Quit
the game, simulator, or Arduino Serial Monitor before another one uses a port.

## Serial messages

Both boards use 115200 baud and newline-delimited UTF-8 JSON with `"v":1`.
A host `hello` request gets a `hello` reply with the board role and capabilities.
Verify the role on each connection since the device paths can change.

| Board role | Host sends | Board sends |
| --- | --- | --- |
| `ESP32_2` | `display` for `panel_5_1in_screen_1` with throttle percent, speed in cm/s, text lines, and lamp output | Display `ack` and `input` press for `panel_5_16mm_button_1` |
| `ESP32_SYSTEMS` | `state` for `panel_5_3in_screen_1` with throttle, speed, current page, and joystick axes | Display `ack` and `touch` actions |

Joystick X, Y, and twist use signed percentages. The throttle slider uses 0
to 100 percent. The OLED controller uses the explicit lamp command and turns it off when display updates stop. In the game, the lamp signals a Co-Pilot prompt and the console button answers it. The lamp stays off with an empty Co-Pilot seat.

## Version control

Keep Unreal, Panel 5 firmware, the simulator, and protocol docs in one
repository. Store large Unreal assets with Git LFS. Keep generated app builds
in the sibling `Builds` folder. Tag a release after testing the app with both
matching firmware sketches. CAD and wiring references live in the separate
Desktop Spaceship Project folder.
