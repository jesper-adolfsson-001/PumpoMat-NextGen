# Metered and timed manual watering

Use **Water** for a single supervised dose. **Dev.Mode** remains the separate hardware test. The controller uses tank water first and automatically opens the inlet valve if the low float interrupts the dose or the tank starts low. The dose ignores rain credit and makes no schedule changes.

## Run a job

1. In Windows, start PumpoMat, click **Enable tank** in Water simulation and wait for the splash to finish. At 1× speed the default 10 L run takes about 13 seconds plus the stop check. Without the physical model, the outlet needs simulated pulses or the no-flow protection will stop the job.
2. On Home select **Water** (V). Select whole litres up to the shared **Setup → Watering → Max/run** setting. It defaults to 1,000 L and accepts 1–3,000 L. The initial dose is 10 L, capped at **Max/run**. After that, the panel recalls the last reviewed amount, even after power loss, up to the current limit. The panel also shows the equivalent depth over the configured watering area. For example, 10 L divided by 140 m² gives 0.07 mm. Tap V or P for one litre per step. Hold for repeat and then ten- and hundred-litre steps.
3. Press **Review** (R) to save a changed amount. **Cancel** keeps this selection without starting a job. Choose **Cancel** (V), **Edit** (R) or **Start** (P). With the outlet meter off, review the estimated duration and blockage warning before pressing **Start** (P). The controller requires a healthy supply, valid float inputs, a qualified first output and no latched trip. If unavailable, the review screen shows the reason. Release Start to begin. The controller rechecks conditions and rearms each output separately before use.
4. Watch delivered and remaining litres and millimetres, the progress bar and the outlet rate. Press **Home** (V) to monitor the tank while watering continues. **Water** (V) reopens the same job until the stop check finishes. After completion, **Water** opens a new dose. Press **STOP** (R) on either screen to cancel. For metered doses the pump command drops before the one-second stop check. The result records any final pulses and explains short delivery. Press Home or wait 15 controller seconds to return. No interrupted job resumes after reset.
5. Alternatively use **Water now** on the [local dashboard](NETWORK.md). Review the dose before confirming. The browser can monitor or stop a panel job. Do not retry an uncertain request without checking the controller. Only one job can run, with no queued refill, test or delayed restart.

The manual job and stop check own the outputs. Automatic rain starts are suppressed while editing, reviewing, delivering and viewing the result. Manual jobs stop on the requested outlet count, user cancellation, loss of field supply, outlet flow loss, unexpected interlock loss or the job time limit including refills. A normal low level pauses delivery for a refill. Meter loss trips the existing no-flow protection. Pulses detected during the second half of the one-second stop check latch a flow-after-stop error. Inspect the installation before acknowledging under **Setup → Alerts**. A command off cannot physically stop a stuck relay. The existing hardware interlocks remain essential.

## Automatic refill during Water Now

When the low float opens, the pump shuts off. After a one-second stop check, the controller opens the valve if the level is still low. A job starting low waits for key release before filling. **Home** keeps the job running. **Water** reopens its progress. **STOP** cancels the whole job, including any pending restart.

The inlet target is the remaining dose plus 0.25 L for float and pump delays. The low float must also recover and qualify before pumping. The high float always closes the valve, even for a larger dose. After closing, the controller waits one second and checks for continued flow before separately rearming the pump. Repeat cycles are allowed. Only outlet pulses or cumulative pump command time count toward the requested dose.

The following initial limits are firmware constants. Check them against tank geometry and flow rates before operating real hardware.

- Up to 16 refills. The shared job time budget is 1.5 times the estimated fill and pump time including a 50 L fill allowance, plus two minutes, bounded between 30 minutes and four hours. Inlet volume is limited to the requested dose plus 50 L overall. A low float that stays dry through 50 L of one refill also stops the job. The extra volume allows for starting below the low float.
- With the inlet meter enabled, missing pulses first trigger the configured warning. If that warning persists for another full no-flow interval during automatic refill, the controller closes the valve. Hardware Test retains its warning-only behaviour.
- With the inlet meter disabled, the controller estimates refill volume using **Fill s/L**. The float, volume and time limits remain in force. This mode cannot verify inlet flow or detect a mechanically stuck valve from inlet pulses.
- A refill limit trips an error. Inspect the installation and acknowledge in **Setup → Alerts** before starting another job. Acknowledgement never restarts a job.

