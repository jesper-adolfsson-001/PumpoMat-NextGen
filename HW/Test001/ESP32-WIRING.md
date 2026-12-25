# ESP32 + LED + two buttons + ST7735

This is a wiring schematic for an existing USB ESP32-WROOM-32 development board
and an ST7735 SPI display. It is not a bare ESP32 module design or a PCB layout.
U1/U2 use logical pin identifiers, not physical header numbers; their footprints
are intentionally unassigned. Follow the printed GPIO / signal labels.

| Function | ESP32 GPIO | Destination |
|---|---:|---|
| SPI clock | 18 | TFT SCK / SCL |
| SPI data out | 23 | TFT SDA / MOSI |
| TFT chip select | 21 | TFT CS |
| TFT data/command | 22 | TFT DC / A0 |
| TFT reset | 27 | TFT RESET / RES |
| LED | 16 | R1 330 ohm, then D1 anode; cathode to GND |
| Button 1 | 32 | SW1 to GND; 10k pull-up to 3V3 |
| Button 2 | 33 | SW2 to GND; 10k pull-up to 3V3 |

Power the ESP32 from the existing 24-to-5 V DC/DC, or from USB using one source at a time. All GPIO signals are 3.3 V. Buttons read LOW when
pressed. C1/C2 (100 nF) provide about 1 ms RC filtering with the 10k pull-ups;
also debounce for about 20 ms in firmware. GPIO16 HIGH turns on the LED.
For a red LED with approximately 2 V forward voltage, R1 gives about 4 mA.
TFT MISO is not needed for display writes. Its SD-card socket is not wired.

## Display power must match your breakout board

ST7735 identifies the controller, not the breakout's regulator or pin order.
J6 pin 8 (VCC) connects directly to the ESP32 3.3 V rail, as tested on the breadboard.

Q9 switches 3.3 V directly to the TFT LED/BL pin. The display module includes its own backlight series resistor. GPIO5 LOW enables Q9. C3 = 100 nF and C4 = 10 uF
(at least 10 V rated) decouple TFT VCC. All grounds connect together.

## Parts

- U1: existing AZ-Delivery ESP32 USB development board
- U2: existing 1.8-inch ST7735 TFT module, presumed 128x160
- D1: ordinary red LED
- R1: 330 ohm; R2/R3: 10k
- SW1/SW2: normally open momentary pushbuttons (use opposite switched contacts)
- C1/C2/C3: 100 nF ceramic; C4: 10 uF, 10 V or higher

## Validation

KiCad 10.0.6 exported the schematic successfully. ERC reports zero errors or
warnings. The exported netlist is checked against all 14 intended nets, including
LED polarity and GPIO mappings. The TFT supply was verified at 3.3 V on the breadboard.

The original Test001 files are backed up before installation. Save any wanted
editor changes separately before reloading the new schematic from disk.

## References

- [Espressif ESP32-WROOM-32 datasheet](https://documentation.espressif.com/esp32-wroom-32_datasheet_en.html)
- [AZ-Delivery ST7735 display](https://www.az-delivery.de/en/products/1-8-zoll-spi-tft-display): lists 5 V VCC and 3.3 V backlight for that specific product; this has not been confirmed as the user's exact display breakout.

Build scripts in the parent workspace: `build_esp32_design.py` creates the MCP
draft; `polish_esp32_design.py` corrects the LED rotation/pin mapping and replaces
generated stubs with the final wiring and readable field placement.


## Revision B: flow sensors

YF-B1 is on GPIO25 and YF-B10 is on GPIO26. The LED moved to GPIO16. See FLOW-INPUTS.md and the Flow inputs schematic sheet for the PC817 circuits. Both sheets pass ERC; all 20 intended nets match the exported netlist.
