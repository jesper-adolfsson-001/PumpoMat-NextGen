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

![Revision H upright Y body for the YF-B10 bypass](Bypass/Upright-300-H.png)

The 300 mm assembly uses two Y bodies and two threaded adapters around the YF-B10 meter. Revision H reuses the G adapter. Use the model for dry fitting. The pressure analysis identifies stress concentrations but does not establish a pressure rating for printed PETG.

[Assembly macro](Bypass/MakeBypass300H.FCMacro) · [Pressure analysis](Bypass/FEM-H/README.md) · [All bypass prototypes](Bypass/)
