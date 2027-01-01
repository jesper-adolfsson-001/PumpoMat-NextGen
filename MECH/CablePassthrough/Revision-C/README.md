# PumpoMat cable entry · Revision C

![Twin snap tabs and mounting screw section](Assembly-C.png)

The upper half slides toward the box along two tapered dovetails. Both lower spring teeth snap into the front windows. Four M3 screws fasten the assembled clamp to the wall. The 50 × 24 × 14 mm body, 42 × 15 mm screw pattern, rear silicone groove and [drilling template](../Mounting.svg) are unchanged.

## Screws

Use M3 cylindrical socket heads. The CAD check uses a Ø5.5 × 3 mm head and a Ø3 mm shank. Each Ø6.2 mm flat-bottom recess is 10 mm deep, leaving 4 mm between the head and box. The through holes are Ø3.4 mm. Allow 4 mm plus the wall thickness and required fastening length when choosing screws. With identical wall and hardware, use screws 10 mm shorter than for revision B. Check driver reach and avoid wide heads or washers inside the recess. Tighten evenly by hand.

## Print and fit

1. Print UpperTest-C.stl and LowerTest-C.stl first. This full-height slice includes one spring, one rail, a cable pair and two screw seats. Check that your actual screw seats flat, the driver reaches it and the tooth releases. Try the slide dry and then with cable.
2. Print one Upper-C.stl and one Lower-C.stl as oriented. Start with PETG, 0.15 mm layers, a 0.4 mm nozzle and four perimeters. Paint removable support under both springs in the 1.7 mm horizontal slots, allowing support on the model. Clear both slots and side gaps. Keep supports out of the rails and check the roofs of the horizontal screw recesses for sag.
3. Route cables through the deburred opening and lay them flat in order from left to right when facing the labels. Use valve, high float, low float and spare 5 V. Start the upper half 14 mm forward and slide it toward the box. Check both teeth rise and the faces align. Inspect for insulation marks and check cable grip.
4. Seal the spare opening, cable webs, split, rear groove and screw penetrations as needed. Keep silicone clear of both latches and rails. Mount with four screws. No ingress or strain relief rating has been established.
5. To release, unmount and free the seal. Hold both teeth down flush with the split using two small flat tools through the side windows. Pull the labelled half forward until the shoulders pass the teeth, then slide it off.

## Adjustments

The FreeCAD document contains two solids. Edit the macro and run with the document closed to replace the C model and four meshes. The seat parameter controls remaining plastic, pocket controls recess diameter and fit controls final horizontal clearance per rail flank (0.09 mm). The nominal closed slot height is 1.8 mm before rail play. Reduce squeeze if cable grip is too tight. Validate changes with a fresh test pair. CAD checks cover sampled travel with both teeth retracted, reverse interference at each raised tooth, stops, seating and solid validity. Spring life and print tolerances require physical testing.
