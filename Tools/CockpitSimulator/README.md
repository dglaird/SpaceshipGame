# Ship systems touchscreen and console controls

## December 4 four-board bench test

Upload the matching sketch under `Hardware/BenchTests/esp32_N_bench` using
**ESP32 Dev Module**. Keep the sketch folders together with their shared headers.
Use **U8g2** and **ArduinoJson 7**. Connect one board at a time for uploads, then
close Arduino Serial Monitor and quit the game before connecting the boards to
the simulator. The existing 3.5-inch touchscreen can connect under
**ESP32_SYSTEMS** with its current sketch.

| Board | Bench behavior |
|---|---|
| ESP32_1 | Five Panel 1 rockers control their matching lamps locally. The Panel 6 SSD1309 OLED shows their states. |
| ESP32_2 | Panel 5 OLED shows simulated throttle and speed. Button 1 answers the Co-Pilot 22 mm lamp prompt and also drives the first pair of 6 mm lamps while held. The Panel 5 rocker controls the second pair. The Panel 3 rocker drives its three indicators. Panel 3 and 5 pots report raw readings. |
| ESP32_3 | Panel 6 buttons drive their corresponding lights while held. Button 1 uses D5. Panel 6 slider and Panel 4 pots report raw readings. The Panel 4 rocker drives both Panel 4 lights. Its OLED test assumes a 128×64 I²C SH1106. |
| ESP32_4 | Panel 5 Button 2 acknowledges the alarm, Button 3 acknowledges the message, and the Panel 6 large button simulates a hit. These actions require the simulator. |

With the simulator running, select each USB port in its corresponding controller
card and click **Connect**. The cards show live input states, activation counts,
GPIO output states and raw ADC readings. Verify physical lamps separately. Leave
the large button's lamp holder disconnected until its voltage is confirmed, as
specified in the December 4 wiring workbook. The ESP32_4 bench scope is Panels
5 and 6. The Panel 3 HDMI screen can show the browser via the computer.

The rest of this guide covers the original Panel 5 sketches and simulator controls.

The simulator runs in Python for bench testing. The packaged macOS game talks to the panels directly over USB. Quit one before using the other so the serial ports are available. Two USB-connected ESP32s exchange
newline-delimited JSON with it. Both boards can share a powered USB data hub.
No GPIO wires connect the two boards to one another.

| Device | Default friendly name | Firmware role |
|---|---|---|
| Standalone ESP32 with GPIO25 button and SH1106 OLED | Console Controls | ESP32_2 |
| ESP32 built into the ESP32-3248S035 3.5-inch screen | Ship Systems Touchscreen | ESP32_SYSTEMS |

The touchscreen is a ship systems interface, not a radar display. The old
`Arduino/panel5_radar` sketch is an unused earlier prototype. Use `panel5_systems`.

## Run the simulator

Double-click **Start Simulator.command**, or use Terminal:

```sh
cd "$HOME/Coding Projects/SpaceshipGame/Tools/CockpitSimulator"
.venv/bin/python simulator.py
```

Then open http://127.0.0.1:8765 . Leave Terminal running. Control+C stops Python.
The project environment already has pyserial installed. On a new computer,
create it using `python3 -m venv .venv`, then install with
`.venv/bin/python -m pip install -r requirements.txt`.
If the port is occupied, close the old simulator first or pass `--port 8766`.

## Use the touchscreen preview

The browser contains the same four pages as the physical screen:

- **Overview:** throttle, speed in cm/s, incoming message, latest event,
  and Acknowledge Alarm. This clears the alarm state on both screens.
- **Engineering:** stick X, stick Y, twist, and throttle slider. The simulator provides sliders to test these values.
- **Comms:** incoming message and Acknowledge Message. Sending a new message
  resets its acknowledgment flag.
- **Diagnostics:** USB state, hardware ID, touch-controller profile, and a color
  test. The physical board additionally shows uptime. Color testing is local to
  the screen where you press the test button.

Select a tab or acknowledgment button directly on the browser preview to test
the interaction before uploading. The GPIO25 button answers an active Co-Pilot lamp prompt. Enable the Co-Pilot seat in the simulator to test it. Holding the button does not repeat.

## Identify and rename the boards