## Timing settings

In **Setup → Tank & flow meters**, select **Fill s/L** or **Drain s/L** before **Save settings**. Tap to adjust by 0.001 seconds per litre or hold for larger steps. Choose Done and then Save settings. Each channel switches independently between measured and timed flow when you turn its meter on or off. Home uses cyan for metered flow and amber with a tilde for timed estimates. The controller retains accumulated litres when you change sources.

A saved calibration updates both timing settings from the measured durations divided by the usable litres. Earlier calibrations supply these initial values on upgrade. Without calibration, the defaults are 2.000 s/L in and 1.200 s/L out, based on the simulator. Verify them for your installation. Editing a rate leaves the historical measurement unchanged.

Timed volume equals seconds commanded on divided by seconds per litre. At 1.200 s/L a timed 10 L dose runs for 12 seconds. Pump startup, changing pressure, relay delays and short cycles can affect accuracy. A blocked pump can register estimated litres even with no water moving. Supervise timed doses. The panel and browser warn before starting. No-flow and residual-flow checks require the meter. Stop, supply, interlocks, low float and the 30-minute pump-on limit remain in effect. Longer timed doses are rejected before starting.

Missing pulses from an enabled meter never switch the channel to timing. The existing rain timeout when the outlet meter is disabled is unchanged. The full-to-full rain balance requires both meters. Home uses the active usable volume to estimate tank level and rain credit with either metered or timed flow.

## Calibrate the meters

From Home select **Setup → Tank & flow meters**. Navigate with Next to **Inlet pulses/L** or **Outlet pulses/L**. Edit each calibration independently from 1 to 9,999 pulses/L. Tap to adjust by one or hold to advance in tens and hundreds. Choose Done, continue to Save settings and press Save. The YF-B1 inlet defaults to 660 pulses/L. The outlet starts at 450 pulses/L until calibrated. Saved values take precedence, including older installations with 450 on the inlet. The controller stores the new values with existing meter and rain settings in NVS or the simulator's firmware.ini.

For a known volume, divide measured pulses by litres and round to the nearest integer. For example, 6,200 pulses over 10 L gives 620 pulses/L. Use a suitable reference vessel and verify again across expected flow rates. Changing the controller calibration does not change the simulated physical meters. Existing volume totals retain their old conversion. New pulses use the new setting. The outlet calibration applies to rain pump-out too.

## Adaptive calibration

