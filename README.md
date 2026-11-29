# SpaceshipGame — first flight scene

This is a C++ Unreal Engine 5.8 starter project for the Spaceship Project. The first playable scene is assembled by C++ at runtime: a first-person cockpit-window view, a slow star field, a large sunlit planet, a bright sun, a second distant planet, a navigation beacon, and a simple telemetry HUD.

## Open it

Open `SpaceshipGame.uproject` with the Unreal Editor 5.8 installation at:

`/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor.app`

The first open may ask to compile the C++ module. Choose **Yes** and allow the editor to finish. Then press **Play**. The project includes a Python editor script that creates a saved, editor-visible starting level with the C++ space scene actor and Player Start. After enabling the Python plugin on first open, run `Scripts/CreateSpaceshipStartingLevel.py` from Unreal’s File → Execute Python Script command. It saves `/Game/Maps/SpaceshipStartingLevel` and sets it as both the editor and game startup map.

For Mac joystick input, connect the Extreme 3D Pro before opening the project. When Unreal detects the new `Extreme3DInput` plugin, allow it to compile and restart the editor if prompted. The Output Log should report `Extreme 3D Pro detected (VID 046D, PID C215)`.

If Unreal shows the generic “could not be compiled” message, inspect the first actual error in **Window → Developer Tools → Output Log**. The editor log is also saved at `~/Library/Logs/Unreal Engine/SpaceshipGameEditor/SpaceshipGame.log`. The project targets UE 5.8's current build settings so its editor module matches the installed engine's shared build environment.

## Prototype controls

- Keyboard **Left / Right arrows**: yaw; **Up / Down arrows** and **W / S**: pitch.
- Keyboard **A / D**: roll only.
- **Q / E**: decrease / increase throttle gradually.
- Move the Mac trackpad: yaw / pitch directly (click the game view once to capture input).
- Logitech Extreme 3D Pro: stick left/right yaws; stick forward/back pitches; twist rolls; base throttle slider sets engine throttle. Controls have a soft center, smoothed response, and slower rotation rates. Stability assist gently levels pitch and bank when you release the stick; pitch and bank are limited to keep the ship recoverable. The Mac `Extreme3DInput` plugin reads the joystick's USB HID data directly (VID `046D`, PID `C215`), so it does not depend on Unreal's Windows-only Raw Input plugin.
- Extreme 3D Pro trigger / button 1: reset flight attitude and throttle. The other joystick buttons and the 8-way hat report as standard gamepad buttons/D-pad inputs for later cockpit actions.
- **R**: reset attitude and return to starting throttle.

The ship begins moving slowly so the scene has gentle motion immediately. The HUD reports throttle and speed. The camera sits at the front of the ship and the hull is hidden from the pilot's own view.

## Editing the level alongside C++ mechanics

Use Unreal tutorials for level layout, lighting, placing meshes, and dressing the cockpit window. Save those changes as map/content assets. Keep flight controls, keyboard/trackpad input, joystick axis handling, and ESP32 communications in `Source/SpaceshipGame`; share the actor/component names and desired behavior and we can adjust the C++ without rebuilding the visual level from scratch. The `SpaceSceneActor` generates its prototype geometry in `OnConstruction`, so once the class is rebuilt and placed in the saved level, its planets, sun, beacon, and stars appear in the editor viewport.

## What's implemented

- C++ `APawn` with a first-person cockpit camera and a component-built ship silhouette hidden from the pilot's view.
- Runtime-created Enhanced Input actions and mapping context. No hand-authored Blueprint input graph is required.
- C++ game mode, scene actor, star instances, planets, navigation beacon, and HUD.
- Keyboard, trackpad, and generic gamepad controls for Mac and joystick testing.

## Known prototype limits

- No custom `.uasset` or saved project map is required for the first Play-in-Editor test. The world objects are created in code; the editor opens Unreal's built-in Entry map before Play.
- The Mac plugin currently targets the Logitech Extreme 3D Pro (USB VID `046D`, PID `C215`). The Windows build will need a separate Raw Input device profile because Unreal's Raw Input plugin only runs on Windows.
- The macOS build connects directly to the Panel 5 ESP32s over USB. The Python simulator provides standalone hardware testing. The HDMI radar display and ThinkPad Windows release are future work.
- Keep the same Unreal Engine version on the Mac and the Windows build machine. Recheck the ThinkPad's GPU and display support before choosing final graphics settings.

## Source layout

- `Source/SpaceshipGame/SpacePilotPawn.*` — ship, camera, movement, and runtime Enhanced Input.
- `Source/SpaceshipGame/SpaceSceneActor.*` — stars, planets, and navigation beacon.
- `Source/SpaceshipGame/SpaceshipHUD.*` — on-screen control hints.
- `Source/SpaceshipGame/SpaceshipGameMode.*` — starts the playable scene.
- `Config/DefaultEngine.ini` — startup map, game mode, and Enhanced Input defaults.

## Epic references

- [Gameplay Framework in Unreal Engine 5.8](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-framework-in-unreal-engine)
- [Enhanced Input overview](https://dev.epicgames.com/documentation/en-us/unreal-engine/input-overview-in-unreal-engine)
- [Enhanced Input C++ API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/EnhancedInput)
- [Packaging an Unreal project](https://dev.epicgames.com/documentation/en-us/unreal-engine/packaging-your-project)

## Cockpit hardware

See [Panel 5 integration](Docs/Panel5.md) for firmware, the simulator, and the serial protocol.
