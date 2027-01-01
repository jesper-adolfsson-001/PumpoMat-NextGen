# PumpoMat split cable entry

**[Revision G](Revision-G/README.md)** is the current six-pair design. Print the [lower test piece](Revision-G/LowerTest-G.stl) first to check cable retention. Use the [six-pair template](Revision-F/Mounting-F.svg) for F and G.

![Six cable seats and the figure-eight section of Revision G](Revision-G/Assembly-G.png)

| Design | Pairs | Main change |
| --- | --- | --- |
| [G](Revision-G/README.md) | 6 | Deeper figure-eight seats hold each pair during assembly |
| [F](Revision-F/README.md) | 6 | Wider body adds two flow meter channels |
| [E](Revision-E/README.md) | 4 | Rear face on the print bed, rounded edges and ramped rails |
| [D](Revision-D/README.md) | 4 | Open mounting tabs |
| [C](Revision-C/README.md) | 4 | Two catches and recessed screw heads |
| [B](Revision-B/README.md) | 4 | Tapered dovetails and a single catch |
| [Original](#original-screw-clamped-design) | 4 | Two vertical clamping screws and captive nuts |

## Original screw-clamped design

The following instructions and [four-pair template](Mounting.svg) apply to the original clamp.

![Exploded, front and rear views](Assembly.png)

The 50 × 24 × 14 mm clamp holds four bonded pairs. From the labelled side, left to right, the channels are valve, high float, low float and spare 5 V. The 7 mm pitch leaves room for each pair to sit flat.

## Print and check

1. Print **two copies of FitTest.stl** in PETG, using the same settings as the final part. Try 0.16–0.20 mm layers and four perimeters. All meshes have their front face on the bed. Use elephant-foot compensation if needed. The side holes have short bridges.
2. Press the two samples together with the grooves facing each other around a cable. Each slot measures 3.90 × 1.90 mm with rounded ends and a flat span over the bonded web. The nominal squeeze on Ø2 mm insulation is 0.10 mm. Check for grip, full closure and insulation marks. The sample checks fit only.
3. Print one Upper.stl and one Lower.stl. Keep supports out of the grooves. Clear any burrs, especially at the cable entries and around the nut pockets.

## Fit to the box

- Check available space for the body, clamp screws and tools. Print [the template](Mounting.svg) at actual size and verify its 40 mm line. The four Ø3.4 mm clearance holes form a 42 × 15 mm rectangle centred on a 28 × 5 mm opening with R2.5 ends. Deburr the opening.
- Route the cables through the wall. Seat two standard M3 hex nuts in the lower pockets. Lay each pair flat and tighten two M3 × 20 socket head cap screws evenly from above. Check that the faces meet without cutting the jackets. Assemble before mounting.
- For sealing, fit a solid dummy in the unused 5 V channel or fill it with removable silicone. Seal the split and the gaps around the cable webs. Apply a continuous bead of compatible neutral-cure silicone in the rear groove (2 mm wide × 0.8 mm deep), crossing both joints. Seal the mounting penetrations separately, as they lie outside the groove. Follow the sealant cure instructions. No ingress rating has been tested.
- Mount with four M3 screws. Choose length for 14 mm of plastic plus the wall and fastening hardware. For a through-bolted installation allow room for washers and nuts inside.

## FreeCAD

[CablePassthrough.FCStd](CablePassthrough.FCStd) contains two assembled solids. The parameters are at the top of [the FreeCAD macro](CablePassthrough.FCMacro), not in a document spreadsheet. Close the model and run the macro from this directory to regenerate the model and all three meshes. It replaces those files. Reduce squeeze if the test fit is too tight. Recheck the wall template if you change the layout.
