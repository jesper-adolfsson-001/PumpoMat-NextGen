# PumpoMat cable entry · Revision E

![Revision E assembly and print orientation](Assembly-E.png)

## Print both halves box face down

Use the meshes as exported. The label side faces up and the silicone groove faces the bed. The open mounting corners now build directly from the tabs. Each dovetail grows gradually from a sloping start over 3.9 mm of build height. Each spring has a ramp followed by a short 0.26 mm locking shoulder. The main outside corners have a 1.1 mm radius, the front edges a 0.65 mm radius and the exposed mounting tab edges a 0.45 mm chamfer.

1. Print UpperTest-E and LowerTest-E first, one each. The pair reproduces one spring, one rail, one cable channel and two mounting seats. Start with PETG, a 0.4 mm nozzle, 0.45 mm lines, four walls, 0.20 mm first layer and 0.15 mm subsequent layers. Disable supports. Check first-layer adhesion on both sides of the groove and preview the short bridge across its 2 mm width. Keep brim material out of the groove and holes.
2. Inspect the small locking ledge and clear strings. Slide the test pair together without a cable. Check that the latch rises, holds against a light pull and releases when pressed just flush. Repeat several times and inspect the spring root for whitening or layer separation. The spring length runs across layers in this orientation, so layer bonding matters. If the tab cracks, [Revision D](../Revision-D/README.md) provides a supported orientation with the springs along the layers.
3. Test the actual bonded cable for grip and jacket marks. Print Upper-E and Lower-E when satisfied. The trial slices used generic CuraEngine settings, 93 layers and no generated supports. A physical print is still needed to confirm the bridge, latch life and cable fit.

## Installation

Use the [original drilling template](../Mounting.svg) and M3 socket heads. The four flat tabs are 4 mm thick, with Ø3.4 mm holes on 42 × 15 mm centres. Wall, nut and thread engagement determine the additional screw length. The CAD check uses Ø5.5 × 3 mm heads.

Place the four pairs flat in order from left to right facing the labels. Start the upper half 14 mm toward you and slide it toward the wall until both teeth rise and the rear faces align. Check retention. Seal the spare entry, cable webs, split, rear groove and screw holes as required. Keep sealant off the sliding and spring surfaces. Mount with four screws. No ingress rating has been verified.

To release, unmount the assembly, free the seal, then press both teeth just flush while pulling the labelled half forward.

## Files

CablePassthrough-E.FCStd contains the assembled solids. Run the adjacent FreeCAD macro with the document closed to regenerate this revision and all four meshes. The macro checks head access, seats, cable paths, sampled travel with the teeth retracted, reverse interference at both catches, rail stops and solid validity.
