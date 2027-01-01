# PumpoMat mechanical designs

[Project overview](../README.md) · [Component drawings and manuals](Component-Datasheet/) · [Hardware connector map](../HW/README.md#connector-map)

| Assembly | Current design | Files |
| --- | --- | --- |
| [Cable passthrough](#cable-passthrough) | G · six twin cables | [FreeCAD](CablePassthrough/Revision-G/CablePassthrough-G.FCStd) · [Print guide](CablePassthrough/Revision-G/README.md) · [Drilling template](CablePassthrough/Revision-F/Mounting-F.svg) |
| [Controller faceplate](#controller-faceplate) | Screen offset · 80 mm square | [FreeCAD](Controller%20Holder/Controller%20Holder%20-%20screen%20offset.FCStd) · [STL](Controller%20Holder/Controller%20Holder%20-%20screen%20offset.stl) · [Fit guide](Controller%20Holder/README.md) |
| [Flow meter bypass](#flow-meter-bypass) | H · 300 mm dry-fit prototype | [FreeCAD](Bypass/Bypass-300-H.FCStd) · [Y body](Bypass/Y-300-H.stl) · [Adapter](Bypass/Adapter-300-G.stl) |

## Cable passthrough

![Revision G with six twin cable seats, rounded retaining lips and a cross-section of the closed clamp](CablePassthrough/Revision-G/Assembly-G.png)

Press the bonded pairs into the lower half, then slide the upper half along the tapered dovetails until both catches engage. The labels run from valve and high and low floats to inlet flow, outlet flow and spare 5 V.

**Check the fit before drilling.** Print the [lower test piece](CablePassthrough/Revision-G/LowerTest-G.stl) and [upper test piece](CablePassthrough/Revision-G/UpperTest-G.stl) with the box face down. Check that the cable stays in the lower seat and that the catches release without damaging the insulation.

The 64 × 24 × 14 mm body uses four M3 screws on 56 × 15 mm centres around a 42 × 5 mm slot. F and G share a template. Check the 40 mm scale line on the printed sheet.

[Upper STL](CablePassthrough/Revision-G/Upper-G.stl) · [Lower STL](CablePassthrough/Revision-G/Lower-G.stl) · [FreeCAD macro](CablePassthrough/Revision-G/CablePassthrough-G.FCMacro) · [Revision history](CablePassthrough/README.md)

## Controller faceplate

![Faceplate dimensions and positions of the lid opening, display, LED and three keys](../docs/figures/panel-fit.svg)

Six clips hold the faceplate in the 72 × 72 mm lid opening. Four split pins locate the display PCB. The viewing window sits 2.5 mm to the right of centre to align with the screen.

[Faceplate dimensions and seals](Controller%20Holder/README.md) · [FreeCAD macro](Controller%20Holder/Make%20Screwless%20Holder.FCMacro)

## Flow meter bypass

**Revision H keeps the 14 mm meter passages and the unrestricted 20.4 mm bypass.** The bypass carries most of the pump discharge. The YF-B10 samples the rest. We use the unrestricted **inlet meter** to calibrate the outlet pulse count against the total volume delivered to the sprinklers.

![OpenFOAM centre-plane speed at 50 L/min with medium rotor resistance. Flow moves left to right with 41.3 L/min through the upper bypass and 8.7 L/min through the lower meter branch.](Bypass/CFD-H/flow-H.gif)

*The white marks follow the simulated water velocity in the centre plane, slowed for viewing. Colour shows speed. The branch totals come from flow through the full cross-sections.*

### Why keep the 14 mm passages?

The [Biltema BP 1301](Component-Datasheet/Water_Pump_17679_Manual.pdf) can deliver up to 83 L/min at zero head. The [YF-B10 measuring range](Component-Datasheet/YF-B10-Specs.png) is 2–50 L/min. The actual sprinkler demand is still unknown. We tested seven total flows from 20 to 80 L/min in OpenFOAM, each with four assumptions about rotor resistance.

- **Meter range.** The 28 cases put 2.46–19.04 L/min through the meter. The lowest case leaves little margin above 2 L/min, so check the smallest sprinkler configuration first.
- **Pressure at the sprinklers.** At 50 L/min the modelled pressure drop across the assembly and pipe stubs was 0.020–0.024 bar. Keeping the bypass open avoids adding a restriction solely to drive more water through the meter.
- **Measurement resolution.** In a separate diameter comparison at 50 L/min with medium rotor resistance, widening the passages from 14 to 18 mm raised meter flow from 8.62 to 10.27 L/min. That gives about 82 versus 98 pulses per litre delivered. The 14 mm design already resolves about 12 mL per pulse. The sensor specification gives no evidence that operating at 70% of full scale improves accuracy.

### How much does the split change?

![Four simulated resistance levels produce different meter shares but relatively flat curves. After calibration at 50 L/min the largest underdelivery occurs at 20 L/min with high resistance.](Bypass/CFD-H/split-and-dose.png)

**Rotor resistance changes the calibration factor more than flow rate does.** At 50 L/min the simulated meter share ranged from 11.5% to 24.1%. Each curve uses its own calibration at 50 L/min. The shaded band covers the 40, 50 and 60 L/min test points.

| Tested total discharge | Modelled dose error from the changing split |
| --- | ---: |
| 40, 50 and 60 L/min | −0.81% to +0.77% |
| 30 to 70 L/min in 10 L/min steps | −2.17% to +1.80% |
| 20 to 80 L/min in 10 L/min steps | −6.36% to +2.40% |

Negative errors mean less water delivered than requested. The worst case would deliver about 94 L for a 100 L target. **These figures cover only the changing flow split.** The rotor loss coefficients (K) are hypothetical because we lack a measured pressure-drop curve. The steady simulations still show some numerical variation. The estimates exclude inlet reference error, sensor nonlinearity and pump start/stop effects.

[Explore all 28 flow cases](Bypass/CFD-H/Sweep/Flow-study.html) · [Compare 14–18 mm passages](Bypass/CFD-H/Diameters/Diameters.html) · [Flow data](Bypass/CFD-H/Sweep/results.csv) · [Diameter data](Bypass/CFD-H/Diameters/results.csv) · [Mesh and solver checks](Bypass/CFD-H/README.md)

### Calibrate the outlet against the unrestricted inlet

1. Verify the inlet meter's pulses per litre against a known volume. Enable both meters, use the normal sprinkler setup and exclude rain, leaks and other water draws.
2. Run **Setup → Tank & flow meters → Calib. FlowMet./Timing**. The controller establishes the low level, then measures the refill to the high float with the unrestricted inlet meter. This gives the reference volume for that cycle.
3. With the inlet closed, pump back to the same low level. Divide the YF-B10 pulses from this drain by the measured refill litres. Save the result as **outlet pulses per litre of total discharge**. The initial positioning drain is excluded.
4. Verify a separate measured dose. Repeat with the two small sprinklers, the two large ones and all four together. Compare the measured factors before relying on one setting across configurations.

For example, 158,400 inlet pulses at 660 pulses/L measure 240 L. If the outlet records 21,600 pulses during the matching drain, its factor is **90 pulses/L**. This example illustrates the [firmware calibration procedure](../SW/PHASE-B.md#bypassed-yf-b10-and-timing-procedure). The measured factor already accounts for the bypass, so applying a second CFD correction would count it twice.

### Prototype and print files

![Revision H upright Y body for the YF-B10 bypass](Bypass/Upright-300-H.png)

The 300 mm assembly uses two Y bodies and two Revision G threaded adapters around the YF-B10. Use the model for dry fitting. The pressure analysis identifies stress concentrations but does not establish a pressure rating for printed PETG.

[Assembly macro](Bypass/MakeBypass300H.FCMacro) · [Pressure analysis](Bypass/FEM-H/README.md) · [All bypass prototypes](Bypass/)
