# MECH · Controller faceplate

**Six clips hold the faceplate in the enclosure lid. Four split pins locate the display PCB.** The window sits 2.5 mm to the right of the board centre so the bezel can follow the visible screen without moving the mounting holes.

[PumpoMat](../../README.md) · [FreeCAD model](Controller%20Holder%20-%20screen%20offset.FCStd) · [Print mesh](Controller%20Holder%20-%20screen%20offset.stl) · [Panel electronics](../../HW/README.md#connector-map) · [Display software](../../SW/README.md)

![Front view of the 80 mm square faceplate with the lid opening, six clip locations, PCB reference and control holes.](../../docs/figures/panel-fit.svg)

## Fit and alignment

Use the **screen offset** revision for the current design. Dimensions below are nominal millimetres. Looking at the outside face, measure X rightwards and Y upwards from the lower-left corner of the plate outline. The diagram shows projected features and is unsuitable as a cutting template.

| Feature | Geometry | FreeCAD reference |
| --- | --- | --- |
| Faceplate | 80 × 80 × 4, R5 corners | `PlatePad` |
| Enclosure lid | 2.5 thick with a 72 × 72 opening, R4 corners, centred at (40, 40) | `ReferenceLid`, `LidCutout` |
| Display PCB | 58 × 34 × 1.6, centred at (36, 53). Four Ø3 holes on a 52 × 28.4 pattern | `ReferencePCB`, `PcbPattern` |
| Viewing window | 36.2 × 29.2, centred at (38.5, 53) | `ViewingOutline` |
| Status LED | Ø5.2 at (69, 61) | `LightOpening` |
| Three keys | Ø12.2 at X = 20, 40 and 60, all at Y = 19 | `ButtonPattern` |

The 4 mm nominal overlap on each side of the cutout leaves room for the rear edge seal. Two clips engage each horizontal edge and one engages each side. The retaining ledge sits 2.67 mm behind the seating face, giving 0.17 mm nominal clearance on the reference lid.

## Two seals, two interfaces

| Display glass | Enclosure lid |
| --- | --- |
| The PCB shoulders place the glass 0.3 mm behind the plate. A 0.5 mm recess creates a nominal 0.8 × 0.8 mm silicone channel at the window. | A separate 2 × 2 mm rebate follows the outside rear edge and opens at the visible seam. |
| `SealOutline` follows the X position of `ViewingOutline`. | `OutsideSeal` follows the plate perimeter. |

These dimensions describe the CAD model. Check the printed clip fit, the illuminated screen edges, key travel and seal continuity on the actual assembly. No ingress rating has been established for the modified lid.

## Regenerate in FreeCAD

Copy the two macros into an empty working folder. Run them in order in the FreeCAD GUI. Both check for an existing target FCStd file and skip writing the model, preview and STL when it exists.

1. Run [Make Controller Holder](Make%20Controller%20Holder.FCMacro) to build the PETG snap-fit model and display supports. Close the saved document.
2. Run [Make Screwless Holder](Make%20Screwless%20Holder.FCMacro). It opens the PETG model, suppresses the eight lid screw holes, adds the six clips and shifts the window and seal.
3. Show `ReferencePCB`, `ReferenceLid` and `LidCutout` in the model tree to inspect fit. The macro checks for overlap with the lid and PCB, then exports the faceplate rotated 180° about X and checks that the print mesh is closed.

## Revision guide

[PETG snap fit](Controller%20Holder%20-%20PETG%20snap%20fit.FCStd) is the macro input. [Six clips](Controller%20Holder%20-%20six%20clips.FCStd) and [reinforced clips](Controller%20Holder%20-%20reinforced%20clips.FCStd) preserve earlier latch designs. Compare the [current front view](Controller%20Holder%20-%20screen%20offset.png) with the [earlier rear view](Controller%20Holder%20-%20reinforced%20clips.png) to see how the clips and PCB supports share the available space.

Keep temporary work in `tmp/` and local exports in `output/`. Both directories are ignored by Git.
