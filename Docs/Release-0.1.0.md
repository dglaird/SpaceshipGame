# SpaceshipGame v0.1.0

## Launch the game

Open SpaceshipGame.app in the Mac folder. For a dual-display cockpit with a separate radar display, use the following from the release folder. External display numbers follow the left-to-right order in the game log. Choose distinct numbers for the TV and radar.

~~~sh
open "Mac/SpaceshipGame.app" --args -windowed -CockpitTV -CockpitDisplay=1 -RadarDisplay=2
~~~

Select the crew, choose **Main Travel**, and select **Launch flight**. The five on-screen station buttons and the launch button provide a mouse fallback. **Free Fly** and its destinations remain available. The 7-inch display is an extended HDMI monitor. Set its native mode in macOS Displays and use the 3.5-inch touchscreen for the radar range control and jump actions.

## Flash the cockpit firmware

The release's CockpitKit folder contains four standalone Arduino flight sketches under Hardware/Flight and the updated 3.5-inch touchscreen sketch under Hardware/Panel5/panel5_systems. Keep the sketch folders and their headers together. Select ESP32 Dev Module and the port for each board. The required libraries are ArduinoJson 7, U8g2 and LovyanGFX. Use the wiring workbook assignments and leave the separate lamp supply off while uploading.

Use the Python simulator or the game as the serial host for a test session. Close Arduino Serial Monitor and release each port before switching hosts. The firmware starts with lamps dark and returns to safe outputs after loss of host messages. The HDMI display remains electrically powered when showing black. The firmware keeps the ESP32s powered to receive wake commands.

## Simulator

From the CockpitKit folder, open Tools/CockpitSimulator in Terminal and run:

~~~sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python simulator.py
~~~

Open http://127.0.0.1:8765. Select the matching USB role for each connected board. Use **Start with age-2 co-pilot** to exercise the rocker sequence, launch and Signal Relay Reset. The radar preview uses sample celestial locations and accepts the Panel 5 slider readings.

## First-play scope

- Main Travel includes the shared catalog's All Systems Normal baseline and Signal Relay Reset. The game reads the packaged JSON for the first task and its timing and eligibility. A generic interpreter for additional task effects, variant combinations and simultaneous issues remains future work.
- The launch flow stages the cockpit stations, chases the dashboard lights during boot and pulses the large launch button when ready.
- The radar includes celestial markers, range and navigation telemetry. The larger tactical overlays, galaxy overview and communications features are planned for later work. Panel 4 shows initial hull and shield telemetry. Damage and repair mechanics are pending.
- The joystick and ESP32 I/O stay on background workers. Confirm the physical display setup, active-high lamp wiring, analog endpoints and performance with the completed cockpit before relying on them in a play session.
