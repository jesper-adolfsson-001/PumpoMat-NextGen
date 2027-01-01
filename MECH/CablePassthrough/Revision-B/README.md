# PumpoMat cable entry · Revision B

![Rails, closed assembly and latch](Assembly-B.png)

Two tapered dovetails hold the halves together. The rail ends stop at the back of the lower block. The right-hand spring catches the upper block at the front, preventing it from sliding back out. The four M3 screws only mount the assembly to the box. The original [mounting template](../Mounting.svg) still applies.

## Print a test pair first

Print one each of UpperTest-B.stl and LowerTest-B.stl. These are 18 mm wide slices of the actual parts with one cable channel, one rail and the working latch. Test without cable first, then with the actual bonded pair. The full assembly also needs both rails to align.

- Use PETG, a 0.4 mm nozzle, 0.15 mm layers and four perimeters as a starting point. Keep the supplied orientations so the spring runs along the layers. The upper prints upside down with the dovetails pointing up.
- On the lower part, paint removable support under the spring in the 1.7 mm horizontal slot, accessible from the right. Allow support to start on the model. Clear the slot and the narrow side gap completely before pressing the tab. Keep support out of the rails. Inspect the bridges over the M3 holes.
- Slide the parts together gently. Verify the tab springs back and resists a light reverse pull. Press down to release, then repeat with cable. Check for sliding, scuffing or excessive pressure. Stop if the tab whitens or sticks.
- If tight, check for rough edges and excess extrusion first. The macro parameter **fit** sets horizontal clearance per flank (0.09 mm fully home, about 0.51 mm on entry). Increase in 0.03 mm steps if needed. Greater clearance also increases vertical play. The 1.80 mm closed slot allows for up to about 0.16 mm rail lift. Reduce **squeeze** if the insulation binds. Test before printing the full pair.

## Assemble

1. Print one Upper-B and one Lower-B. Route the four pairs through the deburred box slot, leaving enough slack to assemble away from the wall. Lay the pairs flat in the lower channels, left to right for valve, high float, low float and spare 5 V.
2. With labels facing you, start the upper half about 14 mm toward you from its final position. Align both rails and slide it toward the wall. The rear edge depresses the ramp. Press the tab gently if needed. Stop when both front faces align and the tooth rises into the window. Check retention before mounting.
3. Seal the unused channel and the cable webs as needed. Apply compatible silicone around the continuous rear groove and across the rear split. Keep silicone out of the moving latch and rails. Seal the four mounting holes separately. Mount with four M3 screws on 42 × 15 mm centres. No ingress or strain relief rating has been established.
4. To open, remove the mounting screws and free the seal. Press the raised tooth down just flush with the split using a small flat screwdriver from the right. Pull the labelled half toward you until the rails clear.

## Modify

Open CablePassthrough-B.FCStd for the assembled solids. Edit CablePassthrough-B.FCMacro for dimensions and run in FreeCAD with the document closed. It regenerates the B model and four B meshes in this folder. The checks cover solid validity, sampled slide positions with the tooth retracted, stop contact and reverse interference with the tooth raised. They do not simulate bending or material fatigue.
