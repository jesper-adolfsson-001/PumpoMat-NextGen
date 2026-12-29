# Sprinkl watering and statistics plan

**Implementation plan · Watering 1–9 complete in SIL · physical verification pending** · [Phases and SIL tests](#7-implementation-phases-and-sil-tests) · [Acceptance checklist](#8-acceptance-checklist)

[Software](README.md) · [Existing weekly schedule](FIRMWARE-PLAN.md) · [Current rain credit and pump-out](PHASE-A.md) · [Current statistics](STATS-PLAN.md)

The weekly target is the amount the lawn should receive in a dry week. Rain can replace scheduled watering. **Scheduled watering never reduces the next scheduled dose just because the pump ran.** With a 15 mm weekly target split over three days, a dry week should deliver 5 + 5 + 5 mm, assuming all three runs are eligible and above the minimum.

Watering 4 replaces tank-balance credit and fixed daily subtraction. Watering 5 and 7 implement the statistics and chart design below. The new statistics, rain credit and watering debt start empty. Keep the existing schedule, calibration and other controller settings.

## The three quantities to keep separate

| Quantity | What it tells the operator | What happens at midnight |
| --- | --- | --- |
| Daily history | What rain was estimated, what the pump delivered and what rain replaced | Close the local date and start an empty day |
| Rain credit | How much unused rain can still replace watering | Reduce unused credit and expire old contributions |
| Watering debt | How much irrigation was deliberately postponed because the dose was too small | Carry it forward unchanged to the next eligible watering |

History is a record of events. Spending or ageing credit must never rewrite yesterday’s rain. Resetting the daily counters must never erase unused credit or debt.

## 1. Estimate rainfall from automatic pump-out

Use the volume discharged during automatic rain pump-out. Let **V** be litres, **Ac** the collection area in m² and **Aw** the watering area in m². One litre per square metre equals one millimetre.

| Contribution | Calculation | Example with 300 L, Ac = 30 m², Aw = 140 m² |
| --- | --- | ---: |
| Estimated natural rain on the lawn | V / Ac | 10.00 mm |
| Collected water pumped onto the lawn | V / Aw | 2.14 mm |
| **Effective rain added before the cap** | **V × (1 / Ac + 1 / Aw)** | **12.14 mm** |

The first term assumes the lawn received the same rain as the collector. The second assumes all pump-out water reached that lawn. The pump moved **300 L once**. The 12.14 mm represents about 1,700 L of water on the lawn, including estimated direct rainfall. Never report 1,700 L as pump throughput.

**Measurement limitation.** Pump-out is a proxy for collected rain. Stored water, inlet water, overflow, partial fills and a delay between rain and pump-out can distort the estimate. A full tank pumped out immediately after enabling the feature is particularly ambiguous. If pump-out is off, this method supplies no new rain estimate. Show missing coverage where known. A future Open-Meteo comparison should use only the natural-rain estimate and flag uncertain dates.

Count **every automatic pump-out** the same way, including the one-time start when enabling with an already-full tank. Use actual discharge, including partial runs. For unmetered pump-out, use timed volume and mark it as estimated. Apply no separate correction for mixed inlet water. Never add the old tank-balance estimate on top. Exclude manual watering, scheduled delivery, Test, calibration and tap fills from this calculation.

**Calibration.** Remove the rain-efficiency multiplier and its Setup entry. Use the effective collection area to calibrate the rainfall estimate. For example, if 240 L reaches the tank during 10 mm of independently measured rain, the effective collection area is `240 / 10 = 24 m²`. Use a representative period with no overflow, other inflow or net change in stored volume. A smaller collection area increases the estimated rain for the same discharge.

Changing **Ac** affects only future estimates of natural rain (`V / Ac`). It leaves the measured litres, the lawn application depth (`V / Aw`), existing credit and historical records unchanged. The daily retention factor controls how unused credit ages.

## 2. Age and spend rain credit

**Rain memory** covers 1–14 local dates, default 7. Today counts as the first date and has age zero. Keep a separate unused balance for each contributing date. This memory is independent of the seven-day chart.

1. At each local midnight, multiply surviving balances by the configurable retention factor **f** (default 0.85). Drop contributions when their age reaches the memory setting. Apply elapsed dates after a restart, including days when the controller was off.
2. Add new effective rain to today’s balance, limited to the space left under the cap. Record the entire estimate in history even when the cap rejects part of it.
3. At a scheduled watering, spend the oldest remaining credit first. Deduct only the amount actually used. Keep any unused balance with its original date.

For untouched rain, the contribution after n days is `rain × fⁿ`. A 10 mm event contributes 10 mm today, 8.5 mm tomorrow and 7.225 mm after two days. Once 5 mm is spent today, only the remaining 5 mm ages, giving 4.25 mm tomorrow. Do not sum the original daily rain again or apply the decay twice.

With a one-day memory, credit expires at the next midnight. At the seven-day default, an untouched 10 mm event has 3.77 mm left at age six and expires at the seventh midnight. Shortening memory drops out-of-range credit. Increasing memory cannot restore expired or spent credit.

## 3. Decide what to water

Keep the existing weekly target in litres or mm, selected weekdays, local start time and distribution of whole litres. Apply this calculation only once for an eligible scheduled occurrence. Use equivalent depths below for readability.

| Step | Rule |
| --- | --- |
| Demand | Today’s nominal dose + outstanding debt |
| Rain used | Smaller of demand and available credit, or zero if rain compensation is off |
| Remaining demand | Demand − rain used |
| Fully covered | If zero, run no pump and clear the debt |
| Too small | If positive and strictly below the minimum, defer the entire remainder |
| Large enough | At or above the minimum, request the remaining amount within the existing run limits |
| Record | Spend credit once, replace the previous debt with the new remainder, and log actual delivery separately |

**Debt rules.** New rain can cover old debt. Debt does not decay. Disabling or changing the weekly schedule clears debt on a successful save. Cancelling an edit, saving an unchanged schedule or changing unrelated settings leaves it intact. Cleared debt never counts as a saving.

Carry forward the entire amount above the permitted run size. For example, with a 1,000 L dose, 140 L debt, no rain and **Max/run** of 1,000 L, request 1,000 L and retain 140 L for the next eligible run. There is no separate debt cap. When the nominal dose already reaches Max/run, debt can remain until rain covers it or the schedule changes.

Respect all existing limits, including timed-mode limits. Deliberate small-dose deferral and excess above the permitted request create debt. With [forecast-aware watering](OPEN-METEO-PLAN.md#4-dose-and-debt), anticipated rain can also defer new demand. Only actual credit counts as saved. A missed start, STOP, fault or interruption never creates catch-up demand. If a start is blocked before acceptance, leave credit and debt unchanged.

A 2 mm minimum at 140 m² equals 280 L. Exactly 280 L runs. Zero disables the minimum. Keep enough internal precision for repeated decay and conversions. Round at the controller’s delivery boundary and retain fractional credit without spending more than exists. Show estimates in the preview and commit the decision once at dispatch.

### Worked example A · Avoid self-compensation

Monday’s target is 5 mm with 2 mm of unused credit. Spend 2 mm and deliver 3 mm (420 L at 140 m²). Record 2 mm saved and 3 mm scheduled delivery. Both credit and debt end at zero. With no further rain, Wednesday’s target is the full 5 mm.

### Worked example B · Carry a small dose forward

| Day | Nominal | Debt in | Credit used | Pump delivery | Debt out |
| --- | ---: | ---: | ---: | ---: | ---: |
| Monday | 5 mm | 0 mm | 4 mm | 0 mm | 1 mm |
| Wednesday | 5 mm | 1 mm | 2 mm | 4 mm | 0 mm |
| **Total** | **10 mm** | | **6 mm** | **4 mm** | |

Monday’s deferred 1 mm is not a saving. Wednesday’s 2 mm of credit is new available rain. The two days balance without counting the deferred amount twice.

### Worked example C · Carry surplus rain forward

With 12 mm available on Monday morning, no further rain and a 5 mm dose every other day, Monday uses 5 mm and leaves 7 mm. Wednesday has `7 × 0.85² = 5.0575 mm` and uses 5 mm. Friday has about 0.042 mm left and delivers about 4.96 mm. The week accounts for approximately 10.04 mm saved and 4.96 mm delivered before whole-litre rounding.

## 4. Statistics and charts

The main Stats view offers **Tap fill**, **Rain pump-out** and **Estimated rain**. Each series has its own unit. With the areas in the example above, a 300 L pump-out shows **300 L** under Rain pump-out and **10 mm** under Estimated rain. The additional 2.14 mm contributes to credit and appears separately in Lawn Water.

| View | Coverage for all three series |
| --- | --- |
| Daily | Today and the previous six local dates |
| Weekly | Current Monday–Sunday week and the previous 51 weeks |
| Monthly | Current calendar month and the previous 11 months |
| Year to date | Totals from 1 January through today |

Use histograms for daily, weekly and monthly periods. Show the selected period’s exact value, mark partial periods and keep gaps when the system is off. Remove the previous-year comparison and its controls.

### What to record

| Quantity | Accounting rule |
| --- | --- |
| Tap fill, L | Inlet volume during normal valve fills, including refills. Mark timed estimates. Exclude Test, calibration and unexpected flow with the valve off. |
| Rain pump-out, L | Automatic discharge only, including the first full-tank start. Exclude scheduled and manual delivery. |
| Estimated rain, mm | Sum V / Ac using the collection area at each pump-out, before credit cap, decay or spending. |
| Scheduled demand, L and mm | Nominal eligible doses before credit. Exclude carried debt already counted on an earlier date. |
| Scheduled delivery, L and mm | Actual amount delivered, including partial jobs |
| Manual delivery, L and mm | Actual Water Now delivery, including partial jobs |
| Saved watering, L and mm | Rain credit actually spent, including fully covered doses. Exclude expired, capped, deferred and undelivered amounts. |
| Deferred balance, mm | Closing debt on dates when it changes. Never sum daily closing balances. |
| Outcome and quality flags | Fully covered, deferred, completed, interrupted, estimated or missing coverage |

### Watering summary and preview

- Keep manual and scheduled delivery separate. Manual watering neither adds nor spends rain credit and has no effect on debt or the savings percentage.
- YTD savings are `100 × saved L / (saved L + scheduled delivered L)`. Show a dash when the denominator is zero. Exclude outstanding debt and failed delivery. Use totals for the percentage. Saved watering measures scheduled demand covered by rain. Tap fill measures actual supply use on the date of filling.
- **Next watering** shows nominal dose, debt, usable credit and expected delivery or deferral separately from the charts.

## 5. Settings

| Setting | Starting value | Meaning |
| --- | ---: | --- |
| Collection area | 30 m² | Effective area used to estimate natural rain |
| Watering area | 140 m² | Existing setting |
| Weekly target | 15 mm | Existing example, schedule disabled by default |
| Daily retention factor | 0.85 | 85% of unused credit survives each midnight |
| Rain memory | 7 days | 1–14 days in one-day steps, including today |
| Maximum rain credit | 30 mm | Configurable. Excess remains visible in rain history |
| Minimum scheduled dose | 2.0 mm | 0–4 mm in 0.2 mm steps. Zero disables small-dose deferral |

## 6. Persistence and recovery

- Use the schedule’s local calendar, including Stockholm daylight-saving changes. Split delivered volume at midnight for jobs crossing dates. Count demand and credit once on the scheduled date.
- Keep live credit, debt and the last scheduled occurrence independent of chart history. Save their changes together before starting a scheduled job. Protect against duplicate credit, debt and delivery entries after reset or clock correction. Never restart an interrupted pump automatically.
- Skip empty-day writes. Age balances across calendar gaps without inventing activity. With an invalid clock, block scheduled starts and flag undated measurements. Never assign them to an arbitrary date.
- **Clear Statistics** erases historical charts only. **Clear rain credit** clears unused rain only. **Factory Reset** restores settings and clears live credit and debt while preserving chart history.
- Update daily, weekly and monthly totals from the same event exactly once. Expiring a daily record must leave longer periods intact. Allocate each event to its own local month and year even when a week crosses a boundary. Sum the current year’s monthly totals for YTD. Keep historical depths fixed when areas change.
- **Fresh start on first upgrade.** Do not convert previous statistics or import old credit. Initialize the new history, credit and debt once. Preserve the last occurrence guard to prevent duplicate watering. Never replay the old occurrence into the new charts. Subsequent reboots restore new records.

## 7. Implementation phases and SIL tests

Implement in order. The first three phases build and test the calculations independently. Phase 4 connects them to the live controller and introduces the fresh start. Phases 5–7 cover history, controls and charts. Phase 8 verifies the complete system.

**For every phase**, add the listed checks to the existing CTest suites, run the focused tests, then run the full Release suite and both ESP32 compile checks. Use temporary SIL profiles and a controlled clock. Record results here before marking a phase complete. From `SW`, use `.\build.ps1 -Release -CloseSimulator -Gui` for the local build, tests and simulator review. The suite names below identify where to add coverage. Verification results appear under each completed phase.

### Watering 1 · Pump-out and rainfall calculations

**Deliverable** — Calculate natural rain, lawn application and total effective rain from one discharge. Keep the three quantities separate. Define units, precision and rounding for both metered and timed flow.

**SIL** — Extend `rain_credit` and `water_balance`.

- At 300 L and 30/140 m², verify 10 mm natural rain, approximately 2.14 mm lawn application and 12.14 mm effective rain. Count 300 L of discharge once.
- Change Ac to 25 m². Verify 12 mm natural rain with the same 300 L and the same lawn application. Reject zero area. Check zero volume and fractional volumes.
- Compare a single discharge with the same volume split across multiple events. Check the agreed rounding tolerance and the timed estimate flag.

**Calculation contract.** [PumpOutRain](lib/PumpoMat/src/PumpOutRain.h) takes the discharge delta in whole microlitres and the two areas in tenths of a square metre. Both metered and timed sources use the same calculation. The timed flag identifies an estimated volume. The [implementation](lib/PumpoMat/src/PumpOutRain.cpp) rounds each depth to the nearest nanometre, with half values rounded up, then adds the two rounded depths. One millimetre is 1,000,000 nm. The physical volume is preserved exactly.

For a fixed area, splitting the same volume into three events can change each summed depth by at most 1 nm compared with one event. In the 300 L test, three 100 L events produce 1 nm less natural rain and 1 nm more lawn application. Accumulate flow samples before converting a discharge to depth. A zero discharge is valid. Invalid areas or a volume too large for safe arithmetic return failure and an empty result.

**Verified locally.** The focused [rain_credit](tests/balance_tests.cpp) and [water_balance](tests/water_tests.cpp) tests passed. Both ESP32 configurations compiled. All 24 Release CTest targets passed, including 84 Python scenarios. The calculator remains separate from live credit and storage until Watering 4.

### Watering 2 · Dated rain credit

**Deliverable** — Implement the daily balances, configurable retention, memory, cap and oldest-first spending from section 2. Keep this calculation independent of chart storage.

**SIL** — Extend `rain_credit` and `sil_runtime`.

- Verify 10 → 8.5 → 7.225 mm across two midnights. Spend 5 mm on the first day and verify 4.25 mm remains the next morning.
- Exercise 1, 7 and 14 days of memory, shortening and extending the window, multiple contributions, a full cap and partial spending. Expired or spent credit must never return.
- Advance across Stockholm daylight-saving changes, a winter shutdown and a backward clock correction. Apply decay once per elapsed local date.

**Calculation contract.** [DatedRainCredit](lib/PumpoMat/src/DatedRainCredit.h) holds up to 14 unused depths in nanometres relative to the latest processed local date. The [calculation](lib/PumpoMat/src/DatedRainCredit.cpp) uses a daily retention value in thousandths (850 means 85%) and a cap in tenths of a millimetre. Round each date’s remaining credit to the nearest nanometre at each midnight, with ties rounded up. Skipping several dates gives the same result as processing each midnight separately.

Advance to the edit date before changing settings. A lower cap removes excess from the oldest balance first. A higher cap cannot restore discarded credit. Changing retention affects future midnights. Day zero means the clock is unavailable, so additions and spending return zero. A backward clock correction keeps the latest processed date. New contributions on an earlier date are aged to that reference date and discarded if already outside memory.

**Verified locally.** [rain_credit](tests/balance_tests.cpp) and [sil_runtime](tests/sil_tests.cpp) passed, including the 23-hour and 25-hour Stockholm dates and simulated downtime. Both ESP32 configurations compiled. All 24 Release CTest targets passed, including 84 Python scenarios. Live integration and nonvolatile recovery remain in Watering 4.

### Watering 3 · Scheduled dose and debt

**Deliverable** — Use one calculation for the preview and dispatch. Return nominal dose, debt in, credit spent, requested litres, debt out and the reason for a skipped run. Previewing must leave live balances untouched.

**SIL** — Extend `weekly_watering` and `manual_watering`.

- Reproduce worked examples A–C and a dry 15 mm week. Verify that neither manual nor scheduled delivery earns rain credit.
- At 140 m² and a 2 mm minimum, defer 279 L and accept 280 L and 281 L. Also exercise 0 and 4 mm, full rain coverage, compensation off and rain settling prior debt.
- Request 1,140 L against a 1,000 L limit and retain 140 L. Repeat at the limit and verify debt stays at 140 L. Check the timed-mode limit too.

**Calculation contract.** [planDose](lib/PumpoMat/src/ScheduledDose.cpp) returns the [decision and proposed balances](lib/PumpoMat/src/ScheduledDose.h) for one local date. The caller retains the original balances until it accepts the scheduled occurrence. A preview ages only the copy. Manual watering stays outside this calculation.

Keep debt and the rain deduction in microlitres and spend the corresponding depth in nanometres. Compare the remaining demand against the minimum before rounding. Defer the entire positive amount below the threshold. For a limited run carry only the excess over the permitted request. Round a deliverable request to the nearest whole litre, with a 1 L minimum for a positive request. The Home cloud shows available credit to one decimal place in mm.

**Verified locally.** The focused [weekly_watering](tests/weekly_tests.cpp), [manual_watering](tests/manual_tests.cpp) and [virtual_controller](tests/gui_tests.cpp) checks passed. Both ESP32 configurations compiled and all 24 Release CTest targets passed, including 84 Python scenarios. The Home display change is live. Connecting the calculator to scheduled starts remains in Watering 4.

### Watering 4 · Controller integration and restart

**Deliverable** — Switch the live controller from tank-balance credit and fixed subtraction to phases 1–3. Replace the old efficiency and decay controls with retention, memory, cap and minimum dose. Retire the multiplier from settings, calculations and simulator inputs. Preserve unrelated settings and the last occurrence guard. Start the new history, credit and debt empty once. Until the new charts are ready, keep legacy figures out of the new Stats view.

**SIL** — Extend `sil_runtime`, `water_balance`, `weekly_watering` and `statistics_recovery`.

- Load legacy profiles with different efficiency values. Verify identical new calculations, no imported history or credit, no duplicate scheduled start and no second reset on reboot.
- Exercise ordinary and already-full starts, timed and partial pump-outs, and a tank reaching full without pump-out. Only actual automatic discharge earns credit.
- Inject failed saves, power cuts around the scheduled claim, STOP and flow trips. Check that accepted claims settle once, blocked starts leave balances intact and interrupted jobs never restart.
- Verify only a successfully changed or disabled schedule clears debt. Cancelled edits, failed saves and unrelated changes preserve it.

**Implemented locally.** Home and scheduled starts share the dose calculation. Setup exposes daily retention (85%), memory (7 days), cap (30 mm) and minimum dose (2 mm). The automatic discharge is dated when pumping stops. An invalid date skips the measurement. A power cut before the stop is recorded can lose that unfinished discharge.

The ESP32 uses `meters17` and the simulator uses `rain/version=2`. Legacy loads keep the schedule and its guard, areas, calibration and other unrelated settings. The first successful save writes the new format. Separate statistics filenames exclude old weeks without deleting them. The existing charts temporarily show pump-out as the collection estimate.

**Verified locally.** Both ESP32 configurations compiled and all 24 Release CTest targets passed, including 84 Python scenarios. [Pump-out](tests/sil_tests.cpp), [balance](tests/balance_tests.cpp), [schedule](tests/weekly_tests.cpp) and [recovery](tests/stats_verification.cpp) checks cover partial and timed discharge, overnight ageing, legacy settings, failed saves, power cuts and deferred doses. Physical ESP32 verification remains pending.

### Watering 5 · Statistics collection and storage

**Deliverable** — Classify inlet and outlet activity by source. Store sparse daily, weekly and monthly totals, quality flags and event-time depths. Implement YTD and independent clear operations on the simulator and ESP32 storage backends.

**SIL** — Extend `statistics_storage`, `statistics_recovery` and `water_balance`.

- Record 100 L of tap fill, 300 L of automatic discharge and 10 mm of estimated rain at 30 m². Add manual and scheduled jobs. Verify each volume appears only in its intended series. Exclude Test, calibration and unexpected flow.
- Split a run across midnight and a year boundary. Advance beyond 7 days, 52 weeks and 12 months. Check retention, partial periods, winter gaps, YTD reset, idle writes and recovery after interrupted writes.
- Clear charts with live credit and debt, then reboot. Verify the next dose is unchanged. Separately test Clear rain credit and Factory Reset.

**Storage design.** [StatsHistory](lib/PumpoMat/src/Stats.cpp) stores each active local date once, in a sparse Monday-based file. Daily, weekly, monthly and YTD queries share the same atomic source. The seven-day limit applies to daily queries. The underlying records remain available for longer periods. The ring has 54 slots to fit a leap year starting on a Sunday. Older files expire by date and are replaced on activity. No winter maintenance writes are needed.

[Desktop](desktop/StatsFiles.h) and [ESP32](src/Esp32Stats.cpp) read Watering 4 statistics in place until a week is updated. Clear Statistics removes both formats. The scheduled claim stores nominal demand, savings to the nearest mL, closing debt changes and a split for a job spanning midnight. ESP32 uses `meters18` and can still read `meters17`. Clock recovery flags missing coverage without assigning undated water to the new date.

The SIL `stats` query exposes `tap_fill_ml`, `pump_out_ml`, `collected_um`, `demand_ml`, `scheduled_ml`, `manual_ml`, `saved_ml`, `debt_um` and quality flags. Rain depth uses the collection area at discharge. Scheduled demand excludes carried debt. The saved percentage excludes manual watering. Previous-year controls were removed with the shorter retention window. Daily and tap-fill charts follow in Watering 7.

**Verified locally.** Both ESP32 configurations compiled. All 24 Release CTest targets passed, including 84 Python scenarios. [Water balance](tests/water_tests.cpp) verified 100 L inlet, 300 L pump-out and 10 mm estimated rainfall despite a 1 mm credit cap. [Storage](tests/stats_tests.cpp) and [recovery](tests/stats_verification.cpp) cover calendar limits, interrupted writes across New Year, sparse idle periods and clearing history with both debt and credit. As before, power loss during an active job can lose uncommitted flow. A scheduled claim survives with a missing-coverage flag. Physical flash testing remains pending.

### Watering 6 · Setup and next-dose preview

**Deliverable** — Finish the 160 × 128 Setup and Home screens. Explain the next dose using nominal demand, debt, usable rain credit and the expected result. Show when the dose is deferred, fully covered or limited.

**SIL** — Extend `controller`, `virtual_controller` and `network_loopback`.

- Drive the real panel keys through all 21 minimum-dose values and all 14 memory values. Check defaults, bounds, save, cancel and reboot. Verify the efficiency row is gone and neighbouring menu actions still work.
- Compare preview and actual dispatch under identical inputs. Repeated previews must not spend credit or change debt. Change the collection area and confirm only subsequent rain estimates change.

**Implemented locally.** [Setup → Next watering](PHASE-A.md) shows target, debt, expected rain deduction, delivery and carry in litres and mm. Home uses **Covered**, **Deferred** or **Max** when a normal delivery does not apply. The forecast uses the saved schedule. The detail screen allows automatic starts when there are no unsaved settings. The [status API](NETWORK.md) exposes the same calculation.

**Verified locally.** Both ESP32 configurations compiled and all 24 Release CTest targets passed, including 84 Python scenarios. [Controller](tests/controller_tests.cpp) exercised the full dose and memory ranges. [Virtual controller](tests/gui_tests.cpp) verified the four outcomes, save and reboot, and subsequent rain with an edited collection area. [Network loopback](tests/network_tests.cpp) verified repeated reads left Sunday credit intact and the forecast matched Monday dispatch at 602 L. Physical ESP32 testing remains pending.

### Watering 7 · Charts and YTD

**Deliverable** — Build the Tap fill, Rain pump-out and Estimated rain views, the watering summary and YTD totals. Remove previous-year controls. Keep the seven-day chart independent of credit memory.

**SIL** — Extend `virtual_controller` and `statistics_storage`.

- Capture all three series in daily, weekly, monthly and YTD views. Check units, exact values, empty states, incomplete periods and one-period navigation per press.
- With 14-day memory, verify eight-day-old credit remains usable after its daily bar disappears. With one-day memory, yesterday’s bar remains after its credit expires.
- Verify 200 L saved and 300 L scheduled delivery show 40% saved even after 100 L of manual watering. Show a dash when the denominator is zero.

**Implemented locally.** [Stats.](PHASE-A.md) opens on Lawn Water. The right key cycles through estimated rain, watering, tap fill, rain pump-out and YTD. Options selects the period, browsing, latest bar or YTD. The watering chart separates scheduled, manual and saved quantities and offers litres or mm. YTD shows the same three water quantities alongside supply, pump-out and rainfall. Its percentage always uses litres and excludes manual delivery.

**Verified locally.** Both ESP32 configurations compiled and all 24 Release CTest targets passed, including 84 Python scenarios. [Virtual controller](tests/gui_tests.cpp) captured the three periods, YTD, empty screens, unit changes and browsing boundaries. [Statistics storage](tests/stats_tests.cpp) verified independent one-day and 14-day credit memory, seven daily bars and the 40% example with manual watering. Physical ESP32 verification remains pending.

### Watering 8 · End-to-end regression and operator review

**Deliverable** — Exercise the complete watering season in the simulator, reconcile the display with recorded events and update the operator guides. Replace superseded expectations in the older watering and Stats documents.

**SIL** — Add repeatable `python_scenarios` using the script engine and run the full suite, including `wifi_sil`.

- Replay a dry week, rain surplus, deferral, a capped run, manual watering and a restart. Reconcile each scheduled decision with the independent examples in section 3 and the totals in section 4.
- Repeat with lost Wi-Fi, invalid time, a power cut and a storage failure. Verify pump protection, no automatic catch-up and no duplicate entries.
- Review the rendered screens at normal speed and run the acceptance checklist below. Record physical ESP32 checks separately when hardware is available.

**Verified locally.** All 24 Release CTest targets passed, including 93 Python scenarios. The nine [seasonal cases](tests/python/test_watering_season.py) cover a dry 2,100 L week, winter restart, examples A–C, manual watering, the 1,140 L limited dose, missing time, a failed claim write, lost outlet pulses and interrupted power. The accelerated 600 L/min plant allows less than 60 mL of stop overshoot per dose. Each day’s scheduled total must match the actual metered result exactly. [Wi-Fi SIL](tests/wifi_sil_tests.cpp) verifies the offline delivery and unchanged totals after reconnecting.

**Panel review.** At 1×, Home and all five Stats views showed example A with 420.048 L metered, 280 L saved, 40.0% saved YTD and a 700 L next dose. Reviewed the four forecast outcomes and daily, weekly and monthly captures. The earlier phase tests cover the calendar, storage, minimum, expiry and reset cases below.

**Hardware follow-up.** The controller, network check and Stats flash bench compiled. When hardware is available, verify flow and stopping tolerance on the real installation, inspect the TFT and perform the [isolated flash checks](STATS-PLAN.md#stats-7-verification).

### Watering 9 · Lawn Water

**Goal.** Compare the water reaching the lawn with the weekly plan. This chart is observational. It never changes credit, carried debt, pump commands or the schedule. The estimate assumes uniform application and uses pump-out as a proxy for rainfall. It cannot measure soil moisture or runoff.

Open **Stats.** from Home to go directly to **Lawn Water**. Use **Options → Period** to select daily, weekly or monthly bars. The selected bar shows the following components in mm, regardless of the Watering chart’s units.

| Colour | Label | Example for a 30 m² collector and 100 m² lawn |
| --- | --- | --- |
| Blue | Rain | 180 L discharged ÷ 30 m² = 6 mm estimated rainfall |
| Green | Pump | 180 L discharged ÷ 100 m² = 1.8 mm irrigation |
| Orange | Auto | 720 L delivered on schedule ÷ 100 m² = 7.2 mm |
| Purple | Hand | 100 L delivered manually ÷ 100 m² = 1 mm |

**Example result.** The lawn received approximately 16 mm, or 107% of a 15 mm weekly target. Tap fill, saved water, nominal demand and deferred doses add nothing. The same 180 L discharge provides evidence of rainfall and applies collected water once.

**Weekly reference.** The dashed white line and percentage use the current saved weekly target, including when browsing earlier weeks or when scheduling is off. A litre target is converted using the current lawn area. A partial week is compared with the full goal. Known gaps suppress its percentage. Daily and monthly views omit the weekly comparison.

**Four-week average.** Average the four completed Monday–Sunday totals ending with the selected week, or the previous week when viewing this week. Show a dash when any of the four weeks falls outside the 52-week view, has no recorded activity or has known missing coverage. Sparse logs cannot establish that every hour was monitored.

**Storage.** Preserve the pump-out depth over the lawn at the time of each discharge. A spare bit in the stored estimate mask identifies the new depth without additional writes or larger files. Older pages hold only the collector depth for this channel. Reconstruct their lawn application using recorded litres and the current lawn area. An additional discharge on the same date fixes that approximation in the updated record.

**SIL.** [Storage tests](tests/stats_tests.cpp) cover legacy records, changing areas, the 16 mm example, weekly browsing, missing weeks and the average. [Panel tests](tests/gui_tests.cpp) check the four colours, all periods, return from YTD and read-only navigation. [Storm scenarios](tests/python/test_stats.py) check measured discharge with a zero credit cap.

**Verified locally.** All 24 Release CTest targets passed, including 95 Python scenarios. The [weekly litre target test](tests/python/test_watering_season.py) delivered 420 L over 140 m² for five weeks. The panel showed 3 mm, a 1.5 mm target, 200% and a four-week average of 3 mm. Reviewed all three chart periods. The controller, network check and flash bench compiled. Physical verification remains pending.

## 8. Acceptance checklist

| Scenario | Expected result |
| --- | --- |
| Three dry 5 mm doses | 15 mm delivered, zero savings and zero debt |
| 300 L automatic pump-out, including the first full-tank start | 10 mm estimated natural rain plus about 2.14 mm pumped depth. Only 300 L physically discharged. |
| Examples A–C | Reproduce each calculation within the agreed litre rounding tolerance |
| Cap, partial use and expiry | Excess stays in history. Oldest credit is spent first. Used credit never reappears. |
| Just below, exactly at and above minimum | Defer only the positive amount strictly below the minimum |
| New rain after a deferral | Credit can settle debt. Debt is never counted twice or reported as saved before it is covered. |
| STOP, fault, failed save or reboot | Preserve interlocks and occurrence protection. Record partial delivery once. No automatic catch-up. |
| Midnight, DST, winter shutdown and clock rollback | No double decay, fake activity, duplicate watering or duplicate credit |
| Memory of 1, 7 and 14 days | Expire at the chosen midnight. With 14 days selected, eight-day-old credit remains usable after its daily bar disappears. |
| 1,140 L demand with Max/run of 1,000 L | Request 1,000 L and retain 140 L. Changing or disabling the schedule clears debt. |
| Manual watering | Record delivery independently. Credit, debt and savings percentage stay unchanged. |
| 100 L tap refill and 300 L pump-out at Ac = 30 m² | Show 100 L tap fill, 300 L pump-out and 10 mm estimated rain across the applicable periods. |
| Calendar boundaries | Retain 7 daily, 52 weekly and 12 monthly periods. YTD resets on 1 January. No previous-year comparison. |
| Fresh start and clearing | Start empty once, preserve the schedule guard and restore new data after reboot. Clearing charts cannot alter the next dose. |
| Lawn Water | Four sources total 16 mm and 107% of 15 mm. Ignore saved water and omit the average across gaps. |
