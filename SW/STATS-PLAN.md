# Sprinkl statistics

[Software](README.md) · [SIL roadmap](SIL-PLAN.md) · [Rain credit](PHASE-A.md) · [Meter calibration](PHASE-B.md)

The goal is to answer three questions on the 160 × 128 display. How much did we water? How much scheduled watering did rain replace? How much rain reached the collector?

## What counts

| Daily quantity | Source and accounting rule | Depth conversion |
| --- | --- | --- |
| Manual watering | Actual delivery including partial and interrupted jobs | Watering area |
| Scheduled watering | Actual delivery after credit, including partial jobs | Watering area |
| Saved watering | Credit deducted from the nominal dose at an eligible scheduled occurrence. Include fully rain-covered doses. Exclude unused, expired and refunded credit. | Watering area |
| Rain pump-out | Water discharged during automatic rain-triggered emptying only | Collection area |
| Estimated rain collected | Tank balance estimate at a confirmed rain fill, before credit efficiency, cap or decay | Collection area |

Exclude hardware Test, calibration and refill supply volume from irrigation totals. Mark timed flow as estimated. Manual and scheduled delivery remain separate in storage so a future breakdown is possible. Store litres and depth equivalents at the event’s area settings. One litre per square metre is one millimetre.

Pump-out can include water already in the tank. The balance estimate can miss partial fills and overflow. Never add those two rain series together. Any later Open-Meteo comparison needs comparable periods, collection efficiency and known coverage.

## Screens and comparisons

Replace **Test** on Home with **Stats.** Move **Test** into **Setup** after **Calib. FlowMet./Timing** and **Wi-Fi**. Retain the three physical keys with on-screen action labels.

* **Watering + savings** stacks delivered manual and scheduled watering in blue with the credit spent in green. A fully credited dose contributes only green. Use a distinct outline for the comparison period.
* **Rain collection** switches between estimated collection and automatic pump-out. Keep the two sources clearly labelled.
* Select litres or mm, weekly or monthly, and current, previous or both periods. Start with eight weeks or six months per screen, scroll the selected bar and show its exact values. Mark partial periods and missing coverage.
* **Year to date** runs from 1 January through the controller’s local today. Show delivered and saved totals and the percentage of irrigation avoided by rain. Use 100 × saved litres / (manual + scheduled + saved litres), independent of display units. Show a dash for a zero denominator. This describes irrigation demand, not metered mains consumption.

For example, a 1,400 L schedule with 560 L credit and 840 L delivered shows 40% saved. With another 160 L of manual watering the combined figure is 560 / 1,560 = 35.9%.

## Calendar and storage

Retain the current Monday–Sunday week and 103 preceding calendar weeks. Compare a week with the week 52 weeks earlier and a month with the same calendar month one year earlier. Use local civil day numbers from the existing schedule, independent of DST day length. Never compress winter gaps or fabricate zero-use records when the controller is off. An empty date means no recorded activity, not proof the system was online. Clip charts at the retained boundary and flag incomplete comparisons. Refuse undated activity until the clock is valid.

### Stats 1 storage contract

* [Stats.h](lib/PumpoMat/src/Stats.h) exposes one additive update per accounted event, an inclusive date-range query and calendar week, month and year queries. The current period ends at today. A request crossing the retention boundary returns `Invalid` so the caller can explicitly trim and label it. A backward clock jump cannot replace a newer week in the same slot.
* A ring of 104 slots indexes Monday-based weeks. An absolute week identifier prevents old data from reappearing after the ring wraps. Expired contents are ignored and replaced on the next active use of that slot. No rollover task, daily heartbeat or per-pulse writes.
* Each versioned little-endian file carries a week identifier, active-day bitmap and CRC-32. Each active day has a quantity mask, an estimate mask and only the nonzero pairs of unsigned 32-bit millilitres and micrometres. Round depth to the nearest micrometre per update, sum with 64-bit counters, reject overflow and never silently reset unreadable data.
* ESP32 uses LittleFS on the existing 1,408 KiB data partition labelled `spiffs`. The 20 KiB NVS partition remains dedicated to existing settings and other users. Only a verified erased partition can be initialised on first write. Never auto-format an unreadable nonempty partition. Write to a temporary file before replacing a week.
* The Windows GUI uses atomic files under its settings directory. Headless SIL keeps separate, copyable storage for each session, including named NVM snapshots. A power cycle retains committed history. A fresh session starts empty. Stats 1 left settings and alerts unchanged. Stats 2 extends only the settings record for claim recovery.

