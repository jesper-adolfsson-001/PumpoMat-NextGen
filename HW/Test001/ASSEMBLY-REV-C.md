# Assembly preparation - revision C

ESP32 U1 now represents the carrier's two socket rows and the plug-in board electrically. Its assigned project-local footprint contains 38 pads at 2.54 mm pitch with 25.4 mm row spacing. Pad names match the GPIO/supply identifiers used by the logical symbol; they are not sequential header numbers. The three GND contacts share the GND pad name and net. Unused GPIO contacts remain unrouted. Orientation is component-side view, antenna up and USB down.

The footprint uses KiCad's standard 1x19 socket pad, drill, silk and courtyard geometry. Verify the chosen socket manufacturer's dimensions before ordering. It is a combined placement item for two separately purchased sockets. U1 is excluded from the component BOM: account for two 1x19 sockets in the manual-fit list, and do not order a soldered ESP32 module for U1. The socket pair is assigned in the schematic; no PCB placement or routing was performed.

R5 and R7 are the existing remote 10 kOhm pull-ups at the sensors. Both remain electrically documented but are excluded from the PCB and BOM and have no footprint. U5/U6 sensors and U2 display are likewise external. The display still requires a separately defined carrier connector.

R1/R2/R3/R6/R8 use 0603 SMD resistor footprints. R4 uses 1206 with a minimum 0.25 W selection requirement. C1/C2/C3 use 0603 capacitor footprints. Verified JLCPCB Basic sourcing fields are present for R2/R3 (C25804) and C1/C2/C3 (C14663). R1/R6/R8 candidate IDs are deliberately stored in candidate fields until JLCPCB availability/classification is verified.

The PC817 devices retain their existing DIP footprints. SMD optocoupler selection, added input protection, remaining component sourcing, physical connectors and PCB layout are still pending. This is not a manufacturing release or a complete JLCPCB assembly BOM.

Checks: KiCad schematic ERC reported zero violations; all 20 net endpoint sets matched the previous intended circuit; the socket footprint loaded and exported through KiCad and its 38 pad coordinates and signal order were checked. R5/R7 exclusions were checked in the native schematic. No physical hardware testing was performed.
