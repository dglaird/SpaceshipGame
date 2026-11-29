# Crew release 0.0.4

## Run

Update only the small OLED controller with
[panel5_oled.ino](../Hardware/Panel5/panel5_oled/panel5_oled.ino) (firmware 1.5).
In Arduino IDE use ESP32 Dev Module, the OLED controller's USB port, and
115200 upload speed. The touchscreen can keep systems firmware 2.1.

Close Arduino Serial Monitor and the Python simulator. Plug in the joystick
and both boards, then open the packaged app. Select one to three profiles,
choose seat difficulties, and launch **Free Fly / Test**. Quick Start uses
the selected Pilot and their saved default. Use Escape to end the flight.
The displays still show flight telemetry. Choose a Co-Pilot to enable the
lamp prompt and button. The Engineer seat records participation.

Open **Parent settings** to set a PIN, add or archive profiles, choose
role defaults, view role history, and export to Excel. Enter birthdays as
YYYY-MM-DD. A portrait can be imported using the full path to a local image.
The game stores SQLite data and portrait files under the operating system's
per-user settings directory in `SpaceshipGameCrew`. Exports go under its
`Exports` folder. Keep that data folder when upgrading the game.

## Package

On the Mac, from the project root:

```bash
./Scripts/PackageMac.sh 0.0.4
```

On the ThinkPad, with Unreal Engine 5.8 and a working Unreal C++ toolchain,
open Command Prompt at the project root. Substitute the installed engine
directory if different:

```bat
Scripts\PackageWindows.bat 0.0.4 "C:\Program Files\Epic Games\UE_5.8"
```

The Windows output goes to the sibling
`Builds\SpaceshipGame-v0.0.4-Windows` directory. Find `SpaceshipGame.exe`
in the packaged output and launch it. For two screens, extend the Windows
desktop and add `-CockpitTV` to the game's shortcut arguments. The game
chooses the first secondary monitor for the flight view and opens a
separate crew console window. Test display placement, COM-port discovery
and controller input on the ThinkPad before relying on a wake shortcut.
