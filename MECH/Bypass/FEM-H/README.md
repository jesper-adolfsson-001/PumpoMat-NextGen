# Revision H Y body | pressure screening

The four meshes locate peak nodal von Mises stress at the R3 internal flow divider, near (50.8, −2.1, 0.3) mm in the left Y coordinate system. The larger bypass bend is the next region to inspect. The web carries relatively little load under pressure alone. These results cannot establish pressure capacity for printed PETG.

[Stress sections](Stress-4.7bar.png) · [Full table](cases.csv) · [3D fields](Revision-H.vtu) · [Source assembly](../Bypass-300-H.FCStd)

Open [the FreeCAD result](Stress-4.7bar.FCStd) and inspect Results or Pipeline_Results for the 4.7 bar case. This is an imported result with its mesh. The scripts generate the loads and solver input separately. To recreate the document in an empty output location after running the detail case, run freecad_result.py with FreeCAD's Python.

## Results

| Differential pressure (bar) | Peak von Mises (MPa) | Peak tensile principal (MPa) | Maximum displacement (mm) |
|---:|---:|---:|---:|
|2.5|1.175|1.057|0.0184|
|4.7|2.208|1.988|0.0346|
|7.5|3.524|3.172|0.0552|
|10|4.699|4.229|0.0737|

Each mesh was solved at 1 MPa (10 bar). Stress and displacement scale directly with differential pressure for the linear elastic load case. The last two cases are numerical scenarios only. The pump manual gives 48 m maximum head, approximately 4.7 bar differential. The actual line pressure depends on the installation.

| Mesh | Target sizes (mm) | C3D10 elements | Peak at 4.7 bar (MPa) |
|---|---|---:|---:|
|coarse|3.0|35,354|2.110|
|fine|2.1|96,821|2.198|
|local|2.8 with 0.95 in selected regions|51,697|2.197|
|detail|2.8 with 0.65 in selected regions|68,479|2.208|

The last two meshes refine the divider, two flange slot corners and a point at the bypass shoulder. The peak changed by 0.52% between them. This is a local sensitivity check, not a convergence bound for all features. Slot edge stresses are more sensitive to mesh and load distribution. The table above and 3D fields use the detail mesh. Values are CalculiX extrapolated and averaged nodal stresses. Locations in cases.csv are selected face groups, not maxima over the entire named component.

## Assumptions

- One isolated Y, with six ribs, central web, stepped holes and both sockets. Homogeneous, isotropic and linear elastic. Assumed E = 2000 MPa and Poisson ratio = 0.38. No material allowable assigned. X is the upright print direction.
- Uniform differential pressure on the entire inner surface including socket walls. This idealizes full radial pressure transfer from inserted pipes. End thrust uses projected socket and branch openings (25.4, 25.4 and 14 mm diameter), transferred to the two annular end faces and equally to six washer zones. No explicit pipe, adapter, gasket contact or bolt preload. The effective sealing diameters of the physical joints may differ.
- Integrated triangular pressure loads applied to midside nodes. Axial thrust correction below 0.4% in aggregate for mesh faceting. Net force and moment checked before solving. Three inlet points remove the six rigid motions. Displacement is relative to those datums.
- No mounting forces, torque, transients, flow calculation, creep, print voids, layer effects or failure prediction. A low pressure-only flange stress does not predict nut tightening loads. Do not use the results as a proof pressure or safety factor.

## Reproduce from this directory

Use the Python executable in FreeCAD 26.3/bin with Gmsh and CalculiX 2.23 installed alongside it. Run export.py against the original assembly. The face numbers in prepare.py are specific to this BREP and must be remapped if the geometry changes. Run mesh.py with the mesh name and global size, then prepare.py with the name, then ccx.exe -i followed by the name. Check each log for successful completion. Run report.py coarse fine local detail to regenerate cases.csv, the plot and the VTU. The VTU contains four von Mises and four displacement fields plus maximum principal and print-axis stresses at 4.7 bar. Open it in ParaView and select the pressure field of interest. Units are mm, N and MPa.
