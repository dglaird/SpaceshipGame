# SpaceshipGame v0.1.4

## Changes

- Both the physical HDMI radar and laptop radar use a green circular scope with range rings, bearing ticks, a rotating sweep, a central ship marker, celestial contacts and navigation readouts in kilometers.
- Panel 1 launch lights chase from 1 through 5, one at a time. Each prompt is held for 0.75 seconds. A rocker change in either direction still acknowledges that station, and boot begins after all five have been flipped. Enable verbose LogTemp logging to see the ESP32_1-reported lamp bitmask when it changes.
- In flight, Panel 1 rockers control their respective lamps, both rows of Panel 2 buttons toggle their respective lamps, Panel 4 rocker controls its two lamps, and Panel 6 small buttons toggle their own lamps. Panel 5 Button 1 toggles the seven small lights on Panels 3 and 5 or resolves an active co-pilot relay prompt. Panel 5 rocker controls its large light when no prompt is active, and Buttons 2 and 3 toggle a random Panel 2 light. Panel 6 throttle and the Panel 5 radar sliders retain their gameplay functions. Panel 4 dial adjusts the displayed shield level and Panel 5 dial adjusts radar sweep intensity.
- The flight view has no text overlay. The existing solar flare, hangar doors and slip-space streaks remain.
- The large red Panel 6 button launches from the hangar and confirms an armed slip-space jump. Select and arm the destination on the touchscreen or with N and J. The lamp pulses when a jump is armed. Enter remains a keyboard fallback.
- Mars and Venus are selectable jump destinations alongside Earth, Moon and Saturn. Planet textures are from Solar System Scope, CC BY 4.0; coordinate details are in [Solar System](SolarSystem.md).
- OLED and touchscreen text has more safe margin, smaller OLED font and shorter navigation fields. Updated sketches retain the dual-mode standalone behavior and stable USB protocol.

## Run

Use **Start Physical Cockpit.command** or **Start Laptop Cockpit.command** in the release folder. The USB firmware already installed for v0.1.3 communicates with this release. To receive the new physical screen layout, upload the matching updated flight sketches and touchscreen sketch from CockpitKit. Close the game and any other serial clients first. Use the existing ESP32 Dev Module board settings and the individually verified USB ports. The screen firmware will report `cockpit_dual_014` or `systems_2.5`.

The physical dashboard was disconnected during development of this release. Physical screen alignment, switch response and TV/radar placement still require a cockpit test. The Python simulator uses the same default light mappings and one-light chase and includes a mock jump preview.

## Verification

All five revised firmware sketches compiled. The nine Python simulator tests passed, including chase, default lamps and red-button jump. The Unreal solar flight automation test passed Earth, Moon, Saturn, Mars and Venus arrival and telemetry checks. The Mac build was packaged and code-signature verified.
