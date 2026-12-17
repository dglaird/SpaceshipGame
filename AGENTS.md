# SpaceshipGame

Read [the Mac and ThinkPad handoff](Docs/Handoff.md) at the start of a session. Use the linked release notes and current game guide for details, then verify behavior in code when changing it.

When work changes a release, cockpit wiring, setup steps, or a known issue, update the handoff alongside the change. Record which platform and hardware were tested. Put detailed release history in release notes and design decisions in the game guide. Keep player records, profile photos, PINs, and local machine credentials out of Git.

Keep serial I/O and joystick polling off the game thread. Use the shared cockpit actions and lamp outputs for the real and simulated dashboard, and update the control catalog, flight firmware, and simulator together when their shared behavior changes.