You may plug both boards in with data-capable USB cables. For the first upload,
connect only the intended board so Arduino IDE's port selection is unambiguous.
After both are programmed, connect both and select a different USB port in each
controller card. Close Arduino Serial Monitor before Python opens either port.

The simulator verifies the firmware role before sending commands. If you select
the wrong board it reports the mismatch. Each updated sketch also reports its
factory hardware ID, so two identical USB bridge descriptions can be distinguished.
The ID appears in the simulator after a successful connection. Port menus also
show the USB serial number when the operating system exposes one.

Change the name field in a controller card and click **Save name**. Aliases are
saved locally in `controller_names.json` and survive Python restarts. This does
not rewrite the OS USB device name or the board's firmware role. Port names such
as COM4 or `/dev/cu.SLAB_USBtoUART` may still change.

For a firmware-level friendly name, edit `DEVICE_NAME` in the relevant sketch
or `panel5_systems/board_config.h` and upload it. Keep `ESP32_2` and
`ESP32_SYSTEMS` role strings unchanged; routing depends on them. A saved browser
alias takes precedence as the card name. The firmware name remains visible in
the identity details.

## Upload the standalone OLED and button sketch

In Arduino IDE choose the actual classic ESP32 board, normally **ESP32 Dev
Module** for this ESP-WROOM-32 development board. Install the Espressif ESP32
board package, **U8g2**, and **ArduinoJson version 7** using the managers.
This project is pinned to **esp32 by Espressif Systems 3.3.6** with LovyanGFX
1.3.0. Version 4.0.0 failed to compile the display library, so 3.3.6 is installed
on this Mac. Reopen Arduino IDE if it was open during that package change.

Open `../../Hardware/Panel5/panel5_oled/panel5_oled.ino` and upload to the standalone board.
Your existing GPIO25 button behavior is retained; the updated sketch adds a
friendly name and hardware ID. An already working older version still works
with the simulator, but cannot report those new identity details.

With power disconnected, verify:

| Connection | Standalone ESP32 |
|---|---|
| Button normally-open contact | D25 / GPIO25 |
| Other button contact | GND |
| OLED GND | GND |
| OLED VCC | 3V3 |
| OLED SCK/SCL | GPIO22 |
| OLED SDA | GPIO21 |

Only USB powers the ESP32. No external 5 V or 12 V goes into the button circuit.
The optional 22 mm 12 V alarm light uses **GPIO26** to the MOSFET module PWM+
input. Module signal GND joins ESP32 GND. The fused 12 V supply feeds module
DC+/DC-. The photographed AD16-22DS indicator is marked AC/DC 12-24V with
terminals X1 and X2, without explicit + or - marks. For the initial 12V DC test,
connect module OUT+ to lamp X1 and module OUT- to lamp X2. This is the chosen
supply/return arrangement, not a polarity marking shown on the lamp. If the
module is commanded on but the lamp stays dark, switch off USB and adapter
power before reversing only the two lamp leads and retesting. The complete
rated indicator does not normally need an additional external LED resistor.
The **22 mm status light** defaults to **Co-Pilot prompts**. Enable the Co-Pilot seat and wait for the light, then press the button to turn it off. Full throttle is available as a bench mode. The simulator also offers **Follow alarm**, **Manual on**, and **Manual off** for bench testing. Reset Ship restores **Co-Pilot prompts** with the seat empty.
The browser distinguishes the requested output from the ESP32's acknowledged
GPIO output; neither confirms actual illumination or measures lamp current.
The sketch turns it off after approximately
three seconds without valid display updates. Never connect module OUT- to
permanent ground because that bypasses its switch. An external 10k pull-down
from PWM+ to GND is recommended to keep the trigger low during board reset.
Use the updated OLED sketch and restart Python after this protocol update.
Keep OLED wiring short. Use one OLED directly for now; do not add a second
same-address OLED until the planned I2C switch is installed.

## Wire colors for this project

Use these colors for future low-voltage DC wiring, and label both ends whenever
a color serves several signal types. They do not apply to mains wiring.

| Color | Function |
|---|---|
| Black | Ground / DC negative |
| Red | +12 V |
| White | +5 V |
| Blue | +3.3 V |
| Green | Data / control signal, including SDA and MOSFET PWM+ |
| Yellow | SCK/SCL, button input, or switched-negative lamp return; label function |

### Add and test the 22 mm light