### Stats 2 accounting

* The controller records a job once when it stops, using its final delivered mL and the local completion date. A confirmed rain fill records the tank balance before credit conversion. Automatic drainage uses the outlet volume accumulated from pump start through the stop sample, including early stops. Hardware Test, calibration and refill commands do not count as watering.
* Savings belong to the day of the scheduled claim. A fully covered dose counts immediately. For a partially covered dose, the controller waits until the job ends to write history. Failed claims and refunded starts contribute nothing. A reboot after a successful claim retains the deduction and never resumes the job.
* ESP32 settings **meters16** (since **meters15**) and Windows **firmware.ini** persist a sequence, completion day and timing flag alongside the existing occurrence and credit. Older records migrate with sequence zero and do not generate historical events. Savings and delivery have consecutive receipt numbers. The latest receipt is stored atomically with the totals in each affected week. Replaying the latest saved occurrence after a restart skips receipts already included.
* Flash writes wait for inactive outputs, jobs and calibration. Up to eight events wait in RAM. Storage I/O errors raise the save alert and retry after 30 seconds. A full queue drops the newest event and logs the loss. An abrupt power cut can lose uncommitted manual, rain and in-progress delivery measurements. Recovery is limited to the last saved occurrence and committed weeks. There are no per-pulse checkpoints.
* **Setup → Clear Statistics → Open** requires a separate centre **Clear** press. It removes only the statistics files and pending statistics events. A reserved finish-day value (`UINT32_MAX`) prevents the last scheduled claim from repopulating an erased week on startup. The claim sequence and last occurrence still prevent duplicate watering. The next scheduled claim replaces the marker. A failed marker save leaves the files intact. File removal is per week, so retry an interrupted clear.
* Factory reset and resetting the simulator schedule preserve committed weeks and the receipt counter. A deliberately repeated schedule counts as a new claim. Clock corrections leave earlier entries in place. Undated events are skipped, and an older date cannot overwrite a newer week sharing the same slot.

### Stats 4 watering display

* Use **Stats.** on Home to open the latest eight ISO weeks. Blue is manual plus scheduled delivery. Green is spent credit. Each bar shares the same scale, with a one-pixel minimum for each nonzero segment. The white underline selects a week. The two values above the chart give the exact stored litres for that week. A tilde marks estimated delivery.
* Open **Options → Browse history** to inspect a week. A dash marks a week with no recorded activity. A rain-only week can have zero watering and zero savings. **Partial** marks an incomplete week. The ISO year follows the Thursday of each week, including weeks spanning New Year.
* **YTD** shows calendar-year delivery, applied savings and the saved share through today, independent of the selected week. **Chart** returns to the selection. **Rain** opens the selected week's collection and pump-out totals, with **Water** returning to the chart. The left key on the chart returns Home.
* The eight bars are cached in RAM. Moving the selection on the chart requires no storage access. Annual totals are read on demand. A clock change to another date or a committed event refreshes the displayed data. Missing time and unreadable history have distinct messages.

### Stats 5 rain display

