# Main Travel

**Concept draft · Catalog v0.2**

Main Travel keeps open-ended flight. The pilot flies and the co-pilot helps keep the ship running. After the launch sequence, indicators settle to their ordinary states. The Main Travel baseline leaves indicators dark unless a specific function calls for one. Start the first 15 seconds of free flight when flight controls are enabled, then begin considering issues.

The Panel 6 2.4-inch OLED carries the crew's current message from Game Selection through boot and launch. In flight, it shows All Systems Normal or the highest-priority active issue and its next action. For multiple issues of equal severity, show the oldest first, with a count of other open issues when space permits. After a brief success message, show the next issue or All Systems Normal. Wrap the text to fit the display.

## The shared ship-state catalog

The catalog is shared across game modes. Mode-specific settings such as the Main Travel scheduler live under the game mode ID. Each state has its own game modes field. Filter by the current mode before checking crew eligibility or activating a state, whether activation is random or event-driven. All Systems Normal applies in every mode. Signal Relay Reset applies only in Main Travel.

[Main Travel JSON catalog](../../Content/Cockpit/ShipStates.json)

| Field | Use |
|---|---|
| ID and family ID | Use a stable unique ID for each variant. Group variants under a common family so only one can be active at a time. Display names can be shared by variants. |
| Game modes | Use all for every game mode or a list of stable mode IDs for compatible modes. |
| Kind and active at start | All Systems Normal is the only starting state. Keep current activity, elapsed time and action progress in the playthrough, separate from the catalog. Suspend the normal status while any issue is active. |
| Display message and required action text | These tell the crew what is happening and what to do. Text can vary per variant. |
| Crew requirements | Use all for a state with no crew eligibility restrictions, or specify minimum age and difficulty for each required role. Roles omitted from a state impose no eligibility requirement. Each required role must be occupied and qualify. |
| Activation | Random states have a relative weight among eligible candidates and a cooldown after exit. Future event-driven states can use a named game event or an outcome from another state. |
| Concurrency | Different families can run together up to the configured cap. Exclusive groups prevent known conflicts. Also reserve physical controls and effect targets to prevent concurrent states from claiming the same resource. |
| Initial ship updates | The baseline defines defaults. An issue can declare typed effects on lights, screens, ship systems, the game world or LED strips. The sample declares one indicator blink. Time-scoped issue effects start on entry and release their targets on exit so the game can recompute the effective outputs. Ordered animation steps and permanent effects can be added as named operations when needed. |
| Control overrides | While the issue is active, route a specific input edge to a named action and optionally consume its ordinary game behavior. Unclaimed controls retain their usual behavior. The game validates against an allowed list of controls and effect types. |
| Resolution | Use computer-readable action IDs, assigned roles and counts. The sample requires all listed actions. Future variants can add ordered steps, hold conditions or flight telemetry checks. Timeout and success have their own outcomes. Future timeouts can activate or escalate another state. |

## Crew eligibility

For each required role, first enforce the stated minimum age in completed years. Then compare the age-specific difficulty scores using **2 × age + difficulty offset**, where Easy is 0, Medium is 1 and Hard is 2.

| Player setting | Score |
|---|---|
| Age 4 Easy | 8 |
| Age 4 Medium | 9 |
| Age 4 Hard | 10 |
| Age 5 Easy | 10 |

An age-4 Medium pilot requirement accepts age-4 Medium or Hard and age-5 Easy. Age-4 Easy and age-3 Hard are below its threshold. Apply the same calculation independently to each required role. For example, with an age-4 Medium pilot and an age-2 Easy co-pilot, a joint state is eligible only when both requirements pass. A pilot-only state ignores co-pilot age and difficulty. An empty co-pilot seat excludes co-pilot tasks.

Use one variant per set of requirements and tasks. For a random draw, first filter for eligibility and conflicts, then draw by family weight so adding variants does not make a concept more common. A proposed first selection rule is to choose the most demanding eligible variant within the chosen family, comparing the sum of required role scores among variants with the same role set. Keep variant selection across different role sets open for review.

The first draft checks after the 15-second grace period, then every 10 seconds. Each check has a 50 percent chance to attempt a weighted draw, subject to the issue cap, eligibility and cooldown. These numbers are starting points for playtesting.

## First co-pilot task

**Signal Relay Reset** is an advisory for an age-2 Easy co-pilot. The Panel 5 22 mm lamp blinks slowly and the 2.4-inch OLED says **Signal Relay Needs Reset** and **Press the button by the blinking light**. One fresh press of Panel 5 Button 1 clears the issue. The lamp releases and **Signal Relay Restored** appears briefly. After 30 seconds without a response, the advisory expires without damage. This first task leaves flight controls available and uses the known Panel 5 lamp and button pairing. Lamp color assignments, LED strips and asteroid-related issues belong to later design passes.

When implementation begins, Unreal should own state and eligibility, the simulator should exercise the same catalog, and ESP32 firmware should report physical events and render commanded outputs. Keep the v0.0.11 background HID and serial behavior as a performance baseline.
