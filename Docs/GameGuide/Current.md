# Spaceship game guide

**Guide v0.5 · Current cockpit design**
**Game baseline · v0.1.5**

## Screen assignments

| Screen | Job |
|---|---|
| Main computer | Game, mission and crew selection, with Quick Start. |
| TV | The ship waits in the hangar facing closed bay doors. After launch it shows the forward flight view. |
| Panel 3 middle 7-inch HDMI | Shared, non-touch radar and navigation display. Shows the ship, resolved range, celestial objects, route and jump status. Planned as the central display for crew communications. |
| Panel 5 3.5-inch touchscreen | Primary navigation controller. Select radar or map view, control tactical overlays, choose destinations and handle jump actions through the existing jump interaction. Show the active view and range here as well as on the 7-inch display. |
| Panel 5 1-inch OLED | Current speed in km/s, Panel 6 slider throttle percentage and the joystick slider's selected Flight Range. |
| Panel 6 2.4-inch OLED | One prominent instruction at a time for selection, launch and important in-flight prompts. |
| Panel 4 1-inch OLED | Suggested ship health display with hull and shields. Subsystems can be added as their mechanics are defined. |

**Flight Range** is the proposed label for the joystick setting. The Panel 6 slider controls throttle from 0–100% within the selected range. Example display values are THROTTLE 62%, RANGE 3 and SPEED 18 km/s. Decide whether range changes acceleration, maximum speed or both. If it only changes acceleration, use **Acceleration Limit**.

## Navigation controller and shared display

~~~mermaid
flowchart LR
    T[3.5-inch touch controls] --> G[Game navigation state]
    P[Panel 5 45 mm sliders] --> G
    G --> T
    G --> H[7-inch radar and map]
~~~

The touchscreen presents settings and sends commands. The 7-inch screen renders the resulting view for the whole crew. Unreal publishes one effective radar range to both screens. Both Panel 5 45 mm sliders influence radar range. A proposed mapping is coarse range selection on Slider 1 and fine zoom within that range on Slider 2. Exact steps, endpoints and the interaction with touch presets are open for playtesting. Moving the sliders changes the map scale without changing the ship's Flight Range.

Suggested touchscreen tabs are **Radar**, **Navigation**, **Tactical** and **Systems**. Radar shows the current scale and view settings. Navigation selects destinations and keeps the existing jump interaction. Tactical shows what the ship is doing and can select overlays such as the tracked target, route and future contacts. Systems can include diagnostics. The 7-inch screen shows the result with location, bearing, distance, route and jump readiness or progress. Future communications can use a dedicated area for incoming messages and crew-wide notices, with interaction on the touchscreen.

## Custom radar and map

Create an original sci-fi radar and a simulator that feeds it representative telemetry and contacts. Place the ship marker in the center, with range rings, heading ticks and an on-screen range indicator. Show current zoom above the plot and location, sector or reference body and coordinates in the footer. When a destination is selected, show its name, distance and bearing. Use a ship-centered projection with above/below-plane cues as needed.

| Proposed preset | Display |
|---|---|
| Local | Nearby objects and future spacecraft contacts. Distance rings in km. |
| Planetary | Local body and nearby bodies in range, such as Earth and the Moon when nearby. |
| Solar System | Wider view with Sun, Earth, Moon and Saturn from the current scenario. Use compact distance labels and show units. |
| Galaxy, future | Overview showing the ship’s current system or sector, known destinations and the route between them as the game world grows. |

Radar zoom and Flight Range are separate controls. The touchscreen selects the target and sends jump requests. The game validates the request and publishes jump status to both displays. Add friendly and hostile spacecraft later with distinct shapes and labels. Test the display with simulated positions and zoom changes before connecting it to live Unreal telemetry.

## Startup and launch

~~~mermaid
flowchart LR
    A[Standby] --> B[Game and crew selection]
    B --> C[Five rocker prompts]
    C --> D[Dashboard boot animation]
    D --> E[Launch ready]
    E --> F[Hangar doors open]
    F --> G[Flight]
~~~

1. **Standby.** With the dashboard powered and no game or simulator connected, the controllers run their standalone test behaviors. When the host connects, it takes over the lights and screens and disarms gameplay inputs until the appropriate launch step. Actual electrical power-off remains a separate hardware requirement for the controllers and the HDMI screen.
2. **Game selection.** Starting selection on the main computer wakes only the 2.4-inch dashboard screen and shows **Game Selection**. The TV can show the parked ship and closed doors.
3. **Initiate Launch Sequence.** When game and crew selection is confirmed, the 2.4-inch OLED shows **Initiate Launch Sequence**. Cycle the Panel 1 lights from 1 to 5 continuously, with exactly one light on at a time for 0.75 seconds. Capture each debounced rocker position when the sequence starts. A change in either direction counts once for that station. Record each station as acknowledged without interrupting the one-light chase. A suggested rule is to accept flips in any order after sequence entry, even if the corresponding flash has yet to begin.
4. **Booting Up.** After all five stations are accepted, run a short coordinated pulse or chase across the dashboard lights. Show **Booting Up** on the 2.4-inch OLED. Let screens and lights settle to their in-game states afterward.
5. **Launch.** Pulse the big red lamp and show **Launch**. Accept a fresh press of the big red button in this state. Open the hangar doors on the TV and hand flight control to the pilot once the opening clears.