* From **YTD**, choose **Rain** for estimated tank collection in cyan, then **Pump-out** for automatic discharge in amber. **Water** returns to the watering chart. **Browse history** and **Jump to latest** work on both charts and the selected week stays in focus when switching.
* Both charts use a common scale in the selected unit based on the largest single weekly value across the two series. A dash marks an inactive week. A week with recorded activity and zero volume in the selected series shows zero. Never sum collection and discharge.
* The selected week shows litres and equivalent mm to the stored precision. Depth is the sum of event depths using the collection area in effect at each event. This preserves historical values when the area changes. The discharge depth is a volume equivalent and may include water already in the tank.
* Collection is always an estimate. A tilde also marks a pump-out total containing any timed flow. A positive pump-out total based entirely on pulses is labelled **Metered**. Selecting a different week or switching between the two rain charts uses cached data and makes no storage writes.

### Stats 6 history controls

* From a chart choose **Options**. **Next** moves down. **Change** cycles Period (weekly or monthly), Units (litres or mm), and Compare (current, previous or both). **Done** returns to the chart. These choices last for the controller session and do not write settings. Changing period opens the latest window.
* **Browse history** uses the left and right keys for older and newer values. Each press selects one bar, even if held. **Done** returns to chart controls. Crossing an edge loads another window. **Jump to latest** restores the newest selection.
* Each window shows eight ISO weeks or six calendar months. Previous means exactly 52 weeks earlier or the same month one calendar year earlier. In Both mode each outlined earlier bar is on the left and the solid main bar on the right. Browse selects each separately and the labels follow the selected series, including its actual ISO year and week.
* A short amber line and **Partial** flag a period clipped to today or the 104-week retention boundary. An amber cross marks an unavailable comparison outside the retained range. A dash means no recorded activity. A partial current period can appear alongside a full earlier one.
* Values use the stored mL or micrometres, including historical changes in watering and collection areas. Rain shows both units with the chart unit first. YTD always uses the current calendar year and computes the percentage from litres.

### Storage budget and verification

The encoded size is 13 bytes per active week plus 2 bytes per active day and 8 bytes per nonzero quantity on that day. A week with one manual watering occupies 23 bytes. A week with schedule receipts adds four bytes (version 2). Version 1 remains readable. A fully populated week with a receipt occupies 311 bytes. The maximum retained payload is 32,344 bytes before filesystem metadata, block allocation and temporary writes. No yearly totals are persisted separately.

[Native storage tests](tests/stats_tests.cpp) exercise the shared format and [Windows file adapter](desktop/StatsFiles.h). The [ESP32 adapter](src/Esp32Stats.cpp) needs separate on-device checks for blank media, mount failures, interrupted replacement, free space and write latency. A firmware build does not verify physical flash behaviour.

### Stats 7 verification

Run the release suite from **SW** with `.\build.ps1 -Release -CloseSimulator -Gui`. The local checks use temporary directories or in-memory images. They do not populate the interactive simulator with sample data.

| Check | Expected evidence |
| --- | --- |
| [Storage and calendar](tests/stats_tests.cpp) | Validate CRC, overflow, all 104 slots, stale dates, ISO week 53, leap day, clipped periods and historical area changes. Simulate manual watering, a storm, timed delivery, failed claims and interrupted runs. |
| [Recovery and write counts](tests/stats_verification.cpp) | Fail just before or just after each of two Windows file commits. Cut simulated power before retry, boot twice and reopen the files. A partially delivered dose retains exactly 70 L saved and 2 L delivered. Power loss during pumping retains the claim alone. |
| Schedule and time correction | Revisiting a claimed minute does not spend twice. An explicit simulator schedule reset allows a fresh claim. If a clock jump crosses another scheduled start during an active job, queue the skipped date separately until the original job has been accounted. |
| [Panel and persistence](tests/gui_tests.cpp) | Drive a 10 L manual job and a 140 L fully credited occurrence through the controller, cycle both supplies, then check the Windows files, chart colours and 93.3% YTD saving. Inspect `build/desktop/stats-recovery.png` and `stats-recovery-ytd.png`. Factory reset must preserve committed weeks and receipt sequence. |

