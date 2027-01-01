# PumpoMat cable entry · Revision D

![Assembly and print orientations](Assembly-D.png)

The front 10 mm of each mounting corner is open to both outside edges. A 3.1 mm inside radius joins the straight walls. The four flat rear tabs stay 4 mm thick, with Ø3.4 mm holes at 42 × 15 mm centres. Use the existing [drilling template](../Mounting.svg). Screw length is unchanged from C. Allow 4 mm plus box wall and fastening length. The model was checked for a Ø5.5 × 3 mm M3 socket head.

## Print as exported

Print one UpperTest-D and one LowerTest-D first. Each test part is a full-height 18 mm slice with the actual corner geometry. Check screw seating, support removal, slide, spring release and cable grip before printing Upper-D and Lower-D.

- Place the lower part on its bottom and the upper part on its top. Both cable grooves face up. The labels on the upper part appear upside down. Keeping the springs parallel to the bed avoids stacking layers across their length.
- Start with PETG, a 0.4 mm nozzle, 0.15 mm layers and four perimeters.
- Support the two overhanging ledges per full half from the bed, in the open space in front of each mounting tab. The orange marks in the front views indicate these areas in projection. Leave the screw holes clear.
- On the lower half, also allow support to start on the model in the 1.7 mm slots underneath the two spring arms. Remove supports from the sides and check that both arms move freely. Keep supports out of the dovetails and cable channels.

## Assembly

Route the paired wires through the deburred wall opening. Lay them flat in the lower half, from left to right for valve, high float, low float and spare 5 V. Start the labelled half 14 mm toward you and slide it toward the wall. Check both teeth rise and resist reverse travel. Check the insulation for marks and confirm grip.

Seal the spare opening, cable webs, split, rear silicone groove and screw penetrations as needed. Keep sealant away from moving parts. Fasten evenly with four M3 screws. To release, remove the screws and free the seal. Press both teeth down through the side openings just until flush with the split, then slide the labelled half forward.

The FreeCAD document contains two solids. Run the adjacent macro with the document closed to regenerate the D model and four STL files. CAD checks cover clearances, seat geometry, sampled travel and latch interference. Spring performance, print tolerances and sealing require physical testing.
