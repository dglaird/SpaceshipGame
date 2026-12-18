# Dual-mode cockpit firmware

The four flight sketches and the Panel 5 touchscreen sketch support both a powered standalone dashboard and a computer-controlled cockpit. Install the appropriate sketch for each controller. The wiring and USB protocol version remain the same.

## Standalone behavior

| Controller | Local test behavior |
| --- | --- |
| ESP32_1 | Each Panel 1 rocker controls its light. The Panel 6 OLED lists rocker positions. |
| ESP32_2 | Panel 5 Button 1 toggles all seven small lights on Panels 3 and 5. The Panel 5 rocker controls its large lamp. The OLED shows the dial and both short sliders. |
| ESP32_3 | Panel 4 rocker controls both lamps. Its OLED shows the radial dial and rocker state. Each Panel 6 small button toggles its respective lamp, and Button 4 also toggles the large red lamp. Panel 6 slider values are reported over serial. |
| ESP32_4 | Either row of Panel 2 buttons toggles its corresponding lamp. Panel 5 Buttons 2 and 3 and the large Panel 6 button each toggle a randomly selected Panel 2 lamp. |
| ESP32_SYSTEMS | The touchscreen shows its local pages and diagnostics, including the color test. |

A valid display, dashboard or touchscreen state frame enters host mode. A discovery hello alone does not take control. After three seconds without a valid command frame, the board returns to standalone mode. Rocker lamps follow their actual positions. Button-toggle lamps restart off when returning from a host session.

## Host contract

Unreal and the Python simulator own all gameplay decisions. The four flight controllers report the same debounced input levels, press counts, analog readings, and actual lamp outputs in either mode. IDs are the same as in [Controls.json](../Content/Cockpit/Controls.json). Existing message types and their field names remain compatible with the v0.1.3 game.

A host may send a complete `lamp_outputs` object in its regular dashboard or display frame. Keys identify each physical lamp and Boolean values indicate the desired output. Any lamp omitted from an explicit frame is off. This takes priority over legacy launch and station fields. The host calculates flashing and other effects and sends the resulting lamp states. The OLED and touchscreen display host telemetry and messages while connected. The game currently assigns gameplay behavior to a subset of controls; additional control meanings can be implemented in the host without replacing firmware.

For example, a rocker input will always report its physical position. In one game state the host might use that position to activate a lamp, while another state might assign it a communications action. Only the host's interpretation changes. Use the same control IDs for desktop simulation and USB hardware.

The serial protocol runs at 115200 baud. Close other serial clients before connecting the game or simulator.

## Mac verification

All five sketches compiled and uploaded to the identified USB controllers. A serial test confirmed that all four external boards report standalone mode, accept an explicit host frame with every lamp off, accept a frame that lights only one selected lamp, clear it, and return to standalone mode after the timeout. The rocker-controlled outputs matched the current input levels after fallback. The touchscreen reported firmware 2.4 and acknowledged a valid state frame. The eight existing Python simulator tests also passed. Physical interaction with every button, dial, slider and touchscreen page, and an end-to-end flight session remain to be tested.