**Write budget.** The probe counts successful logical file replacements and encoded bytes. In a fresh week, 4,500 pulses for a 10 L job produce one 23-byte replacement. A partially credited scheduled job on one date produces two replacements (27 + 35 bytes). Idle operation, boot of an already accounted occurrence, scrolling and season changes require zero additional replacements. These figures exclude settings, filesystem metadata, garbage collection and erase-block wear. They cannot establish physical flash lifetime.

**Physical bench verification remains open.** The separate [bench program](src/StatsBench.cpp) builds with `pio run -e stats_flash_check`. The default build still targets the controller. The bench build uses the [same LittleFS adapter](src/Esp32Stats.cpp) with separate `bench-week-*` files and no controller logic. Use an isolated spare ESP32 with the same partition layout and no connected actuators. Uploading replaces the running firmware. The bench can initialise a verified blank data partition on the first write and leaves test files on disk.

1. On the spare board, open the serial monitor at 115200 baud. Send `r` for a read-only scan. Expect zero days on blank flash. On a separate nonempty invalid filesystem image, expect a read failure and verify that the partition remains unchanged.
2. Send `w` to populate missing days. On a clean run expect 728 verified days, 104 weeks of 311 bytes each. Record the reported maximum update latency and total, used and free bytes. Reboot and send `r` to verify persistence. A second complete pass should need no updates.
3. During a fresh fill after initialisation, interrupt power during week updates. Restore power and send `r`. Check for a contiguous prefix with valid checksums and values, then send `w` to resume. Record any gap, invalid file, mount failure or failure to reach all 728 days. Retain the serial log and board details with the measurement results.

### Stats 7.1 Test Runner

The [20 Python scenarios](tests/python/test_stats.py) run against the real headless application and tank model. Select **test_stats.py** in the graphical Test Runner or follow the [command-line guide](TEST-ENGINE.md#stats-regression-scenarios). Each scenario has a precondition, actions and expected results. The report embeds the final TFT frame and numerical checks. Tests use actual jobs and clock changes to populate history.

Coverage includes manual and partial delivery, diagnostic and calibration exclusions, timed and metered refills, full and partial credits, interrupted claims, power cuts, clock jumps, rainfall, pump-out, named storage, retention, calendar boundaries, unit and comparison controls, YTD savings, and read-only queries. The lower-level native tests continue to inject commit failures and exercise the file format. GitHub Actions runs the Python cases as part of the full suite and lists Stats as a subset of the Python total.

## Implementation sequence

| Stage | Deliverable and acceptance check |
| --- | --- |
| 1 · Storage | Implemented. Sparse daily quantities, calendar totals, historical depths, savings percentage and storage adapters. |
| 2 · Accounting | Implemented. Job, credit and rain events, dated accounting, restart recovery and storage retries. No screen changes yet. |
| 3 · Navigation | Implemented. Home opens a read-only weekly summary with the right key. The left key returns Home. Automatic schedules and rain pump-out remain eligible. Setup row 5 opens Test. |
| 4 · Watering | Implemented. Eight stacked weekly bars, selected-week litres and calendar YTD savings. Tests include interrupted jobs, full credit, inactive weeks and ISO year boundaries. |
| 5 · Rain | Implemented. Separate weekly charts, shared litre scale, historical collection-area depth and estimate labels. Tests cover gaps, mixed timing and metering, and area changes. |
| 6 · History | Implemented. Weekly and monthly scrolling, unit selection, comparisons, partial periods and retention limits. Tests include leap years, ISO week 53 and inactive seasons. |
| 7 · Verification | Automated recovery, display, clock and write-budget checks implemented. Physical LittleFS measurements and power cuts pending on a spare ESP32. |
| 7.1 · SIL regression | Implemented. 20 Stats scenarios with numerical checks, captured displays, Windows Test Runner and HTML report integration. |
| 8 · Optional dashboard | Reuse the same totals in the local browser. Weather comparison remains separate future work. |