**Setup → Tank & flow meters → Usable tank** is the volume between the low and high floats. A new installation shows **Not set**. A previous calibration supplies the initial value on upgrade. Setup shows whole litres. Calibration keeps the exact millilitres for level estimation, timing and [continuous run limits](PHASE-A.md#continuous-fill-and-drain-limits). Adjust in 1 L steps or hold for larger changes, then choose **Done → Save settings**. The upper limit is 100,000 L. Set the volume before saving with **Inlet meter** off. A missing reference also blocks calibration in that mode. The simulator's physical tank configuration remains independent.

**Calib. FlowMet./Timing** always measures fill and drain durations. The saved meter selections determine the volume reference and whether the wizard updates outlet pulses per litre.

| Inlet | Outlet | Volume reference | Outlet factor |
|---|---|---|---|
| On | On | Measured with inlet pulses | Recalculated |
| On | Off | Measured with inlet pulses | Unchanged |
| Off | On | Saved usable tank volume | Recalculated |
| Off | Off | Saved usable tank volume | Unchanged |

With the outlet meter off, the controller cannot detect a blocked pump from flow. The preview warns before Start. Stay with the equipment and stop if the pump runs without discharging water. The float interlocks and time limits remain active.

### Bypassed YF-B10 and timing procedure

The firmware measures **pulses per litre of total pump discharge** at the current bypass position and operating conditions. Check the inlet reference first. Its error carries through to the result. Use the normal hose, nozzle and pressure. Repeat the run if the bypass or downstream restriction changes. If results vary substantially across operating conditions, a single factor will give unreliable doses. A blocked meter branch can stop the pump even with water flowing through the bypass.

1. Choose dry conditions and isolate any other inflow, leaks or draws. Route the discharge for the initial drain plus a full working tank volume. Supervise the whole cycle. The default 300 L simulation starting at 150 L discharges about 360 L in total.
2. Verify **Inlet pulses/L** with the inlet meter on, or check **Usable tank** with it off. Save any edits first. From **Setup → Tank & flow meters**, press **Next** once, open **Calib. FlowMet./Timing**, check the displayed reference and press **Start**.
3. If already low, the valve first raises the level until the low contact closes. The pump then drains to the falling low edge. These positioning pulses are excluded. The valve fills to the high float, then the pump drains to the same low edge. Each transition includes a one-second stop check to capture residual flow.
4. Review the measured or preset volume, both durations and their calculated seconds per litre. With outlet metering enabled, also check the pulse count and proposed integer factor. For example, 158,400 inlet pulses at 660 pulses/L measure 240 L. With 21,600 outlet pulses the result is 90 pulses/L. Choose **Save** to apply it or **Discard** to leave the previous value intact. Check a separate measured dose before relying on it.

**Save** stores the volume, both durations, both derived s/L settings and any new outlet factor together. Later edits to usable volume, timing or meter factors leave this calibration history unchanged. Return to **Setup → Tank & flow meters → Calib. FlowMet./Timing → Last** to see them after a restart. Last appears after the first successful save with this firmware. Previous meter settings remain valid. Discarded or interrupted runs leave the saved measurements unchanged.

- **Preset** identifies the saved volume used with inlet metering off. **Usable** is the measured refill between float limits, rounded to the nearest millilitre. It includes inlet pulses as the valve closes. A 300 L tank with floats at 30 and 270 L typically yields about 240 L plus any run-on.
- **Fill** runs from the inlet command to the high float trip. **Drain** runs from the final pump command to the low float trip. Both include actuator startup and exclude initial positioning and stop checks. The display shows minutes, seconds and milliseconds.
- Windows saves the measurements in the tank section of firmware.ini. The ESP32 uses the meters19 record in NVS. These measurements describe the last saved run. They set the initial timing values for estimated flow. Simulator parameters, watering limits and protection thresholds stay unchanged.

Press the middle **STOP** or use the browser stop during a run. The wizard aborts on missing flow on an enabled meter, unexpected metered flow in the opposite direction, interlock loss, unstable endpoints or a 30-minute limit per moving stage. No partial calibration is saved. Unmetered rain and leaks cannot be detected reliably. Discard affected runs.

In Windows, set the tank model's inlet to match the reference and its outlet to an effective value such as 90 pulses/L. Disable rain and leaks, enable the tank and run the wizard. The tank model represents a constant bypass fraction. Saved simulator parameters and firmware settings are independent and both survive upgrades.

## Verification and limits

[Watering](lib/PumpoMat/src/Watering.cpp) measures from the accumulated outlet counter at the start of each job, across PCNT rollovers. It checks the target each firmware loop. The display refreshes progress every 200 ms. Flow uses a 500 ms sample. The result shows metered volume, which may differ from actual water by pulse quantization, calibration and pump coast-down.

The [manual SIL tests](tests/manual_tests.cpp) use a 20 mL tolerance with default pump dynamics at 1, 10, 80, 300 and 1,000 L, including a 300 L job starting at 31 L with repeated refills. The 80 L case uses 620 pulses/L and crosses the hardware counter limit. Other cases exercise cancellation, low water, reset, a disabled meter, continued flow after stopping, loss of power or flow and the runtime limit across clock wrap. The [GUI](tests/gui_tests.cpp) and [network](tests/network_tests.cpp) tests exercise real controller entry points. The 1–3,000 L range, runtime limit, settling interval and test tolerance are initial engineering choices. Verify them on the actual installation before relying on them.
