# PumpoMat cable entry · Revision F

![Six channels and rear-down print orientation](Assembly-F.png)

Six bonded pairs fit on 7 mm centres. From the outside, left to right, VLV is the valve, HI and LO are the floats, IN and OUT are the flow meters and 5V is the spare. The centre positions are −17.5, −10.5, −3.5, 3.5, 10.5 and 17.5 mm. The labels describe cable routes. See [J9](../../../HW/README.md#connector-map) for the shared supply, ground and two meter signals.

## Box layout

Use [the F template](Mounting-F.svg) and check the 40 mm scale line after printing at actual size. Earlier templates have a narrower opening and hole pattern. Allow 64 × 24 mm of flat box surface and 14 mm of projection. Centre a 42 × 5 mm slot with R2.5 ends between four Ø3.4 mm holes on a 56 × 15 mm rectangle. Deburr the edges. Use M3 socket heads and allow 4 mm of tab thickness plus wall and fastening length.

## Printing

1. Print one UpperTest-F and one LowerTest-F first. They cover one cable, one rail and one spring. Use the exported poses with the rear face on the bed and the lettering up. Start with PETG, a 0.4 mm nozzle, 0.45 mm lines, four walls, a 0.20 mm first layer and 0.15 mm subsequent layers. Turn supports off. Check the 2 mm bridge over the rear seal groove.
2. Check spring return, release, cable grip and jacket marks. The arms flex across layers. Inspect their roots for cracks or whitening. The four generic CuraEngine trial slices completed without supports. Physical fit and fatigue remain untested.
3. Print Upper-F and Lower-F. Check that the faces close across all six channels and both springs engage. Test grip at the middle channels as well as at the ends.

## Assembly

Route the pairs through the slot. Lay them flat in the lower grooves. Start the upper piece 14 mm toward you and slide it toward the box until both teeth rise and the rear faces align. Check retention. Seal the unused entry, cable webs, split, screw penetrations and rear silicone groove as needed. Keep sealant off the mechanisms. Tighten all four screws evenly. No ingress rating has been established.

To open, unmount and free the seal. Hold both teeth flush while sliding the labelled piece forward. CablePassthrough-F.FCStd contains the two assembled solids. Run the adjacent macro with the document closed to regenerate the F model and meshes.