### Proposed Panel 1 station assignments

| Rocker, left to right | Station and visible response |
|---|---|
| 1 | Console power. Panel 2 indicators light up. |
| 2 | Navigation. The 7-inch radar, 3.5-inch navigation controller and Panel 3 indicators wake together (proposed). |
| 3 | Ship systems. Panel 4 health OLED and indicators wake. |
| 4 | Flight controls. Panel 5 throttle and speed OLED and indicators wake. |
| 5 | Launch station. Panel 6 indicators wake. Arm the red button after boot. |

During flight, the default Panel 1 rocker positions control their matching lamps and either row of Panel 2 buttons toggles its associated lamp. The big red switch confirms an armed slip-space jump. The big red switch reports through ESP32_4 D23 (GPIO23). Panel 5 Button 2 uses RX2 (GPIO16) and Button 3 uses TX2 (GPIO17). Its lamp is controlled by ESP32_3 D27. While the host is connected, it drives that lamp independently of the small Panel 6 button. In standalone mode Button 4 toggles both its small lamp and the red lamp.

## HDMI resolution and standby

The December 4 wiring workbook lists the middle display as computer HDMI, and the earlier Unreal development guide describes it as a separate monitor. The exact make and model are still unverified. Get the rear label or order listing, check the manufacturer specifications, then validate native resolution, refresh rate and standby controls on the target computer.

Run the radar fullscreen on the extended 7-inch display at its verified native resolution. Use the dashboard UI to size labels and controls for the panel. The 7-inch panel is a non-touch display. Use the 3.5-inch touchscreen for cockpit interaction and mouse input for the simulator's touchscreen preview. Verify whether the display can sleep or turn its backlight off without changing the desktop arrangement. If actual power-off is required, verify how radar window placement recovers when the display returns.

- [Apple display settings](https://support.apple.com/en-gb/guide/mac-help/mchl86d72b76/27/mac/27)
- [Windows extended-display setup](https://support.microsoft.com/en-gb/windows/hardware/display-graphics/how-to-use-multiple-monitors-in-windows)

## Implementation after design approval

~~~mermaid
flowchart LR
    I[Physical inputs] --> B[ESP32 boards]
    B <-->|USB messages| U[Background I/O]
    U <--> G[Unreal game state]
    B --> L[Lamps and small screens]
    G --> D[7-inch radar and TV]
    S[Python simulator] -. same protocol .-> U
~~~

ESP32s report physical input levels, press counts and analog values using stable IDs. Unreal owns launch state, flight telemetry and commanded dashboard outputs. Each explicit lamp frame controls individual outputs independently of local input mappings. Future ship-state control overrides and effects are implemented on the host. See [dual-mode firmware](../CockpitFirmware.md) for the protocol and three-second standalone fallback. The Python simulator can stand in for Unreal during bench tests. Reconnect with a current state snapshot and current rocker positions. Skip replay of old presses. Validate startup output levels, reset behavior and loss of communication before enabling the lamps.

Keep the v0.0.11 joystick fix and ESP32 work off the Unreal game thread. Bound display refresh and serial traffic. Verify cold boot, every launch step, a premature red-button press, display and board reconnects, and a sustained flight with the physical hardware attached. Use v0.0.11 as the benchmark for the recurring freezes.

## Free Fly

Free Fly is the sole gameplay mode and Solar System is the sole environment. Free Fly combines open-ended flight with issues the crew can resolve together. The first 15 seconds of flight are quiet. The 2.4-inch OLED carries the current ship status and prompts, and dashboard indicators reflect the current state. The shared catalog filters states by game mode and contains All Systems Normal and one simple co-pilot task.

[Free Fly design and catalog rules](MainTravel.md) · [State catalog JSON](../../Content/Cockpit/ShipStates.json)

## Guide history

Keep this document as the editable current guide. Save a dated snapshot in the archive at each review milestone and increment the guide version independently of the game version.

| Guide | Date | Change |
|---|---|---|
| [v0.1](Archive/v0.1-2026-12-16.md) | 2026-12-16 | Initial radar, screen assignments and launch sequence draft. |
| [v0.2](Archive/v0.2-2026-12-16.md) | 2026-12-16 | Touchscreen navigation controls, slider-driven radar range, shared map and future communications. |
| [v0.3](Archive/v0.3-main-travel.md) | 2026-12-16 | Main Travel concept, crew eligibility rules and starter state catalog. |
| [v0.4](Archive/v0.4-2026-12-17.md) | 2026-12-17 | Green radar, one-light launch chase, default test-style controls, red-button jump and Mars/Venus. |
| v0.5 (current) | 2026-12-28 | Free Fly is the single mode, renamed from Main Travel, with Solar System as the only environment. |
