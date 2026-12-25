# Schmitt-trigger wiring

U7 is a single 74HC14D at 3.3 V (SOIC-14, JLCPCB C5605). Its six inverters are distributed across the pulse-conditioning and restart-latch sheets.

| Input | U7 pins, input → output | Destination |
|---|---|---|
| FLOW_B1_RAW | 1 → 2 | FLOW_B1, GPIO25 |
| FIELD_OK_RAW | 3 → 4 | FIELD_OK, active high |
| FLOW_B10_RAW | 5 → 6 | FLOW_B10, GPIO26 |
| GND | 9 → 8 | Spare output, open |
| LOW_FLOAT_RAW | 11 → 10 | LOW_LEVEL_OK |
| HIGH_FLOAT_RAW | 13 → 12 | HIGH_LEVEL_OK |

Pin 14 is +3V3 and pin 7 is logic GND. C5 (100 nF) bypasses the supply. R6 and R8 pull the optocoupler collectors up to 3.3 V. Each flow GPIO sees the inverse of the collector signal. Swap the configured counting edge if the firmware should timestamp the same physical transition as the previous two-stage circuit.

The pump and valve rearm GPIOs connect directly to the rising-edge clock inputs on U15. R36 and R37 hold those inputs low during ESP32 reset.
