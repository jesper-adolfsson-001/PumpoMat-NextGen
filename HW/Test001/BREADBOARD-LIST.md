# Breadboard shopping list for the ESP32 water controller

Quantities cover both flow inputs, both tank interlocks, both coil drivers and the display controls. Reuse the ESP32 board, TFT, flow sensors, floats, relay, valve, DC supplies and resistors already on hand.

| Qty | Component | Function and supplier |
|---:|---|---|
| 1 | 74HC14, DIP-14 | U7, Schmitt inverter. [Electrokit](https://www.electrokit.com/74hc14-dip-14-hex-inverter-with-schmitt-trigger-1) |
| 1 | 74HC08, DIP-14 | Interlock AND gates. [Electrokit](https://www.electrokit.com/74hc08-dip-14-quad-2-input-and-gate-1) |
| 1 | 74HC74, DIP-14 | Pump and valve restart latches. [Electrokit](https://www.electrokit.com/en/74hc74n-dip-14-dual-d-type-flip-flop-with-set-and-reset) |
| 1 | 74HC00, DIP-14 | Command logic. [Electrokit](https://www.electrokit.com/74hc00-dip-14-quad-2-input-nand-gate-1) |
| 7 | PC817C, DIP-4 | Through-hole substitute for EL357N-C. Verify flow pulse timing at maximum flow. [Electrokit](https://www.electrokit.com/en/pc817c-dip-4-optokopplare-35v-50ma) |
| 1 | TL431ACLP, TO-92 | Field-supply threshold reference. Check REF, anode and cathode pinout. [Electrokit](https://www.electrokit.com/en/tl431aclp-to-92-justerbar-spanningsreferens-2.5-36v) |
| 3 | 2N3906, TO-92 | Q1, Q5 and the breadboard backlight switch Q9. [Electrokit](https://www.electrokit.com/2n3906-to-92-pnp-40v-200ma) |
| 2 | IRF530, TO-220 | Q2 and Q6 coil switches, using the 12 V clamped gate driver as drawn. [Electrokit](https://www.electrokit.com/en/irf530n-to-220-n-ch-100v-17a) |
| 4 | 1N4148 | Input clamps. [Electrokit](https://www.electrokit.com/1n4148-do-35-75v-300ma) |
| 2 | BZX55C12 | 12 V gate clamps. [Electrokit](https://www.electrokit.com/bzx55c12v-do-35-12v-500mw) |
| 2 | 1N4007 | Bench substitutes for the SS110 coil steering diodes. [Electrokit](https://www.electrokit.com/en/1n4007-do-41-1000v-1a) |
| 2 | 1.5KE15CA | Axial TVS substitute, one in series with each steering diode as drawn. The clamp voltage differs slightly from SMAJ12A and can affect coil release time. [Electrokit](https://www.electrokit.com/1.5ke15ca-do-201-15v-1500w-spanningsskydd) |
| 12 | 100 nF ceramic, 50 V X7R, 5.08 mm pitch | C1–C3, C5–C9 and C11–C14. Fit logic bypass capacitors beside the IC supply pins. [Electrokit](https://www.electrokit.com/en/keramisk-mlcc-100nf-50v-x7r-5mm) |
| 1 | 1 µF ceramic | C15, ESP32 EN to GND. [Electrokit](https://www.electrokit.com/keramisk-mlcc-1uf-50v-x5r-2.54mm) |
| 1 | 10 µF radial electrolytic | C4, TFT supply. Connect negative to GND. [Electrokit](https://www.electrokit.com/en/el.lyt-10uf-25v-85c-5x11mm) |
| 3 | Normally open momentary button | Panel keys, if needed. [Electrokit](https://www.electrokit.com/tryck-pcb/) |
| 1 | Red LED | Panel indicator, if needed. [Electrokit](https://www.electrokit.com/ktl030adi-s-lysdiod-rod-3mm-2500mcd-diffus) |
| 1 | Removable breadboard jumper wire | Simulates the U12 reset output during bench tests. |

## Bench wiring changes

Power U7 pin 14 from 3.3 V, connect pin 7 to GND and fit C5 (100 nF) between them.

| U7 gate | Input pin | Output pin | Signal |
|---|---:|---:|---|
| A | 1 | 2 | YF-B1 raw to ESP32 GPIO25 |
| B | 3 | 4 | FIELD_OK_RAW to FIELD_OK |
| C | 5 | 6 | YF-B10 raw to ESP32 GPIO26 |
| D | 9 | 8 | Spare. Ground pin 9 and leave pin 8 open. |
| E | 11 | 10 | Low float raw to LOW_LEVEL_OK |
| F | 13 | 12 | High float raw to HIGH_LEVEL_OK |

Connect GPIO13 directly to U15 pin 3 (pump clock) and GPIO14 to U15 pin 11 (valve clock). Retain pull-downs R36 and R37. The latch still samples on the rising rearm edge. Both flow GPIOs now see the inverse of their raw inputs. To count the same physical transition as before, swap the selected edge in firmware.

For each flow channel, use a 3.3 kΩ, 0.5 W cable pull-up and a 1.2 kΩ, 1 W series resistor from your stock. Test the relay contacts with a continuity meter and keep the 230 V motor circuit off the breadboard.

## TFT backlight switch on the breadboard

Use the third 2N3906 for Q9. Check the emitter, base and collector against the datasheet for the transistor in hand. Use resistors from your stock.

| Connection | Breadboard wiring |
|---|---|
| Emitter | Connect to ESP32 +3.3 V. |
| Collector | Connect directly to the LED pin of the TFT module with its built-in series resistor. |
| Base drive | Connect GPIO5 through 1 kΩ to the base. Use the 1 kΩ from R80 here, in series with GPIO5. |
| Base pull-up | Connect 10 kΩ between base and emitter (+3.3 V) to keep the light off during reset. |

GPIO5 LOW turns the backlight on. GPIO5 HIGH turns it off.

## Manual reset test with U12 omitted

This jumper simulates the supervisor output, LOGIC_OK. Use LEDs or a meter to observe the outputs, with the pump and valve disconnected.

1. With power off, leave U12 out. Fit R33 (10 kΩ) from +3.3 V to LOGIC_OK. Connect LOGIC_OK to **logic GND** with the removable jumper. LOGIC_OK feeds pins 10 and 13 of U14.
2. Apply power with the jumper fitted. Both armed outputs on U15 (pin 5 for the pump and pin 9 for the valve) should be LOW.
3. With the floats and supplies safe and both commands LOW, remove the jumper. R33 pulls LOGIC_OK HIGH. Both armed outputs should stay LOW until you pulse the respective REARM input HIGH and then LOW.
4. After arming, refit the jumper. Both armed outputs should go LOW immediately. Remove it again and verify they stay LOW until a fresh rearm pulse. Refit the jumper before each power-up.

This test verifies how the latches respond to reset. Testing automatic power-up reset, the 2.93 V brownout threshold and the recovery delay requires the actual supply supervisor.
