# Revision H · Meter branch diameter study

[Interactive diameter comparison](Diameters.html) · [Results and diagnostics](results.csv) · [Previous flow sweep](../Sweep/Flow-study.html)

## Results at 50 L/min

| Branch diameter | Meter flow, medium resistance | Full scale used | Pulses per litre delivered |
|---|---:|---:|---:|
| 14 mm | 8.62 L/min | 17.2% | 82 |
| 15 mm | 9.45 L/min | 18.9% | 90 |
| 16 mm | 9.55 L/min | 19.1% | 91 |
| 17 mm | 9.95 L/min | 19.9% | 95 |
| 18 mm | 10.27 L/min | 20.5% | 98 |

At 18 mm, the open, low and high resistance checks gave 18.56, 14.49 and 6.29 L/min. The assumed drag matters more than the change in diameter. Widening alone did not reach 35 L/min in any case.

All eight meshes passed checkMesh. The largest inlet/outlet discrepancy was below 0.001 L/min. The three cuts agreed within 0.004 L/min. The largest change over the last 50 iterations was 0.057 L/min, while the largest over 100 was 0.325 L/min. Pressure residuals remained as high as 0.0775. Treat the results as estimates, especially the small difference between 15 and 16 mm.

## What changes

The inlet is fixed at 50 L/min with water at 20 °C, the same representative condition as the H baseline. The 14, 15, 16, 17 and 18 mm values refer to the internal diameter of the narrower passages on both sides of the meter. The gasket openings and adapter transitions match the new passages. The bypass stays at 20.4 mm and the internal meter bore at 25 mm. All surfaces are idealised as smooth and flush. These are water volumes for CFD only. The mechanical parts have not been redesigned or checked for clearance and strength at the larger sizes.

The diameter comparison holds the nominal loss coefficient K at 20. The 18 mm passage also runs with K = 0, 5 and 80. As in the previous sweep, the moving rotor is replaced by a 30 mm region of quadratic drag. These values represent hypothetical additional losses of 0, 0.29, 1.15 and 4.60 kPa at 10 L/min in uniform flow for K = 0, 5, 20 and 80 respectively. The medium case has no special claim to represent the actual meter.

## How to read the table

The meter fraction is the branch flow divided by total flow. The fraction of the measurement range used is the branch flow divided by the 50 L/min maximum. Those numbers coincide at this inlet flow. The 35 L/min target means 70% of full scale. At a hypothetical 80 L/min system peak, reaching the same 35 L/min through the meter would require 43.75% of total flow. A fixed 70% split at that peak would send 56 L/min through the meter.

Pulse estimates assume the local [YF-B10 specification](../../../Component-Datasheet/YF-B10-Specs.png) of 476 pulses per metered litre. One pulse corresponds to 1000 divided by the effective pulses per total litre, in mL. More counts reduce the size of one counting increment. The specified 5% accuracy has no accompanying accuracy-versus-flow curve. Check actual error against measured discharges with the real sprinklers.

## Method and reproduction

FreeCAD generates each solid from the Revision H water passage generator. The 14 mm surface was checked against the original STL. Each case uses a fresh cfMesh grid with the H coarse settings, steady simpleFoam in OpenFOAM v2512 and k–ω SST. All eight use a common initial field and 400 iterations. The earlier flow sweep used a warm start. Small differences from those results can reflect iteration and mesh effects. This screening study does not demonstrate grid independence.

The centre result uses signed face fluxes at x = 150 mm. Two independent cuts at x = 90 and 210 mm provide a check. The pressure difference is the flux-weighted inlet static pressure relative to the zero gauge outlet across both Y bodies and stubs. The CSV includes final initial residuals for pressure and the largest velocity component. Inspect the last three flux readings for drift. Good continuity alone does not establish convergence.

Use run.ps1 with the existing coarse base case, PowerShell 7, FreeCAD 26.3, Docker Desktop, NumPy and Pillow. Local case data and water solids are under MECH/tmp/CFD-H/diameters. The script reuses completed results. Use a new case directory when changing the study parameters.
