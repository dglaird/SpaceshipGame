# SpaceshipGame v0.1.1

## One app, two cockpit setups

Open Mac/SpaceshipGame.app for automatic display selection. With two external displays, the app uses the external cockpit layout and the USB panels. With fewer than two, it opens the laptop cockpit. This automatic choice uses the display count. Use a launch option when testing hardware with one monitor or simulating on a desk with extra monitors.

- **Start Laptop Cockpit.command** opens the same signed app with four windows on your Mac. The game selection window handles crew setup, the flight window looks out of the ship, the radar shows the selected radar range, and the dashboard simulator contains Panels 1–6 and their instrument readouts.
- **Start Physical Cockpit.command** opens that app with the physical cockpit layout. It defaults to external display 1 for the TV and external display 2 for radar. External numbering follows left-to-right arrangement. Swap the numbers through the launch arguments if needed.

~~~sh
open "Mac/SpaceshipGame.app" --args -windowed -DesktopCockpit -NoExtreme3DInput
open "Mac/SpaceshipGame.app" --args -windowed -PhysicalCockpit -CockpitDisplay=1 -RadarDisplay=2
~~~

Quit the game between runs. The two commands use the same game and cockpit data.

## Laptop controls

Choose a pilot and co-pilot in **Crew selection**, then select **Main Travel** and begin launch. Click any Panel 1 rocker to flip its position. Click the large Panel 6 launch button when prompted. Steer by moving the trackpad in the flight window. The dashboard can send Panel 6 throttle, coarse and fine radar range, jump commands, and the Panel 5 co-pilot reset button. It also shows wired controls that have no assigned gameplay action. Colored indicator labels follow the lamp commands.

Keyboard shortcuts include **1–5** for the Panel 1 rockers, **Return** for launch or jump confirmation, **C** for the co-pilot button, **Z** for radar scale, **N** for the next jump target, and **J** to arm a jump. Click the flight window for keyboard flight and trackpad steering.

## Shared cockpit behavior

Unreal routes desktop and serial inputs through the same game actions. The cabinet and the desktop display consume the same game lamp frame. The updated flight sketches accept explicit lamp commands, and accept the older state packets from v0.1.0. The standalone Python simulator uses the same control inventory and emits the same lamp fields during its Main Travel bench flow. Its mock flight telemetry and crew remain separate from a live Unreal session.

The CockpitKit folder ships the matching four flight sketches, touchscreen sketch, simulator, control inventory, ship-state catalog, and game guide. For first-time Python setup, create a .venv in CockpitKit/Tools/CockpitSimulator and install requirements.txt, then open Start Simulator.command. Panels can be connected to the simulator or the game for a session. Quit the other host and close Arduino Serial Monitor before connecting.

The simulator models the gameplay assignments in the release. Hardware-only faults, per-board update latency, and unassigned controls are outside gameplay simulation. The physical USB work and joystick polling remain on background workers.
