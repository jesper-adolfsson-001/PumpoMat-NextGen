# Revision H · 50 L/min CFD baseline

[Compare 14–18 mm meter passages](Diameters/Diameters.html) · [Diameter study notes](Diameters/README.md)

[Compare 28 inlet flow and resistance cases](Sweep/Flow-study.html) · [Study notes](Sweep/README.md)

[Velocity section in FreeCAD](Velocity-H.FCStd) · [Water solid](Water-H.FCStd) · [Generate the OpenFOAM case](run.ps1)

To explore either interactive study from GitHub, download its HTML file and open it locally. Both viewers include their own data and velocity maps.

![Speed on the centre plane](Velocity-H.png)

At iteration 600, the open meter leg took **12.55 L/min (25.1%)** and the bypass took **37.45 L/min (74.9%)**. Static pressure fell by approximately **1.95 kPa (0.020 bar)** between the reference planes. The three meter cuts agreed within 0.001 L/min. The outlet flow was 50.00023 L/min.

Meter flow changed from 12.575 to 12.554 L/min between iterations 550 and 600. Pressure and velocity initial residuals at the last iteration were about 0.072 and 0.004–0.020 respectively. Good flow balance alone does not establish convergence. Do not use this open-bore split as a calibration factor for the installed sensor.

## What the simulation represents

Water at 20 °C enters from the left. The inlet imposes 50 L/min. The outlet is at zero gauge pressure. The flow split is a result of the calculation. The pump and sprinklers are outside this model, so this run cannot establish their operating point.

Water.FCMacro uses the H generator's two lofts, 3 mm splitter blend and tapered adapters. It joins them to ideal flush PEM joints, a 20.4 mm bypass and 14 mm meter legs. The 25 mm bore through the meter is open. The rotor, supports, printed roughness, small assembly gaps and any upstream elbows are omitted. The inlet and outlet planes are at x = −45 and 345 mm, including both reference stubs. The pressure difference includes those stubs.

## Numerical checks

Steady simpleFoam, incompressible RANS, k–ω SST, smooth no-slip walls, wall functions, nominal 5% inlet turbulence and kinematic viscosity 1.004 × 10⁻⁶ m²/s. The mesh uses cfMesh cartesianMesh with two requested boundary layers. Both meshes passed checkMesh. The solid volume is 186.91 mL. Mesh volumes are 186.15 and 186.40 mL.

At iteration 350 the 104,902-cell mesh gave 12.17 L/min through the meter and the 225,846-cell mesh gave 13.04 L/min. The finer case continued to iteration 600 with pressure relative tolerance reduced from 0.05 to 0.002. The two grids and late iterations provide a sensitivity check only. Residuals still fluctuate. Treat this as a preliminary estimate until the rotor loss and actual system flow have been measured.

[Flow checks](balance.txt) list net flux in L/min and static pressure difference in Pa. The script integrates signed phi on cell cuts at x = 90, 150 and 210 mm. Pressure uses the inlet flux-weighted static pressure relative to the zero outlet, with 998.2 kg/m³ density. The section plot shows speed magnitude, including any reversed flow. It cannot show flow direction on its own.

## Repeat the case

FreeCAD 26.3 has CfdOF installed under the v26-3 user Mod folder. Docker Desktop must be running in Linux container mode. The workbench uses the mmcker/cfdof-openfoam image with OpenFOAM v2512. The default CfdOF output location is MECH/tmp/CFD-H. The supplied case is scripted directly for OpenFOAM. The FreeCAD files contain the water solid and a static result section.

1. Run Water.FCMacro to rebuild the water solid and SI surface after geometry changes. The surface is for meshing only.
2. Run `./MECH/Bypass/CFD-H/run.ps1` from PowerShell 7 with Python, NumPy and Pillow. Use `-Coarse` for the short run. Each new run uses a separate directory under MECH/tmp/CFD-H.
3. Inspect the generated velocity.png, check.log, solve.log and flux table. H.foam opens in ParaView if installed. To rebuild the FreeCAD section from a new case, point View.FCMacro at the new case directory before running it.

The original H assembly, FEM files and print exports are unchanged.
