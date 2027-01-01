# Open-Meteo · Forecast-aware watering

[Watering rules](WATERING-PLAN.md) · [Firmware plan](FIRMWARE-PLAN.md) · [SIL test engine](TEST-ENGINE.md)

**Phases 1–8 implemented locally.** Windows supports [live forecasts](SIL.md#live-forecasts) and both Windows and Python can replay [simulated forecasts](SIL.md#simulated-forecasts). The ESP32 builds include [opt-in HTTPS forecasts](NETWORK.md#esp32-weather). Hardware verification is pending.

**Scope.** Anticipated rain can postpone some or all of a scheduled dose. Only actual automatic pump-out creates local rain credit. A prediction adds nothing to measured rainfall, Lawn Water or saved water. Manual watering and pump protection remain independent of the forecast.

## 1. Operator settings

Open **Setup → Watering → Open-Meteo**. Choose **Save watering** to apply changes. To discard the draft, back out of Watering and select **Discard**.

| Setting | Default | Behaviour |
| --- | --- | --- |
| Use forecast | Off | Enables weather requests and display. Only rain-aware scheduled doses use the result. |
| Location | Unset in public builds | Latitude −90…90°, longitude −180…180°. Use the owner's supplied home location in their private local profile. Zero is a valid coordinate. |
| Lookahead | 48 h | 6–96 h in 6 h steps |
| Minimum PoP | 30% | 0–100% in 5 percentage point steps. Include an hour exactly at the threshold. |
| Refresh | Every 3 h | Also refresh just before watering and on **Refresh now**. |
| Maximum age | 6 h | A cache older than 6 h is unavailable. |

Show source, connection status, last successful update and any problem. Explain that enabling live weather sends the configured coordinates to Open-Meteo. Keep the home location out of source, public defaults, URLs in logs, test artifacts and screenshots. Use synthetic locations for tests. Location changes invalidate old responses, including requests in flight.

### Phase 3 implementation

The [panel editor](lib/PumpoMat/src/WeatherPanel.cpp) stores signed millionths of a degree. Unset coordinates are distinct from zero. [Setup instructions](PHASE-A.md#open-meteo) cover sign and digit selection, cancellation and forgetting a location. In SIL, Refresh now uses the saved setup and shows the latest successful fetch time in UTC.

Windows uses the local weather group of firmware.ini. [ET₀ 2](ET0-PLAN.md#settings-and-storage) extends the 344-byte meters20 record from [Web 10.2](WEB-PLAN.md#web-102--location--time) to the 352-byte meters21 record. ESP32 still accepts meters20, the 304-byte meters19 record and the 280-byte meters18 prefix. Older records retain their original clock behaviour. Invalid weather settings fall back to disabled defaults. A successful change invalidates the volatile forecast and advances the request revision. Late responses for old revisions are ignored. A failed save leaves the active configuration and revision intact.

**Verified in SIL.** The [controller checks](tests/controller_tests.cpp) cover bounds, rejected saves, cancellation, stale replies, debt preservation and diagnostic privacy. The [virtual controller](tests/gui_tests.cpp) opens a legacy simulator profile, edits synthetic coordinates, reopens the file, clears statistics and verifies factory defaults after another restart. Both ESP32 configurations compiled. Physical NVS migration remains untested.

## 2. Hourly data and filtering

Use the [Open-Meteo Forecast API](https://open-meteo.com/en/docs) with UTC Unix timestamps, mm and hourly `rain`, `showers` and `precipitation_probability`. The timestamp ends the preceding hour. PoP describes the probability of more than 0.1 mm during that hour. Total precipitation includes snow, so only add liquid rain and showers. Never add the total precipitation field to its components.

1. At the provider boundary validate the location, units, matching arrays, finite nonnegative depths and whole percentages from 0 to 100. Reject missing fields and null samples. Convert mm to nearest whole micrometre once. Preserve PoP as an integer percentage.
2. Build a candidate with strictly consecutive UTC hour ends. A gap, duplicate, invalid entry or overflow rejects the candidate. Keep the last good snapshot for the same location until it expires. A successful fetch time describes when the controller received data, not when the weather model ran.
3. Evaluate from now for Home, or from the scheduled start for a preview. Use the full requested duration in elapsed hours, including across daylight saving changes. A future preview requires the entire future window. Recheck at dispatch.
4. For each qualifying hour, sum the full rain and shower depth in proportion to how much of that hour lies in the window. Assume uniform rain within the hour. Round the sum once to the nearest micrometre. Do not multiply by PoP. Exclude elapsed rainfall. At 05:30 a 6 h view includes half of 05:00–06:00, five whole hours and half of 11:00–12:00.
5. Distinguish a valid dry forecast from missing, stale, invalid and incomplete data. A failed clock or a fetch timestamp in the future prevents use. A partial response cannot justify a reduction.

Request 104 hourly timestamps starting with the current UTC hour boundary. This covers the 96 h maximum, 6 h of cache age and both edges. Recalculate from cached samples as time moves. A longer forecast horizon for distant previews can be considered later.

| Hourly liquid rain | 0.2 mm | 0.5 mm | 1.0 mm | 2.0 mm | 1.5 mm | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| PoP | 10% | 25% | 40% | 70% | 90% | |
| Included at 30% | 0 | 0 | 1.0 | 2.0 | 1.5 | **4.5 mm** |

## 3. Refresh and dispatch

- Request on enable, valid clock and connectivity after boot, and recovery when a refresh is due. During normal operation update every three hours so Home stays current.
- **Pre-watering refresh.** The lead time is five minutes. Use the scheduler's next eligible rain-aware occurrence. If the clock, network or schedule becomes available inside that interval, request immediately. Allow one such refresh per occurrence, coalescing simultaneous regular and manual requests. A successful pre-start update restarts the three-hour interval. Use bounded retry delays for failures.
- Fetch and parse outside the controller loop. Never wait for the network at the scheduled minute. Snapshot the latest usable result when claiming the job. Ignore late responses for that occurrence. An offline controller can use fresh complete cached hours. Otherwise apply the existing local algorithm. Missing controller time still blocks scheduled starts.
- Recalculate the preview when inputs change. Do not alter an active job, replay a missed minute or start a new job when a forecast expires. Use the existing local-date guard for repeated clock hours. Disabling forecasts stops requests and preserves outstanding debt.

### Phase 4 implementation

[VirtualForecast](targets/sil/VirtualForecast.cpp) uses the [shared refresh scheduler](lib/PumpoMat/src/ForecastRefresh.cpp) and freezes the response when a request starts. Simulated latency uses elapsed controller time. Hourly data and refresh deadlines use UTC. A failed response leaves the previous successful forecast usable for up to six hours from its original fetch. Retry after 1, 5 and 15 minutes, then resume the three-hour interval. Disconnection suspends attempts until connectivity returns. A weather settings change or backward clock correction cancels pending data and clears the cache.

[Runtime tests](tests/sil_tests.cpp) exercise schedule changes and Stockholm clock transitions. [Python scenarios](tests/python/test_weather.py) exercise replay, timing, fallback and independence from the physical tank. [Desktop tests](tests/gui_tests.cpp) apply a forecast through the simulator controls.

### Phase 6 implementation

The [Windows adapter](desktop/OpenMeteo.cpp) uses Qt Network and the system TLS backend. Opt in once in the [forecast dialog](desktop/ForecastDialog.cpp). Applying Live atomically stores the permission and connection mode in the Windows simulator profile (`forecast-source.txt`). The file contains no coordinates or weather data. Missing or unrecognized records default to simulation. Applying simulated weather revokes permission. A restored live source can fetch without opening the dialog. Requests require enabled forecasting, a valid clock and connectivity. Switching sources clears the cached result. A request ticket prevents a response crossing a source, settings or boot change. Events run outside the firmware loop.

**Web 10.4** uses the normal accepted forecast for Location mode in [Setup → Display & time → Time zone](NETWORK.md#time-zone). With forecast watering off, Manual keeps the last effective zone. The separate location query has been removed.

The forecast HTTPS request uses 104 UTC hourly timestamps, a 10-second deadline, a 32 KiB response limit and no redirects. The client checks coordinates, units, timestamps, lengths and all samples before publishing a replacement. Snow and total precipitation are ignored. A failure retains the last usable forecast for the same settings. A five-minute clock tolerance and one request per real minute protect against accelerated simulation. Diagnostics use short status messages without URLs.

[Network tests](tests/network_tests.cpp) exercise a late response after a location edit. [Python tests](tests/python/test_open_meteo.py) run the same client against a local HTTP server. The optional Windows smoke test passed using a temporary profile with Berlin example coordinates. It runs only when explicitly invoked outside CI.

### Phase 7 implementation

The [ESP32 client](src/EspForecast.cpp) uses HTTPS with the ESP-IDF root bundle and hostname verification. The controller passes a request ticket and the saved coordinates to the [outbound task](src/EspNetwork.cpp) through a single-slot queue. Weather and cloud transfers share the task to avoid simultaneous TLS allocations. The Wi-Fi manager and local HTTP server stay independent. The loop uses zero-wait queue operations and alone accepts responses. A change of settings, clock rollback, lost connection or expired ticket prevents late data from affecting a dose.

The device limits the body to 8 KiB and closes TLS before allocating the fixed-capacity ArduinoJson document. [Both adapters](lib/PumpoMat/src/ForecastJson.cpp) validate 104 UTC samples before publishing a candidate. The ESP32 uses a 4 s network timeout per operation, discards replies after 12 s and releases a pending request after 15 s even if the worker is still blocked.

[Wi-Fi SIL](tests/wifi_sil_tests.cpp) covers clock loss, disconnect during a fetch, scheduled delivery offline, reconnection and stale replies. [Runtime tests](tests/sil_tests.cpp) inject a stalled worker and TLS error, verify physical STOP and outlet supervision, and check cache retention and expiry. Transport faults are simulated. These tests do not run the ESP32 TLS stack.

The standard firmware uses 1,200,153 bytes of flash (91.6% of the app partition) and 54,512 bytes of static RAM. The network compile check uses 1,262,709 bytes (96.3%) and 55,736 bytes respectively. The RAM figures exclude dynamic allocations such as the 12 KiB worker stack, TLS buffers and the response document.

**On-device checks pending.** Measure minimum free heap, largest free block and remaining task stack during TLS, parsing and optional cloud exchange. Verify SNTP startup, certificate validation, offline recovery, STOP latency, flow interlocks and refresh before a scheduled start. Check flash headroom again with deployment settings. The network-check build uses dummy values and must never be flashed.

## 4. Dose and debt

Extend [planDose](lib/PumpoMat/src/ScheduledDose.cpp) for both preview and dispatch. The equations below use mm for clarity. Keep debt and credit spending in the existing precise units and round only at the pump command boundary.

1. Sum the nominal dose and incoming debt. Apply available dated rain credit once, settling old debt first. Keep surplus credit. When rain compensation is off ignore both credit and forecast.
2. Let **R** be remaining total demand, **P** outstanding old debt after real credit, and **F** the qualifying forecast, or zero when unavailable. If R is zero the dose is covered. If R is positive but below the minimum, carry R under the existing small-dose rule.
3. Otherwise propose `Q = max(P, R − F)`. This protects earlier debt even when successive forecasts predict the same storm. If Q is below the minimum and P is zero, skip and carry **all of R**. If P is positive, increase Q to at least the minimum where R allows it. Exactly the minimum runs. With minimum disabled, zero still skips.
4. Apply Max/run and timed limits. Carry the deliberate remainder of R after the permitted request, once. Do not create debt from rounding, STOP, a fault or a missed start. Keep the existing atomic claim, schedule-edit and restart rules. Only spent local credit counts as saved.

| Target | Debt in | Credit used | Forecast | Request | Debt out | Reason with 2 mm minimum |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 5 | 0 | 2 | 3 | 0 | 3 | Forecast covers the outstanding amount |
| 5 | 3 | 3 | 0 | 5 | 0 | Actual credit settles the debt |
| 5 | 3 | 0 | 0 | 8 | 0 | Forecast missed, no new rain expected |
| 5 | 0 | 1 | 1 | 3 | 1 | Partial watering |
| 5 | 0 | 1 | 3 | 0 | 4 | A 1 mm request is too small |
| 5 | 3 | 0 | 9 | 3 | 5 | Another forecast cannot postpone the old 3 mm |
| 5 | 1 | 0 | 9 | 2 | 4 | Meet the minimum while paying earlier debt |

Debt is settled at the next accepted occurrence. Rainfall alone does not erase it. The controller must first register a discharge and the credit must survive ageing and the cap. For example, 3 mm of credit after two midnights at 85% leaves 2.1675 mm. If pump-out is disabled or a small storm never fills the tank, the lawn may receive rain without earning credit. Explain this limitation on the weather screen.

### Phase 2 implementation

[Application](lib/PumpoMat/src/PumpoMat.cpp) holds a volatile snapshot supplied on the controller thread. The [SIL fixture](tests/ForecastFixture.h) injects synthetic hours without changing the tank. The preview evaluates the upcoming local start in UTC and refreshes when the cache changes or expires. Dispatch checks the actual start time again, including any elapsed seconds. After acceptance the dose is fixed. Forecast changes never trigger a new occurrence.

[ScheduledDose](lib/PumpoMat/src/ScheduledDose.h) reports the eligible forecast reduction in `forecastUl` separately from real savings in `savedUl`. The existing durable claim saves the resulting debt together with the date and spent credit. No hourly data is written to flash. A restart without weather data retains the obligation and falls back to local watering.

## 5. Panel

Home shows **X / Y mm**. X is available local credit and Y is qualifying rain over the configured lookahead from now. Use distinct colours. Show X alone when disabled, **X / 0.0 mm** for a valid dry prediction and **X / -- mm** when unavailable. Preserve the clock, alarm lamp and Wi-Fi indicator.

**Next watering** shows target, debt, real credit used, forecast reduction, requested delivery and carry, in litres and mm. Show why the dose was deferred, limited or covered. A projected reduction can differ from Home's Y because the start time, protected debt and minimum differ. Distinguish any additional minimum-dose carry from the forecast reduction.

[Home and Next watering](lib/PumpoMat/src/Home.cpp) use separate results from the same snapshot. Home shows credit in lime, qualifying rain in cyan and unavailable data in amber. The preview footer shows the fetch state and last successful update in UTC. **No coverage** means the response ends before the scheduled lookahead finishes. [Panel tests](tests/gui_tests.cpp) capture dry, wet, protected debt, minimum carry, cached offline, stale and partial forecasts and compare the preview with dispatch.

### Phase 8 seasonal regression

The [ten seasonal scenarios](tests/python/test_forecast_season.py) use the production scheduler and simulated tank. The clock jumps over idle periods. Pumping, rain collection, float transitions and metering run through the plant. Each 100 L Monday target represents 5 mm over 20 m². The 26 starts span 7 April to 29 September 2025. Five 20 L automatic discharges each give 1 mm of estimated rain and 1 mm of applied water on equal collection and lawn areas.

| Replay | Nominal demand | Scheduled meter | Saved credit | Fully deferred starts | Closing debt |
| --- | ---: | ---: | ---: | ---: | ---: |
| Local only | 2,600 L | 2,401.278 L | 200 L | 0 | 0 L |
| Forecast off, predictions supplied | 2,600 L | 2,401.278 L | 200 L | 0 | 0 L |
| Forecast on, repeated false alarms | 2,600 L | 2,401.038 L | 200 L | 5 | 0 L |

The disabled run matched the baseline for every weekly record, claim, final tank state, stored balance and YTD total. Both strategies requested 2,400 L. The 600 L/min accelerated plant allows less than 60 mL of overshoot per run. The 240 mL difference in delivery reflects five fewer pump stops. Neither strategy earns savings for predicted rain. Monthly and YTD checks reconcile demand, delivery, credit, automatic discharge and lawn depth.

The timing cases isolate early, on-time, late and missed rain with 100% retention and 14-day memory. A separate case checks 85% overnight retention. Other cases roll the clock back, interrupt a running pump and restart after winter. See the [operator examples](PHASE-A.md#when-the-forecast-changes) and [test instructions](TEST-ENGINE.md#stats-regression-scenarios). This replay checks accounting. Forecast accuracy against actual local weather remains a separate phase.

## 6. Implementation phases and SIL acceptance

**Local verification through phase 8.** All 25 Release CTest targets passed, including 122 Python scenarios. Both ESP32 profiles compiled. The [weekly tests](tests/weekly_tests.cpp) verified a 700 L dose reduced to 420 L with 280 L carried and a stale forecast reverting to 700 L. [Credit ageing](tests/balance_tests.cpp), [manual watering](tests/manual_tests.cpp) and [recovery](tests/stats_verification.cpp) passed with synthetic forecasts.

Run focused checks and the full Release suite for each phase. Keep CI deterministic with synthetic data, a controlled clock and offline provider fixtures. Live requests are separate operator checks. Physical ESP32 verification remains separate from SIL.

| Phase | Deliverable | SIL acceptance |
| --- | --- | --- |
| **1 · Hourly filter** | [Bounded model](lib/PumpoMat/src/RainForecast.h) and [pure calculation](lib/PumpoMat/src/RainForecast.cpp) shared by Windows and ESP32. No controller integration. | [rain_forecast](tests/forecast_tests.cpp) checks 4.5 mm, equality, 0% and 100%, 6/48/96 h, showers, elapsed and partial hours, future previews, missing rows, stale data, backwards time, malformed inputs and capacity. |
| **2 · Dose planning** | Integrate eligible rain into preview and dispatch with debt protection. | Extend weekly_watering, rain_credit, manual_watering and statistics_recovery. Replay every row of section 4, old credit ageing, repeated storms, zero minimum, run limits, blocked claims, reboot, STOP and manual jobs. Verify no forecast enters credit, savings or Lawn Water. |
| **3 · Setup and persistence** | Add the submenu, validation, local coordinates, saved preferences and migration with weather off. | controller and virtual_controller exercise limits, cancel, save failure, reboot, clear statistics, factory reset and changing location. Verify no coordinates in diagnostics and no debt loss. |
| **4 · Simulated forecasts and refresh** | Independent forecast and tank rain controls, replay fixtures, simulated fetch latency, failures and refresh timing. | sil_runtime and python_scenarios verify 3 h updates, five-minute prefetch, boot inside the lead time, overlap, schedule edits, outage, delayed results, retry limits, DST and no duplicate starts. Simulate wet forecasts with a dry tank and the reverse. |
| **5 · Home and next dose** | Show credit, forecast, availability, update time and calculation details. | virtual_controller captures disabled, valid dry, wet, stale, offline, protected debt and partial coverage on the 160 × 128 TFT. Confirm previews are read-only and match dispatch with unchanged inputs. |
| **6 · Live Windows adapter** | Add asynchronous HTTPS, Open-Meteo parsing, cache replacement, source selection and attribution. | network_loopback and python_scenarios use a local fixture service for valid data, missing or mismatched arrays, snow, nulls, invalid units, timeouts, rate limits, HTTP errors and late responses for an old location. No public API calls in CI. |
| **7 · ESP32 adapter** | Validated HTTPS, bounded memory and background retrieval with the same refresh and fallback rules. | wifi_sil and sil_runtime inject lost Wi-Fi, invalid clock, TLS failure, stalled reads and reconnects during jobs. Verify flow supervision and STOP remain responsive. Compile both ESP32 profiles. Later measure hardware memory and latency. |
| **8 · Seasonal regression** | Reconcile decisions, water delivered, debt and statistics. Update operator guides. | python_scenarios replay correct, missed, early, late and repeatedly wrong predictions, winter shutdown, clock rollback, power interruption and an entire season with forecasts disabled. Compare disabled results with the local baseline. |
| **9 · Rain Forecast** | Add a read-only six-hour chart before Lawn Water in Stats when Open-Meteo is enabled. | rain_forecast and virtual_controller cover time boundaries, POP filters, chart navigation, missing and stale forecasts, refresh and scheduled watering. |
| **10 · Accuracy review, later** | Compare forecasts retained at decision time with subsequent local rain estimates. | statistics_storage and python_scenarios match the same windows, flag uncertain coverage and delayed pump-out, exclude irrigation from natural rainfall and verify no feedback into dispatch. |

## 7. Open-Meteo 9 · Rain Forecast

Use the accepted hourly snapshot and the saved 6–96 h horizon. Start at the current UTC instant and divide it into 1–16 consecutive six-hour windows. Split partial hours proportionally. The header clock, local day markers, axis and Browse interval use the forecast location's time zone. The yellow line shows the highest hourly POP overlapping each block. It does not estimate the probability of any rain across six hours.

Show total liquid precipitation (rain plus showers) with qualifying amounts in bright cyan and amounts below the saved POP threshold in dark cyan. Label the independent depth and 0–100% probability scales, date changes, forecast age and horizon total. Home continues to show only qualifying rain. Browse gives the local start and end, total depth, qualifying depth and peak hourly POP for one block at a time.

Both clients use [Open-Meteo's automatic time zone](https://open-meteo.com/en/docs) with Unix timestamps. Store the returned UTC offset with the accepted snapshot. Use the IANA zone name to find the next clock change within its lifetime. The [transition table](lib/PumpoMat/src/ForecastZones.inc) covers 2024 through 2040. Regenerate with [forecast_zones.py](tools/forecast_zones.py) when time zone rules change. Outside this range or for unknown names, use the provider offset until the next update. Offline scenario replays without location metadata use the controller zone. Home, schedule evaluation and history use the separately saved [controller time zone](NETWORK.md#time-zone).

SIL checks cover the automatic query, rejected offsets, fractional offsets, Stockholm spring and New York autumn transitions, and replacing the zone while browsing without moving the scheduler.

Skip the screen when disabled. Missing, stale, partial or invalid forecasts must not look like dry days. Refresh from the existing snapshot on entry, minute changes and replacement. Do not fetch, persist predictions, write statistics, change rain credit or inhibit scheduled starts. Return to the forecast from YTD when enabled.
