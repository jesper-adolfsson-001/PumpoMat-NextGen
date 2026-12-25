# JLCPCB assembly requirements

Updated 2026-09-21.

Revision F adds tank float inputs, supply monitoring, two hardware restart latches, and pump/valve coil drivers. See `Test001/TANK-CONTROL.md` and `TANK-BOM.csv` in that folder for the new sourcing details. The new electronic devices have JLCPCB part numbers and footprints; connector selections J2–J5 remain pending. These files cover the addition, not a complete manufacturing BOM. All added electronics use SMT footprints. No PCB layout or assembly order has been made.

## Confirmed by the user

- Manufacture the carrier PCB at JLCPCB and maximize parts they can assemble.
- Retain the existing ESP32 USB development board and ST7735 TFT as plug-in modules.
- Two flow sensors: YF-B1 on GPIO25 and YF-B10 on GPIO26; LED on GPIO16.
- Sensor cables are at most 2 m and do not run alongside pump/motor wiring.
- Keep the existing remote 10 kOhm pull-ups near the sensors. Do not duplicate them on the carrier PCB.

## Component selection policy

Prefer JLCPCB Basic components when electrically and mechanically suitable. Use Extended parts where required for protection, connectors or reliable operation. Record manufacturer part number, LCSC/JLCPCB part number, footprint and assembly status for every fitted part. Recheck library classification and stock before ordering; no stock has been reserved.

Use standard SMD packages for the carrier's resistors, capacitors, LED and protection components. Prefer 0603 for low-power passives; choose larger resistor packages where dissipation requires it. Keep SMT parts on one side where practical.

## Initial sourcing selections

Revision C applies the verified R2/R3 and C1/C2/C3 sourcing fields and SMD footprints to the schematic. R1/R6/R8 remain candidate sourcing fields. The ESP32 socket-pair footprint is assigned; R5/R7 are explicitly excluded from the board and BOM. See `esp32-assembly-design/ASSEMBLY-REV-C.md` for details and remaining work.

| References | Selection | Package | Verification |
|---|---|---|---|
| R2, R3 | UNI-ROYAL 0603WAF1002T5E, C25804, 10 kOhm 1%, 100 mW | 0603 | JLCPCB page lists Basic and SMT assembly |
| C1, C2, C3 | YAGEO CC0603KRX7R9BB104, C14663, 100 nF 50 V X7R 10% | 0603 | JLCPCB page lists Basic and SMT assembly |
| R1 | UNI-ROYAL 0603WAF3300T5E, C23138, 330 Ohm | 0603 | Candidate; current JLCPCB classification and stock not confirmed |
| R6, R8 | UNI-ROYAL 0603WAF3301T5E, C22978, 3.3 kOhm | 0603 | Candidate; current JLCPCB classification and stock not confirmed |
| U3, U4 | SMD phototransistor optocoupler replacing DIP PC817 | To be selected | Check pin mapping, CTR at actual LED current, temperature and switching behavior before substitution |

Sources:
- https://jlcpcb.com/partdetail/C25804
- https://jlcpcb.com/partdetail/C14663
- https://www.lcsc.com/product-detail/Chip-Resistor-Surface-Mount_UNI-ROYAL-Uniroyal-Elec-0603WAF3300T5E_C23138.html/

## Input protection direction

Revision D adds three 1 kOhm / 0.25 W Basic resistors in series per signal (C4410) and an antiparallel 1N4148WS Basic diode (C2128) across each optocoupler LED. R6/R8 change to 10 kOhm Basic pull-ups (C25804) to reduce collector current demand. R5/R7 remain remote and excluded from PCB/BOM. See `esp32-protected-design/INPUT-PROTECTION.md` for calculations, part sources and the low-current optocoupler validation requirement.

Revision E adds U7, Nexperia 74HC14D,653 (Basic C5605), using two inverter stages per channel at 3.3 V, and C5 100 nF (Basic C14663). See `esp32-schmitt-design/SCHMITT-TRIGGERS.md`. TVS protection and sensor-supply current limiting remain candidates; those measures are not included. Cable length alone does not establish surge immunity.

## Assembly boundaries and remaining work

The ESP32 development board, display, remote sensors and remote pull-up resistors are external items, not carrier-PCB assembly items. Select sockets/headers and sensor connectors separately. Through-hole connector assembly availability must be checked; allow hand fitting if necessary.

The user confirmed two ESP32 rows of 19 pins at 2.54 mm pitch and measured 1 inch (25.4 mm) between row centres. Use two 1x19 sockets with these spacings; each row spans 45.72 mm between its first and last pin centres. The supplied PDFs establish the electrical header order. See `Component-DataSheets/REVIEW.md` for the extracted pin mapping and display findings. Socket part selection, pad dimensions and physical footprint implementation remain pending.

The existing 24-to-5 V converter is outside the current schematic. The PCB layout is not yet complete. Gerbers, assembly BOM and component-placement files must be generated and checked after footprints and layout are finalized; this document is not an order-ready manufacturing package.
