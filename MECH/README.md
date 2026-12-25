# Mechanical design

Open [Controller Holder - screen offset.FCStd](Controller%20Holder%20-%20screen%20offset.FCStd) in FreeCAD to inspect the six-clip holder with the viewing window shifted 2.5 mm to the right. The model includes hidden references for the PCB, the 2.5 mm lid and its 72 × 72 mm cutout with 4 mm corner radii. Check display alignment and clip fit on the physical assembly before production.

The other models preserve earlier revisions. Matching PNG files show previews. The STL files contain the faceplate in print orientation. Local work under `tmp/` and `output/` stays outside Git.

## Regenerate the holder

Copy both macros into an empty working folder and run them in the FreeCAD GUI. Each macro skips saving the model, preview and print mesh if its target FCStd already exists.

1. Run `Make Controller Holder.FCMacro` to create the PETG snap fit model. Close the saved document.
2. Run `Make Screwless Holder.FCMacro` to open that model, add the lid clips and shift the window and seal. It saves the screen offset revision alongside the original.
