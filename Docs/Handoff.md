# Mac and ThinkPad handoff

## Release and setup

- The Mac release is **v0.1.6**. Crew selection defaults to the custom order saved in Profile Manager. Free Fly is the sole mode and Solar System is the sole destination. The existing cooperative state scheduler and launch sequence remain active. Check `git log` for newer work.
- On the ThinkPad, run `git pull --ff-only origin main` from the project checkout. The repo contains source. Build the Windows package locally with `Scripts\PackageWindows.bat 0.1.6 "C:\path\to\UE_5.8"`, substituting the installed Unreal Engine path. The script writes to a sibling `Builds` folder. Windows packaging, joystick input, USB communication, and display placement still need verification on the ThinkPad.
- One game supports physical and desktop cockpit modes. Desktop mode has crew selection, a flight view, radar, and an interactive dashboard. Physical mode uses the TV for flight, the 7-inch HDMI screen for radar, and the 3.5-inch touchscreen for navigation input. The v0.1.3 Mac launcher defaults to external display 2 for the TV and 1 for radar. Recheck display order on Windows.
- The Mac cockpit had the dual-mode flight firmware installed on all four external ESP32s and the touchscreen. It is compatible with v0.1.5; the updated screen-layout sketches need to be installed when the hardware is connected. Use the current source sketches for any reinstall, because an older packaged cockpit kit contains the earlier firmware. With no host connected, the boards run their local tests. Once Unreal or the simulator sends frames, the host takes control. Identify USB ports by reconnecting one board at a time, and use the game log to confirm each controller's identity. Close the Python simulator and Arduino Serial Monitor before launching the game.
- All five controllers identified themselves on the Mac in the USB check. Verify the Panel 6 throttle and large red lamp during a physical launch test. ESP32_4 handles the red button's switch on GPIO23 and Panel 5 buttons 2 and 3 on GPIO16 and GPIO17 respectively. ESP32_3 drives the red lamp on GPIO27.

## Gameplay and project references

| Where to look | What it covers |
| --- | --- |
| [Current game guide](GameGuide/Current.md) and [Free Fly](GameGuide/MainTravel.md) | Cockpit roles, staged launch, radar and navigation, and ship-state design. Treat concepts as design until verified in the build. |
| [v0.1.6](Release-0.1.6.md), [v0.1.5](Release-0.1.5.md), [v0.1.4](Release-0.1.4.md), [v0.1.3](Release-0.1.3.md), [v0.1.2](Release-0.1.2.md), [v0.1.1](Release-0.1.1.md), [v0.1.0](Release-0.1.0.md) | Display and firmware setup, profile grid, desktop controls, and changes by release. v0.1.3 supersedes the older Mac display order. |
| [Controls.json](../Content/Cockpit/Controls.json) and [ShipStates.json](../Content/Cockpit/ShipStates.json) | Control inventory and data-driven ship states, including game-mode and crew eligibility. |
| [Dual-mode firmware](CockpitFirmware.md) | Standalone test behavior, automatic host takeover and host-owned lamp frames. |
| [Flight firmware](../Hardware/Flight/) and [Python simulator](../Tools/CockpitSimulator/README.md) | Controller sketches and standalone testing outside Unreal. |
| [Standalone profile manager](../Tools/ProfileManager/README.md) | Add, edit, archive and import portraits in the existing local crew database with the same Parent PIN. Close the game before saving. |
| [Crew release guide](CrewRelease.md) | Profile storage, history, and Excel export. Profiles and playthrough history live in a local database independent of packaged versions. Git carries the code and data definitions. |
| [Solar system](SolarSystem.md) | Flight and navigation model, including in-game telemetry in kilometers. |

The user reported that v0.0.11 substantially improved the recurring pauses. Preserve background USB and joystick polling when changing cockpit behavior. A useful regression check is to run Free Fly through crew selection, rocker prompts, and red-button launch, then fly and jump while watching telemetry, controller identities, and responsiveness.