The existing button remains on GPIO25, OLED SDA on GPIO21 and SCK on GPIO22.
The new light output is GPIO26 on the standalone Console Controls ESP32, not
the ESP32 built into the 3.5-inch touchscreen.

Unplug USB and the 12 V adapter before changing wires. Use the MOSFET terminal
names shown on your module, rather than inferring position from its orientation.

| From | To | Wire color |
|---|---|---|
| Adapter +12 V | Suitable branch fuse, then MOSFET DC+ | Red |
| Adapter negative | MOSFET DC- | Black |
| MOSFET OUT+ | Lamp X1 | Red |
| MOSFET OUT- | Lamp X2 | Yellow, label LIGHT RETURN |
| ESP32 GPIO26 / D26 | MOSFET PWM+ | Green, label GPIO26 |
| ESP32 GND | Module signal GND and common adapter-negative reference | Black |

The photographed AD16-22DS lamp is marked AC/DC 12-24 V. It has X1/X2 names
without explicit +/-. The table is the initial supply/return arrangement. If
the command and module are on but the lamp remains dark, disconnect both power
sources before reversing only the two lamp leads and retesting. This is a
complete rated indicator, so no added LED resistor is normally required.

Separate lever connectors can distribute red +12 V and black negative. All
openings in a common connector are electrically joined: never mix those rails.
Keep the yellow switched-negative light lead separate from permanent black
ground, or the MOSFET is bypassed. Lamp current returns through the module and
adapter wires, not through ESP32 headers. Use a 10k pull-down from PWM+ to GND
to hold the trigger off during reset or loss of ESP32 power.

1. Leave the 12 V adapter unplugged. Disconnect Console Controls in the browser
   to release its port. Open `../../Hardware/Panel5/panel5_oled/panel5_oled.ino` in Arduino IDE.
2. Select ESP32 Dev Module and the standalone board's USB port. Upload. The
   existing U8g2 and ArduinoJson 7 libraries are still used. Firmware version is
   `panel5_oled_button_lamp_1.5`. Upload the updated systems sketch for the new touchscreen telemetry.
3. Close Arduino Serial Monitor. Stop Python with Control+C, then relaunch
   Start Simulator.command. Refresh http://127.0.0.1:8765 and reconnect Console
   Controls. Restarting Python is necessary to load the new lamp command.
4. Select Manual off in the 22 mm status light card. Wait for the ESP32 output
   report to say OFF. Then connect the 12 V adapter.
5. Select Manual on and check the physical lamp illuminates. Select Manual off
   and check it goes dark. The ESP32 report confirms GPIO level, not lamp power.
6. Select Co-Pilot prompts, enable the Co-Pilot seat, wait for the lamp, and press the physical button. Check that the lamp switches off and the queue schedules another prompt.
7. While the ESP32 stays powered, disconnect it in the simulator: the light
   should turn off within about three seconds. The hardware pull-down handles
   reset/unpowered periods when firmware cannot drive GPIO26.

The ESP32 stays USB-powered. Never connect +12 V to its power or GPIO pins.
GPIO26 drives only the module trigger. Final fuse and cable ratings must suit
the actual low-current lamp branch. The physical illumination and wiring tests
above require the assembled hardware and are not established by compilation.

The OLED shows OLED READY. Without Python connected, pressing the button shows
BUTTON WORKS and a local count. In the browser select its port under Console
Controls and Connect. Presses now change the actual simulator state and both
screen packets. The OLED shows LINK LOST after about three seconds without updates.

## Upload the ship systems touchscreen sketch

1. Disconnect the standalone board for this first upload. Connect the 3.5-inch
   ESP32-3248S035 with micro-USB. Do not attach external power simultaneously.
2. In Arduino IDE install **LovyanGFX** and **ArduinoJson version 7**. LovyanGFX
   1.3.0 is already installed on this Mac. This new sketch does not use TFT_eSPI.
3. Open `../../Hardware/Panel5/panel5_systems/panel5_systems.ino`. Keep its `board_config.h`
   tab/file in the same folder. The board profile is self-contained.
4. Select **ESP32 Dev Module** and the USB port belonging to this screen. The
   classic 4 MB board configuration is used. Click Upload; no upload has been
   performed automatically by this project setup.
5. You should see SHIP SYSTEMS and an offline overview. Pressing its tabs works
   once touch is ready. Its internal screen/touch wiring needs no added wires.
