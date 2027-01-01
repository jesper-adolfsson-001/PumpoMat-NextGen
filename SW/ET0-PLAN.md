# PumpoMat · Evapotranspiration and weekly watering

[Watering and statistics](WATERING-PLAN.md) · [Rain forecast](OPEN-METEO-PLAN.md) · [Local time](NETWORK.md#time-zone) · [SIL](SIL.md)

**Goal** — Offer a weather-adjusted weekly lawn target without changing the meaning of rain credit, forecast deferral or manual watering. Manual remains the default. The scheduler accepts simulated and live data. Choose the target mode on the controller or in the simulator browser.

**ET₀ 1–2 verified locally.** All 33 Release CTest groups passed, including `et0_target`, `sil_runtime`, `virtual_controller` and 123 Python scenarios. The full Edge suite passed. Both ESP32 profiles compiled with 768 additional firmware bytes each and unchanged static RAM. The old record prefix was tested in SIL. Physical NVS migration remains unverified. ET₀ does not yet fetch data or change watering.

## What changes for the operator

Choose **Schedule → Weekly watering → Target mode**. Show the same choices on the controller and in the simulator web app. Keep the existing days, local start time, minimum delivery and maximum per run.

| Setting | Initial value | Behaviour |
| --- | --- | --- |
| Target mode | Manual | Automatic ET₀ requires a target in mm, enabled Open-Meteo and valid coordinates. |
| Lawn factor | 80% | 50–120% in steps of 5%. A tuning choice to evaluate over a season. |
| Maximum calculated weekly target | 35.0 mm | 0.1–999.9 mm in the existing depth format. Validate against the installation's run limits before enabling. |
| Fallback target | Existing weekly target | Reuse the saved manual value. Switching modes preserves it. Show it explicitly in Automatic mode. |

On the TFT, open **Setup → Watering → Weekly watering**. Use **Next** past Rain credit to reach Target mode. In Automatic, edit Lawn factor and ET0 max/wk before Save setup. The footer shows the seven-day total or **Fallback**, the effective target, and the base dose when the clock and schedule are active. **CAP** indicates that the maximum reduced demand.

In the simulator browser, use **Schedule → Weekly watering**. The saved reading tracks the active controller. **Review changes** previews the draft, including the next base dose before rain and debt. Initial activation can show fallback until a complete week arrives. A new observation does not change a running dose.

To replay the example, save a location with Open-Meteo on, select mm, set a 15 mm fallback, 80% factor and 20 mm maximum with three watering days. In **Weather forecast**, select the simulated source and **Force online**. Enter `2.1,2.7,3.2,4.1,3.8,3.5,2.6` under **Daily ET₀ (mm)** and apply. Expect 22.00 mm of ET₀ and a 17.6 mm target. The dates are fixed at application, ending yesterday in controller time. Clear the field and apply for fallback, or enter seven zeros for a genuine zero target. Refreshing alone preserves the dates.

**ET₀ 6 verified locally.** All 33 Release test groups passed, including 155 Python scenarios. Virtual keys exercised factor, cap and saving. Qt checked invalid inputs, a complete replay and fallback. Edge checked 320 px layout, blocked combinations, cancellation, conflicts, reloading, capped demand, timed fallback and switching to Manual. Both ESP32 profiles and the flash benchmark compiled. The controller image uses 1,246,816 bytes (73.17%) with 55,332 bytes of static RAM. These checks used simulated weather and did not run on a physical controller.

## Settings and storage

**ET₀ 2** stores the mode, lawn factor and maximum alongside the existing weekly target. This saved target serves as the fallback. The weekly editor changes the policy and schedule in one save.

- The Windows simulator uses the `et0` group in `firmware.ini` with `version=1`, `mode` (0 Manual, 1 Automatic), `factorPercent` and `maximum10`. Reject out-of-range numbers before converting them to compact fields.
- ESP32 saves a 352-byte `meters21` record. The 344-byte `meters20` prefix retains its original offsets. Older records start in Manual with 80% and 35.0 mm. There is no migration write on boot. The next successful settings write includes the extension.
- Invalid ET₀ data returns to Manual defaults independently of the saved weekly schedule. A failed save leaves live settings, debt and schedule revision unchanged. Factory reset restores the defaults and retains statistics.
- Changing an active ET₀ target policy clears debt like a schedule edit. Disabling weather returns to Manual and preserves debt. Changing to litres follows the normal schedule-edit rule.
- For a 140 m² lawn, three watering days and 1,000 L per run, the largest compatible calculated target is **21.4 mm**. The 35.0 mm initial maximum is inactive in Manual. Choose a compatible maximum before enabling Automatic. The timed pump limit can reduce the permissible maximum further.

## Daily replay in SIL

**ET₀ 3 verified locally.** All 33 Release CTest groups passed, including 129 Python scenarios with six new ET₀ cases. The Edge suite passed. Both firmware profiles and the statistics bench compiled. Flash and static RAM remained unchanged from ET₀ 2.

**ET₀ 3** adds a dated [simulator source](targets/sil/VirtualForecast.cpp) and [Python scenarios](tests/python/test_et0.py). In PumpoMat.exe, open **Test Runner** and select **test_et0.py**. The test engine reports the weekly target and exercises scheduled watering without live weather requests.

Example using the Python `sil` fixture with a 100 m² lawn and three watering days:

```python
from datetime import datetime, timedelta, timezone

now = datetime(2024, 3, 1, 12, tzinfo=timezone.utc)
sil.reset(clock=now, zone="UTC", settings={
    "forecast_enabled": True, "et0_automatic": True,
    "water_area10": 1000, "run_limit_l": 1500,
})
values = [2.1, 2.7, 3.2, 4.1, 3.8, 3.5, 2.6]
sil.et0([(now.date() - timedelta(days=7-i), mm) for i, mm in enumerate(values)])
sil.boot()
weather = sil.advance(0.2).weather
assert weather.et0Source == "calculated"
assert weather.et0Total100 == 2200 and weather.et0Target10 == 176
```

The timeline uses fixed local dates. A new timeline cancels the previous response and increments the source revision. An incomplete week falls back to the saved target. A complete week remains usable offline through the current date. Crossing midnight, changing the clock backwards, losing the clock, changing the weather configuration or rebooting invalidates outstanding work and cached data. A simulated power cut retains the external fixture. A fresh session reset removes it.

## Scheduled watering

**ET₀ 4 verified locally.** All 33 Release CTest groups passed, including 141 Python scenarios with 18 ET₀ cases. The full Edge suite passed. Both ESP32 profiles and the statistics bench compiled. Compared with ET₀ 3, the default image grew by 336 bytes and the network check by 352 bytes. Static RAM increased by 56 bytes per profile.

**ET₀ 4** uses [planDose](lib/PumpoMat/src/ScheduledDose.cpp) for the preview and the recorded start. The preview uses the latest seven completed days as of today, including when the next watering day lies in the future. It cannot know future losses. Dispatch recalculates at the scheduled minute. A refresh can change the preview until then. A claimed job keeps its original volume.

An unavailable week selects the saved fallback. A valid zero share with no debt records **No demand** and preserves the date guard through restart. It records no rain savings and does not run the pump. With outstanding debt the usual credit, minimum and run-limit rules still apply. Scheduled demand statistics record the adjusted nominal litres before debt and credit. Actual delivery and rain savings remain separate.

To reproduce the 587 L Monday preview in SIL, set the [example clock](#daily-replay-in-sil) to Monday 2025-01-06 at 04:59 UTC and add `"weekly_enabled": True` to the settings. Inspect `sil.status().firmware.nextNominalLitres`, then advance past 05:00 and inspect `sil.nvm().last.nominal_l`.

## Live Open-Meteo retrieval

**ET₀ 5** adds a separate HTTPS request for hourly `et0_fao_evapotranspiration`. The [Open-Meteo API](https://open-meteo.com/en/docs) describes hourly ET₀ as the depth over the preceding hour. The client requests UTC timestamps because a fixed offset across the response cannot represent both sides of a daylight-saving transition.

- [Et0Window](lib/PumpoMat/src/Et0.cpp) converts eight controller-local midnights to UTC. The request uses `timezone=GMT`, `timeformat=unixtime` and explicit first and last hourly endpoints. A normal week has 168 hours. Stockholm spring and autumn transitions give 167 and 169 respectively. An unresolvable midnight selects the saved fallback.
- The [shared parser](lib/PumpoMat/src/ForecastJson.cpp) requires the expected hourly timestamps in order, UTC, mm, matching array lengths, valid coordinate ranges and finite nonnegative depths. It splits a boundary hour proportionally for fractional offsets and rounds each local day once. A partial response cannot replace a complete week.
- The [refresh controller](lib/PumpoMat/src/ForecastRefresh.cpp) waits for a valid clock, enabled Open-Meteo, a resolved controller zone and the live source. Windows requires existing live consent. Rain takes priority on the single transport. Each reply must match its request ticket. Failed ET₀ requests retry after five minutes and leave rain data intact. A failed rain request can still be followed by a successful ET₀ request.
- Cache one accepted week through the current local date. Recheck after midnight, a source or weather settings change, a clock correction backwards or a reboot. The first scheduled start after a cold boot can use the saved fallback if retrieval is still pending. A later response cannot change that run.

### Resource and verification notes

**ET₀ 5 verified locally.** All 33 Release CTest groups passed, including 155 Python scenarios with 14 new HTTP fixture cases. The Edge suite and live Berlin check passed. Both ESP32 firmware profiles and the statistics bench compiled. Physical board validation remains open.

The [Windows adapter](desktop/OpenMeteo.cpp) and [ESP32 worker](src/EspForecast.cpp) limit the ET₀ body to 8,192 bytes. The synthetic 167–169 hour fixtures measure 3,023–3,057 bytes. The parser allows at most 176 hours and allocates a separate bounded JSON arena after ESP32 TLS cleanup. Compared with phase 4, firmware grew by 3,888 bytes on watercontroller and 3,952 bytes on network_check. Both use 216 additional static RAM bytes. Queue allocations, peak heap and task stack margins still need physical measurement.

The [offline HTTP scenarios](tests/python/test_open_meteo.py) use only loopback. The separate opt-in `build/Release/network_tests.exe -platform offscreen --live-weather` check fetched rain and seven completed local dates using a temporary Berlin example profile. CI does not contact Open-Meteo.

## Calculation

Open-Meteo's [reference evapotranspiration](https://open-meteo.com/en/docs) field is `et0_fao_evapotranspiration`. It estimates water lost by well-watered reference grass in mm. It assumes water is available and cannot measure the lawn's soil moisture.

1. For controller-local date D, use exactly D−7 through D−1, oldest first. Recalculate daily. Exclude today and future days. This rolling estimate smooths extremes and will lag sudden changes in weather.
2. Sum the seven daily values in hundredths of a millimetre. Multiply by the factor, round once to the nearest 0.1 mm (half up) and apply the configured maximum. Never replace the saved manual target with this result.
3. Use the existing weekly split across selected days. Only the new nominal dose changes. Apply old debt, dated rain credit, forecast deferral, minimum delivery and run limits in the existing [dose calculation](lib/PumpoMat/src/ScheduledDose.cpp). A forecast cannot defer old debt again.
4. Count rain once, through the existing credit path. Keep credit ageing unchanged initially. ET₀ does not create credit, change delivered water, count as savings or affect Water now. Assess ageing and lawn factor together against season data.

**Example** — 2.10 + 2.70 + 3.20 + 4.10 + 3.80 + 3.50 + 2.60 = 22.00 mm. At 80% the target is **17.6 mm**. For 100 m² this is 1,760 L. With Monday, Wednesday and Friday selected, the existing split gives 587, 587 and 586 L if the target stays constant. Each scheduled run uses its latest target. The maximum caps the calculated weekly rate, not cumulative delivery across a moving week or repayment of earlier debt.

## Data and fallback rules

- Accept seven consecutive, complete local dates from the current source, location and time zone. A valid zero is different from an absent sample. Reject missing, duplicated, stale, unordered, negative, non-finite, overflowing or wrong-unit input before using it. In the shared model day zero marks missing data.
- Keep a bounded, volatile snapshot. A matching complete week remains usable through the current local date. Re-fetch after midnight or restart. Discard mismatched responses after an edit, source switch or clock correction. If no matching week exists at dispatch, use the saved fallback without blocking watering. Do not reuse the six-hour rain forecast freshness rule for completed days.
- Serialize the separate ET₀ request with rain requests. Do not assume UTC or the forecast location matches a manual controller zone. Preserve existing live-location consent, avoid logging coordinates and keep ET₀ failures independent of valid rain data.
- Validate both fallback and maximum against the configured schedule, including timed pump constraints. Require fallback ≤ maximum when enabling Automatic. Switching to litres or disabling Open-Meteo returns to Manual with a visible explanation. A failed refresh does not change saved mode.
- A valid zero or tiny calculated target must not disable the schedule, create a minimum artificial dose or erase debt. Let scheduled days settle existing debt even with zero new demand. Apply ordinary schedule-edit rules to deliberate target settings changes. A daily recalculation is never a schedule edit.

## ET₀ 7 · Comparing Lawn Water and year to date

**Stats → Lawn Water** compares three quantities in millimetres. Select a day, week or month, or open **YTD** to see the same comparison since January 1.

| Reading | Meaning |
| --- | --- |
| Lawn water | Estimated direct rain plus rain pump-out, scheduled watering and Water now. The stacked bars retain the four sources. |
| Fixed target, left amber mark | The manual weekly setting spread evenly across seven dates. Litres use the lawn area saved on that date. The seven daily shares add up to the weekly depth, even after rounding. |
| ET₀ demand, right green mark | The completed day's reference grass loss multiplied by that day's lawn factor. This measures demand before the weekly safety cap, debt and rain deductions. A wet or hot week can exceed the cap. |

Manual mode continues to use the fixed schedule. Whenever Open-Meteo is enabled the controller also requests ET₀ for comparison, including in Manual and litre mode. Live requests still require the simulator's existing consent. A rolling seven-day calculation controls Automatic watering only. The historical series counts each date once. It does not simulate what a different schedule would actually have pumped.

**Reading incomplete periods.** Fixed includes monitored dates through today. ET₀ ends yesterday at the latest. A missing reading has no green mark. An observed zero has a baseline mark. An asterisk on a TFT target means partial coverage. YTD gives each total with its own day count. Compare coverage before interpreting differences. Manual, Auto, Off and Mixed describe the schedule settings on the recorded dates. Off retains the configured reference for benchmarking. Manual watering remains a separate delivery.

**Storage.** Snapshot the date's target, mode, factor and site/zone identifier at idle. Update the open date after settings changes. Bind late observations to matching monitored dates only, up to seven days back. The first accepted daily reading is retained across refreshes and restarts. Older files, unmonitored dates and history removed by Clear Statistics stay blank. Factory reset keeps recorded history. No reference counts as activity, delivery, credit or savings.

Weekly files with references use format 3, adding 12 bytes per monitored date to the existing CRC-protected records. Read formats 1 and 2 in place. At most 54 files of 542 bytes each are retained (29,268 bytes of payload). Store the original daily sample and its frozen factor so historical sums can be reconstructed independently of later settings. Repeated unchanged reads and refreshes do not rewrite files.

**ET₀ 7 verified locally.** All 33 Release test groups passed, including 157 Python scenarios. Edge verified comparison markers, YTD counts and narrow layouts. SIL covered Manual HTTP retrieval on loopback, local midnight, New Year, missing and zero observations, policy changes, repeated samples, power loss, failed-write retry, clear and full retention. Both ESP32 profiles and the statistics benchmark compiled. The controller image uses 1,249,344 bytes (73.32%) and 55,548 bytes of static RAM. Physical flash and field verification remain open.

## ET₀ 8 · Season comparison

Run [test_et0_season.py](tests/python/test_et0_season.py) from the simulator Test Runner or run this command in SW after building Release.

```powershell
.\.venv\Scripts\python.exe -m pytest -q tests/python/test_et0_season.py --engine build/Release/pumpomat_engine.exe --sil-report build/sil-reports/et0-season.html
```

The replay covers 26 Monday starts from 7 April through 29 September 2025. It steps through each intervening calendar date and closes the final Sunday before the following start. Both runs use a 20 m² lawn, a 20 m² collector, a 5 mm fixed weekly target, 80% lawn factor and an 8 mm weekly cap. Only the target mode changes. Synthetic ET₀ values describe the seven completed dates **before** each Monday. Rain predictions are dry to isolate measured rain and target selection. The [forecast season suite](tests/python/test_forecast_season.py) separately exercises forecast debt and false alarms.

| Monday conditions | Starts | Daily ET₀ input | Manual request | Automatic request | Difference |
| --- | ---: | ---: | ---: | ---: | ---: |
| Rainy, 20 L pump-out per start | 6 | 0.89 mm | 360 L | 360 L | 0 L |
| Cool | 6 | 0.50 mm | 600 L | 336 L | −264 L |
| Hot, capped at 8 mm | 6 | 2.00 mm | 600 L | 960 L | +360 L |
| Offline, fallback | 4 | Unavailable | 400 L | 400 L | 0 L |
| Reconnected | 4 | 0.75 mm | 400 L | 336 L | −64 L |
| **Total** | **26** | | **2,360 L** | **2,392 L** | **+32 L** |

The simulated outlet meter recorded **2,361.296 L** and **2,393.296 L** respectively. Each start checks the preview, requested amount, stored claim, meter tolerance, closing debt and statistics. Both modes earned 240 L of credit from six measured discharges, split equally between estimated rainfall and applied pump-out. The extra 32 L reflects the heat in this scenario. ET₀ can increase or decrease irrigation. This replay cannot establish real-world lawn response or water savings.

**YTD reconciliation.** The snapshot on 6 October before watering shows 130.715 mm of fixed reference over 183 monitored dates including that morning. Adjusted ET₀ totals 137.120 mm over 160 completed dates. The first offline morning also misses the preceding Sunday. The first successful refresh restores the seven most recent completed dates, leaving 22 gaps across 182 completed dates. Both runs retain the same references. Lawn water totals 130.068 mm in Manual and 131.668 mm in Automatic. Compare coverage before interpreting those totals.

**ET₀ 8 verified locally.** All 33 Release CTest groups passed with 158 Python scenarios. The Edge suite passed. Both ESP32 profiles and the statistics flash benchmark compiled. The normal controller image uses 1,250,224 bytes (73.37% of the smaller slot) and 55,548 bytes of static RAM. These figures include the compact TFT charts.

### Physical commissioning · pending

Record the board, firmware revision, clock and zone, operating mode, settings and results for each check. Use the normal controller image. The network-check profile contains test settings and the flash benchmark is for a separate bench board.

1. **Time and location.** Confirm the local date, SNTP startup, saved coordinates, zone and next start. Check a local midnight and a restart. Verify that ET₀ ends yesterday and the daily record appears once.
2. **Manual baseline.** With Open-Meteo on, retain Manual for a baseline week. Compare the completed dates against the hourly Open-Meteo data in the controller zone. Check the sum, factor, cap, fixed target, weekly split and YTD coverage. The fixed schedule should remain in control.
3. **Memory and networking.** Measure minimum free heap, largest free block and remaining task stack during Wi-Fi connection, TLS, rain and ET₀ parsing, statistics writes and concurrent dashboard use. Repeat after reconnects. Investigate allocation failures, resets or declining headroom before unattended use. Static RAM figures alone cannot verify these margins.
4. **Outage and recovery.** Disconnect after a valid refresh, then cross midnight and restart offline. Verify same-date cache use before restart, fallback when the week is missing, and recovery after reconnection. Confirm a late response cannot change an active dose. Verify ordinary rain retrieval continues after an ET₀ failure.
5. **Supervised watering.** Verify the configured run limits, STOP response, float and flow protection, delivered volume and saved credit during a supervised run. Compare the meter and history, including after reboot. Check that no scheduled start repeats.
6. **Lawn response.** Compare measured precipitation, sprinkler catch depths, lawn condition and total water over cool, hot and rainy weeks. Record factor changes and observation gaps. Tune the factor only after checking coverage and measurement quality.

## Implementation phases and SIL acceptance

| Phase | Deliverable | Required tests before moving on |
| --- | --- | --- |
| **ET₀ 1 · Calculation** | Shared [policy and dated week](lib/PumpoMat/src/Et0.h), [target calculation](lib/PumpoMat/src/Et0.cpp) and source flag. No storage or dispatch changes. | [et0_target](tests/et0_tests.cpp) checks defaults, manual and litre preservation, weather prerequisites, factor steps, cap, rounding, complete zero, missing dates, duplicates, rollover and arithmetic bounds. |
| **ET₀ 2 · Settings** | Add versioned settings to the controller, Windows profile and ESP32 record. Keep the current manual value as fallback. | Controller and virtual restart tests for older records, invalid settings, maximum versus run limits, failed saves, factory defaults and preserved statistics. |
| **ET₀ 3 · Simulation** | Add deterministic daily samples and source revisions to the virtual weather service and Python SIL harness. | Replay a complete week, gaps, midnight, leap day, daylight-saving changes, manual zone mismatch, restart, offline operation and delayed replies. Verify tank rain and forecast behaviour stay independent. |
| **ET₀ 4 · Scheduled watering** | Use one effective target path for preview and dispatch. Keep the saved schedule immutable. | Compare manual traces with baseline. Exercise the worked example, caps, small and zero targets with debt, real credit, failed forecasts, timed limits, missed starts, repeated clock hours and reboot. Check savings and Water now remain unchanged. |
| **ET₀ 5 · Live data** | Validate daily Open-Meteo data on Windows and ESP32. Measure response, flash and RAM costs before enabling either client. | Replay offline HTTP fixtures with invalid dates, units, numbers, timeouts and partial payloads. Test consent, source changes, privacy, stale responses and independent rain success. Compile both ESP32 profiles. No live service dependency in CI. |
| **ET₀ 6 · Operator controls** | Add TFT, simulator forecast controls and browser schedule editing with preview, source and fallback status. | Virtual key journeys and Edge tests for manual and automatic selection, invalid combinations, cancellation, save, reload, controller conflicts, narrow layouts and offline fallback. |
| **ET₀ 7 · Lawn Water** | Compare actual lawn water, fixed target and scaled ET₀ on TFT and web, including YTD. Track schedule mode and collect ET₀ in Manual too. | Check daily, weekly, monthly and YTD sums, gaps, missing observations, factor changes, resets, retention and storage limits. Never add overlapping seven-day totals or count demand as delivery. |
| **ET₀ 8 · Verification** | Compare a simulated season and document physical commissioning. | Run the complete CTest, Python, browser and firmware suites. Replay cool, hot, rainy and offline periods against Manual. Separately verify device time, heap, networking and actual lawn response on hardware. |

Run the focused calculation test after a Release build from SW with `ctest --test-dir build -C Release -R "^et0_target$" --output-on-failure` or run the full suite with `.\build.ps1 -Release -Test`. Use synthetic coordinates and deterministic weather in all automated checks.
