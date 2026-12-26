# HW · ESP32 carrier and field interfaces

**Two independent channels control filling and pumping.** Each float carries its channel’s coil current and provides a sensed input. The contact can interrupt power directly, while the logic remembers a recognised trip and requires a fresh re-arm request.

[PumpoMat](../README.md) · [KiCad 10 project](Test001/Test001.kicad_pro) · [Schematic](Test001/Test001.kicad_sch) · [PCB](Test001/Test001.kicad_pcb) · [Firmware pin map](../SW/BASELINE.md#pin-map-retained-from-the-working-firmware)

![Pump channel showing the 24 V circuit through J2, the low float, J4 and the MOSFET, and the 3.3 V permission path through U15, U20 and the optocoupler.](../docs/figures/pump-interlock.svg)

## Trace a low-level trip

1. **Contact opens.** The low float interrupts the 24 V feed to the external Finder relay coil. The pump command can still be high at that instant.
2. **Logic records the trip.** Once the filtered input registers the opening, the clear input resets the pump half of U15 (74HC74). Closing the float again leaves that channel disarmed.
3. **Firmware requests permission.** With the command low and the float and supplies healthy for 50 ms, the [controller](../SW/lib/PumpoMat/src/Controls.cpp) issues a 2 ms re-arm pulse. U15 samples the inverted command on the rising edge.
4. **A separate command starts the pump.** U20 (74HC00) combines the command with permission. The resulting active-low signal drives the optocoupler stage and the low-side MOSFET.

The valve uses the same sequence with the high float. The ESP32 reads the float and field supply signals but has no direct latch readback. The [Windows board model](../SW/simulation/hardware/Board.cpp) exposes those internal states for diagnosis.

## Connector map

The table follows **pad numbers in the [Test001 board file](Test001/Test001.kicad_pcb)**. Use KiCad to identify pad 1 and connector orientation on the board. The diagram above omits suppression and bias components.

| Connector | Signals in numerical order | Role |
| --- | --- | --- |
| J1 | 1–2 field +24 V and field ground, 3–4 external DC/DC 5 V and logic ground | Power input |
| JP2 | 1 DC/DC 5 V, 2 ESP32 5 V | Removable supply link |
| J2 | 1–2 field +24 V and low-float return, 3–4 field +24 V and high-float return | Float loops |
| J4 | 1–2 pump relay coil +/−, 3–4 valve coil +/− | Float-fed positive terminals and switched returns |
| J6 | 1 GND, 2 backlight, 3 reset, 4 DC, 5 CS, 6 MOSI, 7 SCK, 8 3.3 V | ST7735 display |
| J7 | 1 GND, 2 left, 3 centre, 4 right | Active-low keys on GPIO32, 33 and 39 |
| J8 | 1 LED anode, 2 GND | Status LED controlled by GPIO16 |
| J9 | 1 field +24 V, 2 field ground, 3 B1 signal, 4 B10 signal | Meter cable |

The [faceplate](../MECH/Controller%20Holder/README.md) locates the display, LED and keys. The firmware writes the TFT over SPI on GPIO18/23 with CS, DC and reset on GPIO21/22/27. GPIO5 controls the active-low backlight.

## Channel assignments

| Function | Pump | Valve |
| --- | --- | --- |
| Float input | GPIO34 · low level OK | GPIO35 · high level OK |
| Command | GPIO17 | GPIO19 |
| Re-arm | GPIO13 | GPIO14 |
| Load | External 24 V relay coil | Normally closed 24 V valve, 6.3 W |

GPIO36 reports field supply health to the ESP32. The relay’s motor contacts are external to the carrier. See the [revision N circuit notes](Test001/TANK-CONTROL.md) for the coil clamps and remaining bench checks.

### Meter signals

| Board signal | U1 input | [Firmware counter](../SW/src/Esp32Hal.cpp) | Hydraulic path |
| --- | --- | --- | --- |
| J9.4 · `FLOW_B10` after conditioning | GPIO26 | PCNT 0 · inlet | All supply water |
| J9.3 · `FLOW_B1` after conditioning | GPIO25 | PCNT 1 · outlet | Meter branch in parallel with the outlet bypass |

> **Check the meter labels.** The [calibration guide](../SW/PHASE-B.md#bypassed-yf-b10-and-timing-procedure) calls the bypassed outlet sensor YF-B10. The PCB net names and firmware assignments above put `FLOW_B10` on the inlet counter. Confirm the installed sensor models and cable mapping before using those names to select a calibration factor.

## Navigate the design

Open the project with its [local symbols](Test001/WiringModules.kicad_sym) and [footprints](Test001/CarrierModules.pretty/) in place. Follow a signal from the root sheet into the relevant pair of sheets.

| Sheets | What to inspect |
| --- | --- |
| [Flow inputs](Test001/FlowInputs.kicad_sch) → [pulse conditioning](Test001/PulseConditioning.kicad_sch) | Field signals through to the pulse counters |
| [Floats](Test001/TankFloats.kicad_sch) and [supply monitoring](Test001/TankPower.kicad_sch) | Conditions that clear permission |
| [Restart latches](Test001/TankLatches.kicad_sch) → [pump](Test001/PumpDriver.kicad_sch) and [valve](Test001/ValveDriver.kicad_sch) | Re-arm, command decoding and coil switching |

The [original interlock requirements](TANK-INTERLOCK-REQUIREMENTS.md) describe an earlier switching design. Some assembly notes and generation scripts also predate the checked-in PCB. Check their input revision before running anything that writes design files.

Manual tests covered both coil controls, floats, LED, TFT and flow meters. Supply-loss timing, contact bounce and combined fault behaviour still need bench comparison. A shorted MOSFET can energise the coil when its float closes again.
