# Flow input protection - revision D

Both GPIO25/YF-B1 and GPIO26/YF-B10 now have the same protection. R5/R7 remain the existing remote 10 kOhm pull-ups at the sensors and are excluded from board placement and the assembly BOM.

## PCB components

| References | Function | Part | JLCPCB ID | Footprint |
|---|---|---|---|---|
| R9-R11, R12-R14 | Three series resistors per signal, 3 kOhm total | UNI-ROYAL 1206W4F1001T5E, 1 kOhm 1%, 0.25 W | C4410 | R_1206_3216Metric |
| D2, D3 | Reverse clamp across each PC817 input LED | Changjing 1N4148WS | C2128 | D_SOD-323 |
| R6, R8 | Output pull-ups to 3.3 V, changed from 3.3 kOhm to 10 kOhm | UNI-ROYAL 0603WAF1002T5E | C25804 | R_0603_1608Metric |

All three selected part numbers were listed as JLCPCB Basic and eligible for SMT assembly when checked on 2026-09-12. Classification and stock must be checked again at ordering; no stock is reserved.

- https://jlcpcb.com/partdetail/C4410
- https://jlcpcb.com/partdetail/2485-1N4148WS/C2128
- https://jlcpcb.com/partdetail/C25804

The incoming signal passes through all three resistors before reaching PC817 pin 1. D2/D3 cathode (pin 1, banded end) connects to PC817 pin 1; diode anode (pin 2) connects to GND_FIELD and PC817 pin 2. This limits forward current if the signal is accidentally tied directly to 24 V and clamps reverse voltage on the optocoupler LED. Place the resistors near the field connector and the reverse diode close to the optocoupler, with short field-return wiring.

Three resistors spread dissipation while using one Basic part number. This is not a redundant safety architecture: component failures are not included in the calculation. This circuit does not protect the sensors' supply wiring from shorts; supply protection is outside this change.

## Calculations and limits

At nominal 24 V and an assumed 1.2 V LED drop, normal LED current is (24 - 1.2)/(10000 + 3000) = 1.75 mA. The PCB output pull-up is increased to 10 kOhm to reduce required collector current to approximately 0.3 mA.

For a sustained signal connection to +/-30 V, disregarding diode forward voltage and checking all +/-1% series-resistor tolerance corners, maximum current is 10.10 mA and maximum dissipation in any resistor is 0.1017 W. The 0.25 W resistor rating must still be derated for the actual PCB temperature. This is a bounded miswire calculation, not an ESD, lightning or IEC surge qualification; no TVS or surge-energy qualification was added.

For an assumed normal supply range of 20.4-28.8 V (not a confirmed supply specification), remote resistor tolerance +/-1%, 3.3 V rail +/-5% and a conservative 1.4 V LED drop, the worst low-supply LED current is 1.45 mA. Holding the output below 0.3 V requires effective collector/input current ratio of about 22.1% at that operating point.

The PC817 family minimum CTR is specified at 5 mA input and 5 V collector-emitter voltage, not at this low-current saturated operating point. Therefore this calculation states the requirement, not a guaranteed PC817 margin. Keep prototype validation of output LOW/HIGH levels, supply and temperature range, and pulse timing as a production gate. The higher pull-up resistance can lengthen output rise time. Select and verify the exact optocoupler part/rank before production; the existing PC817 symbols/footprints are retained in this revision.

PC817 reference: https://global.sharp/products/device/lineup/data/pdf/datasheet/PC817XxNSZ1B_e.pdf

## Validation

KiCad ERC: zero violations. Exact comparison of all 26 expected net endpoint sets passes, including both reverse-diode polarities, all series resistors, unchanged GPIO assignments and remote resistor exclusions. Resistor tolerance/fault calculations are reproduced by `validate_input_protection.py` and saved in `validation.json`. No hardware test was performed. PCB layout and the complete JLCPCB manufacturing package remain pending.
