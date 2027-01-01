# Revision H · Meter resistance study

[Interactive results](Flow-study.html) · [Flow matrix and diagnostics](results.csv) · [Original open-bore study](../README.md)

Open the HTML file locally. It contains the data and 28 velocity sections. Select a resistance and reference flow to estimate dosing error. The velocity controls are independent of the calibration controls. Compare resistance at fixed inlet flow to hold the colour scale constant.

## Results

At 50 L/min total the open, low, medium and high cases passed 12.05, 10.95, 8.71 and 5.76 L/min respectively through the meter branch. At the 40, 50 and 60 L/min points the predicted dose error stayed within 0.82% when calibrated separately for each scenario at 50 L/min. Across all points the range was −6.36% to +2.40%. The smallest meter flow was 2.46 L/min at 20 L/min total with high resistance.

The largest inlet/outlet imbalance was 0.00038 L/min or less. The three meter cuts agreed within 0.0016 L/min. Over the final 50 iterations meter share changed by at most 0.105 percentage points. These are numerical checks, not guarantees of dosing accuracy.

## Model

The inlet flows are imposed test points. They do not predict which operating point the four sprinklers and the pump will reach. The same 104,902-cell mesh and OpenFOAM v2512 steady k–ω SST setup were used for every comparison. The outlet is at zero gauge pressure. The inlet turbulence scales with speed to maintain the same intensity and length scale. The solver uses the original H water geometry with ideal joints and smooth walls.

A 30 mm region centred in the 25 mm bore (7,700 cells) applies a quadratic momentum sink with no linear term. The Darcy–Forchheimer coefficient in each direction is K / 0.030 m. This represents distributed drag. The real rotor, supports, spin-up, flow straightening and pulse response are unresolved.

| Scenario | K | Nominal added loss in uniform flow at 10 L/min through the sensor |
|---|---:|---:|
| Open | 0 | 0 kPa |
| Low | 5 | 0.29 kPa |
| Medium | 20 | 1.15 kPa |
| High | 80 | 4.60 kPa |

These are hypothetical sensitivity cases. No measured pressure curve was available and the actual sensor can fall outside this range. Nominal loss uses ½ρK(Q/A)² with 998.2 kg/m³ density. The solver uses local velocity, which is uneven. The CSV pressure drop is for the entire model including both reference stubs.

## Numerical interpretation

Each resistance starts from the original coarse solution at iteration 350. A further 200 iterations at 50 L/min establish a starting field. Each of the seven rates, including 50 L/min, then gets a separate 200-iteration run with velocity and flux scaled by flow and pressure and turbulent kinetic energy scaled by flow squared. Pressure relative tolerance is 0.005. Runs use the same numerical settings and mesh to isolate trends.

Net flux is summed across cell cuts at x = 90, 150 and 210 mm. The reported split uses the centre cut. The CSV includes all three meter flows, the centre flow at iterations 100 and 150, the final 50-iteration change in percentage points, inlet and outlet balance, and the final initial residuals for pressure and the largest velocity component. Residuals fluctuate. Small differences should not be interpreted as measured accuracy. The fine-mesh open baseline at 50 L/min gave 25.1% versus 24.1% here. That one-point difference includes mesh and iteration effects. Only the open bore has a fine-mesh comparison.

## Calibration

Let f be the meter fraction at the new flow and f₀ the fraction at calibration. A controller counting a fixed number of pulses reports a volume error of 100(f/f₀ − 1)% for a measured discharge. When dispensing to a pulse target, the actual dose error is 100(f₀/f − 1)%. The CSV uses 50 L/min as reference separately for each K. The viewer can change this. The effective pulse column assumes 476 pulses per litre through the meter. No firmware settings have changed.

For physical verification, measure the tank drawdown with refill off and record pulse counts and elapsed time for each sprinkler configuration. Divide pulses by actual litres delivered. Repeat and compare factors before deciding whether one factor suffices. The 2 L/min lower meter limit concerns flow through the sensor alone.

## Reproduction

Run run.ps1 in PowerShell 7 with Docker Desktop, Python 3, NumPy and Pillow. It expects the original coarse case in MECH/tmp/CFD-H/base. Raw fields and logs are in MECH/tmp/CFD-H/sweep. Completed cases are reused. Choose a fresh output directory for a changed study. The pressure and velocity fields stay local. The CSV, plots and HTML contain the portable results.
