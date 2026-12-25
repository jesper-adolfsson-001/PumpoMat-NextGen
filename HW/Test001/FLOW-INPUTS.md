# Two flow-sensor inputs — revision B

Added as a second sheet, **Flow inputs**, in Test001. The original LED, buttons
and TFT remain on the main sheet. The LED GPIO changed from 25 to 16.

| Function | ESP32 pin | Optocoupler | Remote resistor | PCB pull-up |
|---|---|---|---|---|
| YF-B1 | GPIO25 | U3 PC817 | R5 10k to 24 V | R6 3.3k to 3V3 |
| YF-B10 | GPIO26 | U4 PC817 | R7 10k to 24 V | R8 3.3k to 3V3 |
| LED | GPIO16 | — | — | Existing R1 330 ohm in series |

Both channels reproduce the user-confirmed existing wiring:

- Sensor V+ connects to +24V_FIELD; sensor GND connects to GND_FIELD.
- The 10k resistor is close to the sensor, between +24V_FIELD and SIGNAL.
- SIGNAL returns to PC817 anode, pin 1. Cathode, pin 2, connects to GND_FIELD.
- PC817 collector, pin 4, connects to the GPIO and the 3.3k pull-up to 3V3.
- PC817 emitter, pin 3, connects to ESP32 GND.

Sensor output off -> optocoupler LED on -> GPIO LOW. Sensor output sinking ->
optocoupler LED off -> GPIO HIGH. Count one edge per pulse using PCNT in firmware.
Each sensor needs its own pulses-per-volume calibration. Firmware was not changed.

U5 and U6 represent the external sensors by terminal function. Their symbolic
pin identifiers do not specify a physical connector order. R5/R7 are shown for
documentation of the remote wiring, not as a request to add duplicate PCB resistors.
J1 represents the existing 24 V supply connection; no new power converter is added.

The existing 24-to-5 V DC/DC is outside these sheets. GND_FIELD and ESP32 GND are
named separately to show the two optocoupler sides; whether they connect through
the existing power system depends on the actual DC/DC wiring. This drawing does
not claim galvanic isolation or specify a new grounding arrangement.

No transient suppressors, reverse-LED protection diodes, extra filters, or buffers
were added. Those remain optional proposals for a later revision.

Validation: KiCad 10.0.6 ERC reports zero errors/warnings on both sheets. All 20
net endpoint sets were checked against the intended wiring, including both PC817
pin assignments, the two GPIOs, and LED GPIO16. This does not constitute a new
hardware or environmental qualification of the user's existing interface.

Reference: [Sharp PC817 datasheet, pinout](https://www.learnabout-electronics.org/Downloads/PC817-optocoupler.pdf).

After reloading Test001 in KiCad, open the **Flow inputs** sheet in the hierarchy.
Preserve any unsaved editor changes separately before reloading from disk.
