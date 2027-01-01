# PumpoMat · Watering statistics

[Operator controls](PHASE-A.md) · [Watering calculations](WATERING-PLAN.md) · [Run the tests](TEST-ENGINE.md#stats-regression-scenarios)

## Reading the panel

Open **Stats.** from Home. The right key cycles through the following views. **Options** changes the period or selects a bar to browse. Each Older or Newer press moves one period. Choose **Latest** to return to the current bar.

| View | What it measures |
| --- | --- |
| Lawn Water | Estimated rain plus pump-out, scheduled and manual irrigation in mm. Weekly bars include the current target, percentage and four-week average. |
| Estimated rain | Pump-out litres divided by effective collection area in m² |
| Watering | Scheduled and manual delivery plus the amount saved by rain, in litres or mm |
| Tap fill | Inlet litres, including automatic refills |
| Rain pump-out | Litres discharged by automatic rain pump-out |
| YTD | Totals from 1 January and the fraction of scheduled watering saved |

For example, 280 L saved and 420 L delivered on schedule give **40% saved**. Manual delivery leaves the percentage unchanged. With no savings or scheduled delivery the percentage is unavailable. Deferred water counts as debt until a later decision. A subsequent rain deduction can settle that debt.

Only the natural-rain estimate appears on the rain chart. Credit also includes the depth the pump applied to the lawn. A full tank at startup or mixed inlet water can bias the estimate. Timed measurements are estimates. Changing an area affects subsequent measurements. New records preserve event-time depths. [Watering 9](WATERING-PLAN.md#watering-9--lawn-water) estimates older pump-out irrigation from the current lawn area.

## Calendar and storage

- The current period is included in the seven local dates, 52 Monday-based weeks and 12 calendar months. YTD starts again on 1 January. The seven daily bars are independent of the 1–14 day credit memory.
- [StatsHistory](lib/PumpoMat/src/Stats.cpp) stores active dates in 54 rotating week files, enough to span a leap year starting on Sunday. Each file can hold tap fill, pump-out, estimated rain, demand, scheduled delivery, manual delivery and savings. An inactive winter needs no filler writes.
- On ESP32, [LittleFS](src/Esp32Stats.cpp) uses `/stats/pm3-week-*.bin`. A completed replacement preserves the independent schedule claim. A power cut can lose flow still in progress. A claim prevents replay and missing coverage can appear as **Gaps**.
- The initial transition from the old statistics model starts fresh. **Setup → System → Clear Statistics** erases charts after confirmation and keeps live rain credit, debt and the occurrence guard. Factory Reset keeps history.

### Stats 7 verification

The [storage tests](tests/stats_tests.cpp) check periods, sparse writes and recovery. The [write budget test](tests/stats_verification.cpp) measures one 24-byte replacement for a clean 4,500-pulse manual job. In this test both the schedule and weather are off. Idle time, reboot, clock jumps and chart reads add no replacements. With either enabled, [ET₀ 7](ET0-PLAN.md) stores a dated reference even on dry days and fills missing ET₀ when observations arrive. These counts exclude settings and filesystem overhead.

Run [statistics scenarios](tests/python/test_stats.py) for the live panel and persistence, then [Watering 8](tests/python/test_watering_season.py) for the season and fault cases. The [virtual controller tests](tests/gui_tests.cpp) capture the native 160 × 128 screens under `build/desktop`.

**Physical bench verification remains open.** The separate [bench program](src/StatsBench.cpp) builds with `pio run -e stats_flash_check`. The default build still targets the controller. The bench build uses the [same LittleFS adapter](src/Esp32Stats.cpp) with separate `bench3-week-*` files and no controller logic. Use an isolated spare ESP32 with the same partition layout and no connected actuators. Uploading replaces the running firmware. The bench can initialise a verified blank data partition on the first write and leaves test files on disk.

1. On the spare board, open the serial monitor at 115200 baud. Send `r` for a read-only scan. Expect zero days on blank flash. On a separate nonempty invalid filesystem image, expect a read failure and verify that the partition remains unchanged.
2. Send `w` to populate missing days. On a clean run expect 378 verified days, 54 weeks of seven active dates. Record the reported maximum update latency and total, used and free bytes. Reboot and send `r` to verify persistence. A second complete pass should need no updates.
3. During a fresh fill after initialisation, interrupt power during week updates. Restore power and send `r`. Check for a contiguous prefix with valid checksums and values, then send `w` to resume. Record any gap, invalid file, mount failure or failure to reach all 378 days. Retain the serial log and board details with the measurement results.
