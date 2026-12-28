# PumpoMat embedded application plan

Phases A and B, automatic refill and the first weekly scheduler are implemented. This roadmap covers product firmware. The [SIL plan](SIL-PLAN.md) covers its test environment. Keep the [original firmware](reference/esp32-original) frozen, the [pin map](BASELINE.md) unchanged and the [board interlocks](HARDWARE.md) independent.

## Phase A delivered

See [the operating guide](PHASE-A.md) for the controller modules, settings, protection logic and test instructions. The splash and board mapping are unchanged. Home, Setup, Hardware Test and flow settings are active. The Sprinkl home screen, tank estimator and rain credit are implemented. Water Now includes [automatic refill](PHASE-B.md#automatic-refill-during-water-now). The weekly scheduler applies rain credit before dispatch. Rain falls on the plants as well as the collector. Use the full-to-full water balance as a separate diagnostic. Never mistake collected litres for garden rainfall or spend both estimates for one storm.

## Phase B delivered

[Metered manual watering](PHASE-B.md) uses a separate job engine, calibrated outlet pulses and a bounded stop check. The front panel and authenticated local browser can initiate one dose with automatic low-level refills. Inlet and outlet calibration are independent persistent settings. Disabling a meter switches that channel to an elapsed-time estimate. With the outlet meter off, a supervised manual dose requires confirmation of timed operation without blockage detection. Confirm field tolerance, runtime limits and stopping behaviour on the pump before using these defaults outside SIL.

## What the user does

- **Timer** runs a weekly programme. One weekly total in litres or millimetres is split across selected weekdays with a shared local start time and a rain credit switch. Show the next event and a preview of its adjusted dose.
- **Manual** is a one-off watering job. Enter litres, review, start and watch delivery. Ignore rain credit. Return to the existing mode after completion or cancellation. Leave the weekly programme, pause state, credit and future events unchanged.
- **Hardware test** is a separate, explicitly entered screen. Suspend scheduling and retain the current Valve, Rearm and Pump button functions and diagnostics here. Enter only from idle. Force commands off on exit, inactivity timeout or lost remote test session. Never restore test mode after reset.
- Always show the selected mode, actual activity and any reason watering is blocked. An explicit Stop cancels a job, including any pending refill. A future timer occurrence can still run. Provide a persistent **Pause schedule** for maintenance or winter.

## Screens on the 160 × 128 TFT

Keep the existing splash. Set outputs off first, load and validate settings, and qualify inputs before allowing operation. Boot must work without Wi-Fi. Start network sync independently. Distinguish waiting for time from a failed sensor. Require release of buttons held at startup.

Use a compact home screen and scrollable detail pages. Use the three physical buttons as context-sensitive keys with a compact 13-pixel footer. Draw the current actions in the footer. During a job keep a dedicated Stop on every awake screen. Wake a dark screen with one keypress before using Stop. Confirm starts and destructive changes. Use the browser for easier editing of multiple events and credentials. Keep core watering functions usable without a browser.

```text
Sprinkl           14:32
Tank 75%      IN  METER
              OUT TIMED
Rain credit  15.00 L
Last: --
Next: --
[Water] [Setup] [Stats.]
```

- **Home** and the menus share a round status light that follows the physical LED with one green, two yellow or three red flashes per cycle. A future rain-aware timer event may show **Next: Wed 18:00 30 (-8) L**. During rain pump-out show progress and a dedicated Stop key.
- **Setup** starts with **Alerts** and **Weekly watering**. Use **Setup → Test** to check field supply, tank state, pump and valve commands and meter pulses. The board has no relay feedback. Distinguish command from flow confirmation. Never show SIL-only sensor truth on the TFT or cloud.
- **Manual** edits litres with coarse and fine steps. Preview expected refill behaviour and require Start. Show delivered and remaining litres and an explicit reason for any short delivery.
- **Hardware test** shows raw inputs, meter counts, outputs and interlock status. Keep protection limits active. Make the overridden schedule obvious.
- **Weekly watering** shows the target, equivalent volume, days, time, rain setting and maximum per run. Home shows the last outcome and next adjusted dose.
- **Settings** groups tank and plumbing, rain, weather, time and network, display, limits, calibration and service history. Show units, validate combinations and support cancel. Provide a confirmed reset to defaults.

## One controller for every interface

Keep C++ control and policy in `lib/PumpoMat/src`. The ESP32 and SIL adapters supply pins, counters, clocks, storage and network transport. The TFT, [browser and future Railway client](NETWORK.md) submit requests to the same controller. All read one status snapshot. Retire direct actuator routes outside explicit test mode when the new controller takes ownership. The Windows laboratory remains separate.

1. **Inputs and measurements** qualify field power and contacts, track rollover-safe pulse totals, calculate filtered flow and measure jobs from the outlet counter delta. Use calibrated pulses per litre and retain fractional conversion precision. Base protection deadlines on monotonic time.
2. **Operating policy** separates selected mode, maintenance pause and actual job state. Accept at most one job from manual, timer or remote sources. Reject competing starts with a reason. Stop and protection events take priority. Never queue a surprise start.
3. **Watering engine** progresses through Idle → Check → Fill if needed → Settle → Pump → Verify stop → Complete. Permit bounded refill cycles only under the agreed policy. Stop, fault or reset cancels pending actions. Count delivered litres across all pump segments. Never count inlet pulses as delivered water. End on the first of target reached, stop, interlock trip or limit exceeded.
4. **Output control** is the only owner of pump, valve and rearm GPIOs. Retain existing input qualification, rearm pulse timing and independent latch protection. Default to sequential fill and pump. A normal full float stops filling. A normal low float stops pumping before any refill. Wait for stable recovery and fresh qualification. Never automatically retry an unexplained trip.
5. **Schedule and rain** produce a requested job and explain its dose. No direct GPIO writes. Record event ID, intended local date, target, credit applied, delivery and outcome.
6. **Time, settings and history** use replaceable interfaces. Store versioned validated settings in ESP32 nonvolatile storage and a separate per-user SIL firmware file. Keep laboratory `default.json` independent. Save edits atomically, retain a known good configuration, limit flash writes and exclude credentials from logs and scenario exports.

## Water supply and protection

The two floats distinguish low, between, full or contradictory when field power is healthy. With lost field power, level is unknown. An exact volume between floats is unavailable. An optional metered estimate must be labelled and invalidated when uncertain. Never depend on it to protect the pump.

**Agreed refill policy (A)** — use collected water first. Keep the inlet closed while idle to leave room for rain. When low, stop the pump and top up just enough to finish the remaining dose, allowing a minimum margin to clear the low float and settle. Repeat in bounded cycles if necessary. Saving supply water takes priority over speed. Stop earlier on high float or any limit. Require recovery before rearming. Bound refill count, litres and elapsed time. If the inlet meter is disabled, use configured fill seconds per litre with float, time and volume limits. An enabled meter that loses pulses must never silently switch to timing.

The [SIL example](WATER.md) has 300 L capacity, a 30 L low float and a 270 L high float. A high-to-low cycle nominally provides 240 L. Verify real float heights and usable volume. At 50 L/min, 200 ms of pump operation delivers about 0.17 L. Measure stop delay and residual flow before choosing minimum dose, sampling interval and tolerance. Separate high-rate job metering from slower display refresh.

| Condition | Proposed action and test |
|---|---|
| Low field supply, conflicting floats or invalid settings | Drop both commands, explain inhibition and require safe recovery |
| Pump commanded with no outlet flow after startup grace | Stop, latch fault and record partial delivery |
| Valve commanded with no inlet flow, excessive fill time or volume | Close command and latch fill fault |
| Unexpected sustained flow after closing or stopping | Alarm and inhibit further jobs. Software cannot close a mechanically stuck valve |
| Flow with output off | [Warn independently per enabled meter](PHASE-A.md#unexpected-flow) at 5 L by default, adjustable from 1 to 20 L. |
| High float during rain | Close valve and qualify a fresh rain event. With metering, deliver at least the target and continue until below full while outlet flow persists. Without metering, stop below full or trip at the configured timeout. A separate rain pump limit applies to both modes (default 30 minutes). No refill. See [Phase A](PHASE-A.md#automatic-rain-pump-out) |
| User stop, mode change or restart mid-job | Stop first, record interruption, never resume silently |
| Lost Wi-Fi or weather service | Local control continues. Use the last valid clock within the agreed age limit and fall back to local rain logic |
| Time unknown or too stale | Block scheduled starts. Allow guarded manual use |

Add maximum job volume, runtime, daily allowance and a maximum refill count. Choose actual limits from installation measurements. Define acknowledgement and rearm separately. Clearing a fault never starts a job. Test fault cases before enabling unattended operation.

## Rain credit

Treat a full event as evidence of rain. A nearly full tank might need only one litre to trigger the float. Continued heavy rain may cause overflow with no new transition. Neither the number of events nor tank capacity determines garden rainfall.

**Agreed principle: credit is consumed as well as decaying**

1. Qualify a stable transition to full and exclude valve activity, supply loss and unknown levels as described in [the operating guide](PHASE-A.md).
2. Convert the unaccounted litres to effective rainfall in mm using the roof collection area and rain efficiency. Apply the cap in mm and decay in mm/day. Store depth and time. Multiply remaining depth by the watering area for the equivalent litre credit. The weekly program spends this credit once per eligible run.
3. At the start of a rain-aware event, freeze the adjustment. Deduct the smaller of credit and nominal dose. Skip a zero target and log the reason. Consume the deduction once so two jobs cannot both spend it. Unadjusted events and manual jobs do not spend credit. A later rain event affects future jobs.
4. Commit the local date and deduction together before operating either output. A full rain skip consumes only that day’s share. No debit for a blocked start. Record the decision against the occurrence to avoid double spending across restarts.
5. Use monotonic elapsed time while running. Restore elapsed downtime only from credible UTC timestamps. Never create credit on a backward clock adjustment. Mark time uncertainty and avoid counting downtime twice.

Default garden settings are a 30 m² collection area, a 140 m² lawn, 100% rain efficiency, a 10 mm cap and 0.5 mm/day decay. A 60 L shortfall adds 2 mm or 280 L. After one day 1.5 mm or 210 L remain. A rain-aware 2 mm event would then water 0.5 mm (70 L) and consume 1.5 mm of credit. If the garden has multiple independent zones, reconsider a shared balance before implementing this rule.

## Weekly timer and clock

### Weekly watering, fixed distribution (Option A)

Open **Setup → Weekly watering → Open**. The default is **off**, 15.0 mm/week, Monday, Wednesday and Friday at 05:00 local time, rain credit on, shared maximum 1,000 L per run. Switch **Enabled** off and save to pause. **Back** returns to the Setup draft. **Save setup** commits all settings together. Calibration is fourth in [Setup](PHASE-A.md#setup-order). Factory Reset is last and requires a separate confirmation.

- Select **Units** to convert the target to whole litres or tenths of a millimetre. **Target/week** edits that quantity. Tap for a single step or hold to accelerate. For **Days**, move with Next, Toggle each day and press Done. Edit **Start** once for all days. The time wraps at midnight.
- Depth uses the lawn watering area. 15 mm × 140 m² gives 2,100 L/week or 700 L on each of three days. The litre target stays constant when the area changes. Round the weekly volume once to the nearest whole litre. Assign any extra litres to the earliest selected days so doses differ by at most 1 L.
- **Setup → Max/run** sets a shared 1–3,000 L ceiling for Water Now, the local browser and weekly watering. Edit in litres and read the equivalent depth for the configured lawn area. An area change leaves the volume ceiling fixed. The previous weekly limit carries over automatically. Validate the unadjusted weekly amount against the selected day count and limit before saving, including changes to lawn area. Show the required maximum when blocked. At 2,100 L per week, two days require 1,050 L each. Add a day, lower the target or explicitly raise the limit. At least one day and 1 L per run are required. [Timed weekly watering](PHASE-A.md#timed-weekly-watering) requires explicit panel approval, a usable tank volume and valid fill and drain times. Both timed modes limit the requested pump time to 30 minutes. Scheduled doses must fit before rain deductions.
- The Home preview uses current credit and may change as credit decays. At dispatch, round available credit to the nearest litre, cap the deduction at the nominal dose and never consume more credit than exists. A full deduction skips the pump. The job does not change if rain arrives later.
- Only the scheduled local minute is eligible. Leave the panel on Home or Stats. for automatic starts. A busy controller, active Test, editing, blocked inputs or a missed minute never increases another day’s dose. No backlog. Use the existing UTC or Europe/Stockholm clock. A missing or frozen clock prevents starts. The date guard prevents duplicates on a repeated autumn hour or reset. A nonexistent spring minute is skipped. The Windows clock can be set in simulation. ESP32 needs network time configured.
- The latest local date, time, nominal litres, deduction, delivered mL and result are stored with the settings and credit in **meters16** on ESP32 and **firmware.ini** in SIL. Existing meters9 through meters15 schedules are preserved. The new record also stores the last manual dose selected on the panel. The [continuous fill and drain limits](PHASE-A.md#continuous-fill-and-drain-limits) use the saved usable volume and timing settings with a default factor of 150%. Earlier versions migrate with scheduling disabled. Screen defaults are 50% brightness and a five-minute timeout. A failed claim write blocks starting. An interrupted job never resumes after boot.
- Weekly jobs use the same sequential pump, low-float refill, stop checks and protection logic as Water Now. They allow up to 16 refills with the existing 50 L reserve. The job time budget uses 1.5 times the estimated fill (including reserve) and pump time plus two minutes, bounded between 30 minutes and four hours. These are initial engineering limits. Check actual flow rates and float span before field use. STOP on Home or the job screen cancels the remaining delivery.
- Future work includes a longer event history, offline clock quality tracking, and weather forecasts. Neither forecast-based postponement nor automatic redistribution is part of this release.

## Open-Meteo later

1. Start with an optional read-only weather page. Configure latitude, longitude, time zone, refresh interval, maximum age and an explicit enable switch. Fetch asynchronously, cache dated results and show source, update time and availability. Keep location local until the feature is enabled.
2. Request seven completed local days and seven forecast days including today. Separate today's partial observations from future estimates. Use rain and showers in mm, distinguish snowfall and use forecast probability for decisions. Model history is an estimate at the garden location. See the [Open-Meteo forecast API and daily variables](https://open-meteo.com/en/docs).
3. Show the full week but use a shorter horizon for decisions. Initially suggest a single bounded deferral for likely substantial rain in the next 12–24 hours. Re-evaluate at the deadline, honour watering windows and set a maximum postponement. Use hourly data for a rolling horizon. A forecast alone never permanently cancels a dose.
4. Compare weather history with local full events in SIL before allowing automatic deductions. Avoid counting the same storm twice. Start with one historical source per event. For weather-based credit, 1 mm over 1 m² equals 1 L. Use **irrigated area** and an effective rainfall factor for watering demand. Roof catchment area describes water supply and belongs in a separate estimate. Never deduct an entire seven-day total again on each run.
5. Stale, invalid or unavailable data falls back to local logic. An event that ignores rain also ignores weather deferral. Use recorded responses to test rain, dry periods, stale forecasts and network errors.

## Settings inventory

- Tank capacity, low/high positions, refill policy, inlet and outlet calibration, pump startup and valve settling times.
- Minimum and maximum dose, daily and per-job limits, fill timeout, flow thresholds, grace intervals, retry policy and service timeout.
- Credit per full event, cap, decay, quiet period, minimum time between events, credit reset and event history.
- Weekly programmes, operating mode, schedule pause, time zone, NTP host, sync interval, clock freshness and optional manual time.
- Wi-Fi provisioning and reconnection, device access, cloud enable and endpoint, remote permissions and credential replacement. Changes must not leave the controller inaccessible.
- Weather location and decision parameters, display brightness and sleep, units, calibration wizard, recent jobs, alarms, firmware version and factory reset.

## Implementation order and acceptance

| Stage | Deliverable | Demonstration before moving on |
|---|---|---|
| A | State model, shared command interface, settings defaults, splash, home navigation and isolated hardware test | Startup safe with held buttons, existing manual checks still work, Stop wins over competing commands |
| B | One metered manual job, initially without refill, flow calibration and basic protections | Deliver a requested dose within a measured tolerance, stop on low, no flow, field loss or cancel, show partial result |
| C | Manual refill and refill protection implemented. Persistent limit settings, interruption record and broader fault injection remain | Test long doses, stop during refill, bad sensors, stuck valve, reset and invalid settings. Add the needed [SIL fault injection](SIL-PLAN.md) here |
| D | Fixed weekly program and latest occurrence implemented. Extended history and clock monitoring remain | Run an accelerated week, including offline startup, overlaps, clock jumps, DST and reboot during delivery |
| E | Local rain credit, area settings and Home display implemented. Integrate per-event opt-out and deductions with both timer units | Verify full-at-boot, bouncing float, valve fill, heavy rain, decay, skip, two events and restart |
| F | Browser configuration and history, remote policy and optional weather preview | Same command validation on TFT and web. No secret leakage. Weather failure leaves local operation intact |
| G | Opt-in weather decisions, fault regression and bench validation | Replay representative weeks, verify actual flow and interlocks, then assess readiness for unattended use |

Each stage builds ESP32 and Windows, adds deterministic tests and checks the real TFT layout in SIL. Do not couple the early stages to Railway availability.

## Decisions for later stages

1. Define acceptable dose tolerance and fallback if an inlet or outlet meter is disabled. Avoid silently substituting guessed litres. Calibrate the two meters independently before using them for a dose.
2. Confirm the number of irrigation zones, irrigated area, maximum watering hours and daily volume. Choose a collision rule if a manual run overlaps an occurrence. Do not edit the schedule in response to a manual job.
3. Verify the independent overflow route, acceptable no-flow delay, maximum test duration and limits on the actual installation.
4. Decide offline clock holdover, battery-backed timekeeping and permissions for remote starts.
