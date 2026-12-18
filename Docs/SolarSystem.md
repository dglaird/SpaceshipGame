# Solar System flight test

In the packaged game, choose your crew, then change **Destination** from
**Test** to **Solar System** on the launch screen. The starting area is Earth.
This flight is unscored and uses the same crew and profile settings as Test.

| Control | Action |
| --- | --- |
| Joystick hat down/up or `[` / `]` | Change speed range from 1 through 10 |
| Throttle slider or Q/E | Set speed within the current range |
| Radar screen | View the heliocentric navigation contacts |
| N | Cycle Earth, Saturn, Moon, Mars and Venus (excluding current location) |
| J, then big red button or Enter | Arm and confirm the selected jump |
| Touchscreen NAV → Next target → Arm jump → Confirm jump | The same jump using Panel 5 |
| Esc | End flight |

Full throttle spans 2 km/s in range 1 to 500 km/s in range 10. The game
interpolates toward the commanded speed. Turn back toward the flight area
if the boundary stops forward motion. Each destination is a bounded orbital
flyby. The Moon is a jump destination. Arrival is above the lunar limb, with Earth and the Moon both in view. The Moon also has a minimum approach altitude. The cockpit instruments display speeds in km/s and coordinates and distances in km. The TV flight view is text-free.

Update the OLED firmware to 1.6 and touchscreen firmware to 2.3 to see the
new readouts on the hardware. The updated firmware also supports Test
telemetry and the Co-Pilot lamp activity. Close the Arduino Serial Monitor
and Python bench simulator before launching. The keyboard controls work
without the panels.

## Scale and sources

The map uses Sun-centered J2000 ecliptic kilometers. The static coordinates
use JPL's approximate orbital elements for 2030-01-01 00:00 UTC. The
Earth–Moon barycenter approximates Earth's center. The Moon has a circular
inclined orbit with mean radius of 384,400 km and a 27.32-day period. Its
initial phase is a gameplay choice. Mars is at (191291106, -77943291, -6322869) km and Venus is at (-12834106, 106815466, 2209138) km at the same epoch. Flight distances use the player's
integrated position in kilometers. The game projects the planets, rings,
and Sun into camera-relative meshes with their distance-dependent angular
sizes. The bounded region is for orbital flight.

- [JPL approximate positions](https://ssd.jpl.nasa.gov/planets/approx_pos.html)
- [NASA Moon facts](https://science.nasa.gov/moon/facts/)
- Earth, Earth clouds, Moon, Saturn, Saturn rings, Mars, Venus atmosphere, Sun, and the Milky Way panorama textures
  from [Solar System Scope](https://www.solarsystemscope.com/textures/),
  licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
  The images were imported and mapped to Unreal materials.

## Mac dual-display mode

Set the MacBook as the main display in System Settings and extend the desktop
to the external screen. Quit the game before launching with new arguments.

```bash
open "$HOME/Coding Projects/Builds/SpaceshipGame-v0.0.8-macOS/Mac/SpaceshipGame.app" --args -windowed -CockpitTV -CockpitDisplay=1
```

The crew console uses the main display. External displays are numbered from
left to right in the desktop arrangement, then from top to bottom if their
left edges match. Use `-CockpitDisplay=2` for the second external display.
