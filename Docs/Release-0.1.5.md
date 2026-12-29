# SpaceshipGame v0.1.5

- Free Fly is the only game mode. It retains the former Main Travel launch sequence, age-based roles, state scheduler and cooperative relay task.
- Solar System is the only destination. Every new flight starts at Earth and uses the five existing jump destinations.
- The crew setup screen shows the fixed mode and environment and still allows role-specific difficulty selection. Quick Start and Fly again use the same launch sequence.
- The catalog mode ID is `free_fly`; both Unreal and the Python simulator use it. Older playthroughs retain their original mode and mission labels.
- The physical cockpit launcher specifies 1920 × 1080 for the current TV setup. The existing v0.1.4 firmware and control protocol are compatible.

## Run

Open **Start Physical Cockpit.command** or **Start Laptop Cockpit.command** in the Mac release folder. The existing local profile database and history are shared across releases. To add a portrait, copy a PNG or JPEG under 8 MB into the local `Profile Pictures` folder, open Parent settings, select the profile and enter the filename in the portrait field, then save.

No new ship states were added in this release.