6. If it shows **Touch setup: hold BOOT 2 seconds**, disconnect it in the
   simulator, hold its onboard BOOT button for two seconds, then release and
   follow the calibration targets using a finger or suitable nonmetallic stylus.
   Calibration is saved on the board. Reconnect after calibration; a USB session
   may time out while calibration runs. Hold BOOT again later to recalibrate.
7. Connect both boards. Choose the touchscreen port under Ship Systems
   Touchscreen, then Connect. Its status should change from OFFLINE to NORMAL.

### Touch variant detection

The factory family includes capacitive GT911 (`C`) and resistive XPT2046 (`R`)
variants. With no suffix visible, the sketch reads the GT911 product ID over I2C.
If a GT911 answers, it uses capacitive touch. Otherwise it uses the documented
resistive profile and requires calibration before allowing touch actions.
This fallback does not prove the physical board is R: a failed capacitive probe
can also result from a different revision or connection fault.

The supplied profile is ST7796, 320x480 native resolution, landscape rotation 1.
LCD SPI uses SCLK14/MOSI13/MISO12, CS15/DC2 and backlight27. Capacitive touch uses
SDA33/SCL32 and reset25; the interrupt is not driven because some revisions ground
it. Resistive touch uses the LCD SPI bus with CS33. See the source references below.

If capacitive touch does not respond, inspect the board/order information before
changing `TOUCH_VARIANT` in `board_config.h`: 0 auto, 1 force C, 2 force R. If R
calibration never responds, do not keep guessing pins; verify the variant. If the
LCD is blank or colors/orientation differ, compare the actual board revision to
its supplier's schematic/example. Compilation cannot verify physical hardware.

## First complete interaction test

1. Connect both named controllers. Check their distinct role and hardware ID.
2. Press the GPIO25 button. Browser values and the OLED update. The touchscreen
   overview/engineering values should follow.
3. Click Simulate Hit in the browser. Both screens show alarm state.
4. Tap Acknowledge Alarm on the physical screen. The browser alarm checkbox
   clears, and the OLED returns to ALL SYSTEMS NORMAL.
5. Send a new incoming message. Tap Comms, then Acknowledge Message on the
   physical screen. The browser preview should show MESSAGE ACKNOWLEDGED.
6. Unplug one board. Its link should fail without stopping the other. Reconnect
   using its card; current state is resent, and old button presses are not replayed.

Hardware checks are pending until these steps are performed on the actual boards.
Both sketches compiled successfully on this Mac with ESP32 package 3.3.6,
LovyanGFX 1.3.0, ArduinoJson 7.4.3 and the installed U8g2 library. All seven
Python tests passed at that stage. The light-output update adds an eighth test,
covering manual overrides and the lamp command. Browser checks verified alarm acknowledgment and saved
controller names across refresh. Neither sketch was uploaded automatically.
Only one program may own a serial port. For uploads, disconnect that controller
in the simulator first; close Serial Monitor before reconnecting to Python.

## Software checks

Run `.venv/bin/python -m unittest -v` in this directory. Tests cover physical
button packet handling, touchscreen acknowledgments/navigation, saved aliases,
input validation, fragmented/oversized serial messages and local HTTP updates.
Both Arduino sketches should also be compiled for the installed ESP32 package.
An ACK proves firmware handled a packet, not that pixels or touch align correctly.

## Sources

- Board manufacturer specifications, ST7796 and C/R family variants:
  https://cdck-file-uploads-europe1.s3.dualstack.eu-west-1.amazonaws.com/arduino/original/4X/e/5/a/e5a83402ad39aff231016da29fd7ff9fec48a378.pdf
- openHASP's maintained setup for this board and both touch variants:
  https://github.com/HASwitchPlate/openHASP/blob/master/user_setups/esp32/esp32-3248s035.ini
- LovyanGFX custom display configuration and calibration example:
  https://github.com/lovyan03/LovyanGFX/blob/master/examples/HowToUse/2_user_setting/2_user_setting.ino
- pyserial: https://pyserial.readthedocs.io/en/latest/shortintro.html
- U8g2: https://github.com/olikraus/u8g2/wiki/u8g2setupcpp
- ArduinoJson: https://arduinojson.org/v7/api/json/deserializejson/
