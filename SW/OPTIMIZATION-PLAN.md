# PumpoMat · ESP32 optimization plan

[Software](README.md) · [Firmware](FIRMWARE-PLAN.md) · [Open-Meteo](OPEN-METEO-PLAN.md) · [SIL](SIL.md)

**Optimizations 1–5 verified locally.** The starting point is [f1f20fd](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/commit/f1f20fd671a046973dbd419dd20b32df98d36a80), the Open-Meteo 1–8 checkpoint. All 25 local Release CTest targets passed, including 122 Python scenarios. Retain the existing behavior, partition layout and user data during this work.

## 1. How much room is left?

The immediate constraint is **application flash**, especially with the optional dashboard and cloud code linked. The standard firmware still fits. Runtime RAM headroom remains unknown until measured on a board.

| Local Release profile | PlatformIO flash | Actual firmware.bin | App slot used | Free per slot | Static RAM |
| --- | ---: | ---: | ---: | ---: | ---: |
| watercontroller | 1,200,153 B | 1,206,736 B | 92.07% | 103,984 B | 54,512 B (16.6%) |
| network_check | 1,262,709 B | 1,269,280 B | 96.84% | 41,440 B | 55,736 B (17.0%) |

The optimization baseline used two 1,310,720-byte application slots and 1,441,792 bytes for LittleFS. [Web 10.3](WEB-PLAN.md#web-103--esp32-flash-layout) now provides 1,703,936 bytes per application slot and 655,360 bytes for [LittleFS statistics](src/Esp32Stats.cpp) and web assets. Each image must fit one slot. Preserve both slots, NVS and history. The network check uses dummy configuration and must never be flashed. Actual private deployment settings may change the size.

PlatformIO reports linked sections. Use the length of the generated binary for the remaining space calculation. Static RAM excludes task stacks allocated at runtime, the optional 40,960-byte TFT framebuffer, Wi-Fi, TLS, HTTP and JSON heap allocations. Measure their combined peak.

**Proposed first target.** Reserve at least 64 KiB in each profile, then review whether 10% is practical. The standard build already clears the first target. The network check needs 24,096 bytes of net savings to reach it. Treat this as a planning target. No savings are assumed.

## 2. Evidence from the checkpoint

These are investigation leads from the Release ELF and linker maps. Sizes can overlap. Removing a call can leave its dependencies linked through other paths.

| Finding | Where to look | What to establish |
| --- | --- | --- |
| Two HTTP implementations in the network check | [Cloud exchange](src/EspNetwork.cpp) uses Arduino HTTPClient and WiFiClientSecure. [Weather](src/EspForecast.cpp) uses the IDF client. | Arduino HTTPClient and WiFiClientSecure account for roughly 12.8 kB and 8.1 kB of mapped flash in this profile. Neither wrapper appears in the standard image. Measure the net effect of moving cloud POST to IDF. |
| Two JSON implementations | [Setup portal](src/EspPortal.cpp) uses cJSON. [Weather](lib/PumpoMat/src/ForecastJson.cpp) uses ArduinoJson. | About 4.8 kB of cJSON sections are present. Check all other users before changing the portal. Preserve input limits and escaping. |
| Large embedded resources | [Wi-Fi setup](src/EspPortal.cpp) and [TFT renderer](lib/PumpoMat/src/Dashboard.cpp) | The portal page symbol is 10,822 bytes and Dashboard::render is 8,230 bytes. Audit repeated strings, formatting and assets. Splitting a function alone may not save flash. |
| Repeated forecast work | [Refresh](lib/PumpoMat/src/ForecastRefresh.cpp), [application](lib/PumpoMat/src/PumpoMat.cpp), [Home](lib/PumpoMat/src/Home.cpp) and [weekly preview](lib/PumpoMat/src/Weekly.cpp) | Refresh and Application each keep a successful snapshot and evaluate the current window. Home and Next watering recalculate previews also published through Network. Measure CPU time, copies and RAM. Preserve separate current, scheduled and dispatch windows. |
| Already discarded sections | Both firmware.map files | Count retained sections only. Desktop widgets, Python tests and linker-discarded functions do not consume device flash. Keep verified TLS, including the embedded root bundle, and all protection logic. |

## 3. Implementation phases

### Optimization 1 · Reproducible size report

- Build both pinned PlatformIO profiles from a clean tree. Record revision, versions, configuration, binary length, app slot size, free bytes, static RAM and section totals. Parse the actual partition table and fail clearly on a missing image or invalid layout.
- Rank retained objects and symbols separately for each profile. Exclude debug sections, discarded sections, duplicate aliases and absolute local paths. Publish a small GitHub Actions summary and a machine-readable artifact. Start with advisory deltas and keep the existing image-fit checks.
- **Tests** cover both baseline profiles, missing artifacts, unequal slot sizes, exact fit and overflow using synthetic files. Verify the report against the generated binaries. Do not publish private build settings or raw local maps.

The Release build writes `build/firmware-size/summary.md` and `build/firmware-size/firmware-size.json` under SW. The Actions workflow publishes both as **firmware-size** for 14 days. The JSON includes the 20 largest objects and symbols for each memory category. Use the section totals for overall usage. The rankings are partial and initialized data occupies both flash and RAM.

An isolated rebuild of the checkpoint matched the local report for both image lengths, slot sizes and all measured sections. Six synthetic tests exercise the reporter in CTest.

### Optimization 2 · Unused code and duplicate paths

- Trace entry points from the controller loop, tasks, callbacks, HTTP handlers and conditional builds. Compare source references with the map and compiler warnings. Include the flash bench, migration readers and SIL hooks before classifying anything as unused.
- Record each candidate, surviving callers, profile, expected benefit and verification case. Remove only proven unreachable or redundant paths in small commits. Keep readability-only cleanup separate from measured reductions.
- **Tests** build both profiles and the stats bench, run all SIL suites and compare reports. Verify boot, storage migration, UI navigation, manual and scheduled jobs, no-flow trips, emergency stop and power recovery.

#### Local experiments

The audit followed the controller loop, web and outbound tasks, Wi-Fi events, portal handlers, stats bench and SIL references. The old `meters7` settings array still fixes the stored record layout. Keep it, the simulator-only hooks and the QR library entry points that the linker already discards. No general-purpose dead code removal was justified by the source search.

| Candidate and callers | Expected benefit | Measured result versus preceding retained build |
| --- | --- | --- |
| Cancel an active scan in `EspWifi::join` and `shutdownAP` | Share driver cleanup in both profiles | Reverted. The helper grew the standard image by 16 B and the network image by 32 B. Rebuilt the original and confirmed both sizes returned to baseline. |
| Startup flag in [EspNetwork.cpp](src/EspNetwork.cpp) | Remove a retained global from the network build | Kept. Only `beginNetwork` read the result before returning it to `setup`. Early return on task creation failure saved 16 B of image and 8 B of static RAM in the network build. Standard unchanged. |
| [Calendar](lib/PumpoMat/src/Calendar.h) for alert formatting, Stockholm offsets and statistics | Share leap years and date conversion in both builds | Kept. Saved a further 144 B standard and 128 B network. Static RAM unchanged. |

The controller tests cover leap day in 2000, the February boundary in 2100 and Stockholm clock transitions before and after the refactor. A separate local C++20 check compared all 146,097 epoch days in a Gregorian cycle with `std::chrono`, including month lengths and stepping back across month boundaries. All matched.

### Optimization 3 · Shared outbound HTTP

- Prototype cloud POST on the existing IDF transport. Preserve the configured cloud CA, hostname check, bearer credential, command-header validation, response limits, timeout and worker serialization. Keep weather and cloud credentials isolated. Do not send credentials across redirects.
- **Tests** exercise 200/204, invalid commands, TLS failures, redirects, stalled reads, connection loss during pumping and late responses. Verify physical STOP and flow supervision remain independent. Measure both images and peak allocations. Retain the change only if worthwhile.

#### Transport decision

[Cloud POST](src/CloudPost.h) and weather share the ESP-IDF TLS transport and outbound task. Cloud uses a separate connection with the configured CA. The [IDF 4.4.7 header callback](https://github.com/espressif/esp-idf/blob/v4.4.7/components/esp_http_client/esp_http_client.c#L211-L228) can emit a partial value. A split command must never turn a longer, invalid path into an accepted prefix. Cloud therefore reads complete bounded headers directly from the [IDF TLS stream](https://github.com/espressif/esp-idf/blob/v4.4.7/components/tcp_transport/transport_ssl.c). See [endpoint limits](NETWORK.md#esp32-cloud-exchange).

The first fully tested version saved 50,896 B of network flash and 1,200 B of static RAM against Optimization 2. The standard image grew by 48 B and 8 B respectively. The [new SIL test](tests/cloud_exchange_tests.cpp) runs the production request and response code with a fake clock and TLS transport. It covers fragmented I/O, failed handshake and writes, redirects, missing or invalid headers, reconnects and late replies. It also advances a watering job during a stalled read to verify the STOP key and no-flow trip. An actual TLS handshake and peak heap and stack measurements require the board.

The final version uses a 16-bit connection revision only when cloud is enabled. The web task reports at most two transitions per 20 ms loop, so a revision cannot wrap during a five-second exchange. The standard image now costs 16 B more than Optimization 2 with unchanged static RAM. The network image saves 50,880 B of flash and 1,208 B of static RAM. Neither Arduino HTTPClient nor WiFiClientSecure appears in its final map. Both profiles clear the proposed 64 KiB reserve. The network image has 26,928 B above that reserve.

### Optimization 4 · JSON and embedded resources

- Try bounded ArduinoJson parsing and serialization for the captive portal. Measure whether cJSON disappears from the final images. Separately trial build-time minimization of the portal page if the remaining gap warrants it.
- **Tests** exercise Unicode SSIDs, quotes, escapes, malformed input, size limits, full scans, failed joins, recovery, phone setup, QR and no credential leakage. Compare peak memory with the current portal. Verify the shipped page on a phone before release.

#### Portal conversion

Only [EspPortal.cpp](src/EspPortal.cpp) called cJSON in the application. It now shares the pinned ArduinoJson version with the weather parser. The [portal codec](src/PortalJson.h) accepts the two quoted setup fields in either order and caps the request at 768 bytes. It serializes one access point at a time. A failed allocation or incomplete response returns 503. Both final ELF symbol tables contain zero defined cJSON symbols. SDK archive references in the linker maps include discarded sections.

| Versus Optimization 3 | Image savings | Static RAM savings | Free app flash |
| --- | ---: | ---: | ---: |
| Standard | 16,720 B | 20 B | 120,832 B |
| Network | 16,848 B | 20 B | 109,312 B |

For 16 distinct visible networks the previous tree held 65 cJSON nodes at 40 B each, or 2,600 B on the heap before strings and allocator overhead. The ESP32 compiler sizes the new per-item document at 88 B and the reusable encoder at 340 B, both on the stack. Those 428 B exclude driver records, the growing output string and call frames. The separate credential and status documents are 200 B and 136 B respectively. Verify actual peak heap and web task stack margin on hardware.

The smaller reserve is now 43,776 B above the 64 KiB target. Leave the shared portal page unchanged and skip a build-time minifier. Repeat setup on a physical phone and ESP32 before release.

### Optimization 5 · Forecast and display efficiency

- Instrument evaluation counts and rendering time first. Explore a single owner of the accepted forecast, separate pending data and a shared read-only preview. Invalidate on clock, settings, meter, credit, debt, schedule and cache changes. Always recheck the dose at dispatch.
- **Tests** repeat the [seasonal replay](tests/python/test_forecast_season.py), DST, stale and partial windows, early/late rain, stop, reboot and forecast-disabled baseline. Compare claims, litres, saved credit, debt, statistics and TFT screenshots. Require unchanged disabled behavior and no extra flash writes.

#### Measurements

The [virtual controller test](tests/gui_tests.cpp) measures 20 seconds on Home, starting just after boot at 04:59 UTC on a Monday. The next start is 05:00. A 2 mm prediction reduces the 700 L target to 420 L with weather enabled. With weather disabled the target stays at 700 L. Neither case should write settings or statistics. [SIL instrumentation](lib/PumpoMat/src/ForecastMetrics.h) counts window evaluations and scheduled previews and times the drawing functions on the host. Timing varies with host load. Only deterministic counters and behavior are regression checks.

| Change | Evaluations off / on | Preview calculations off / on | Home frames per case |
| --- | ---: | ---: | ---: |
| Before | 0 / 60 | 133 / 153 | 133 |
| One accepted snapshot and current window | 0 / 40 | 133 / 153 | 133 |
| Shared preview on both screens | 0 / 40 | 0 / 20 | 133 |
| Fixed future window within a minute | 0 / 20 | 0 / 0 | 133 |

The application owns the accepted forecast. The refresh service retains its own pending data for validation and retries. Both readers use the current result for the same UTC second. Accepting a new snapshot or changing policy clears that result immediately, even with a paused clock. The [window regression](tests/sil_tests.cpp) checks distinct current and scheduled amounts, replacement at the same UTC second and expiry one second past the six-hour limit.

Home and Next Watering take a read-only reference to the preview published by the controller. Both show saved settings while edits are pending. A change to the claim, settings, calibration, rain balance, debt or snapshot marks the preview for recalculation. Dispatch still evaluates the actual start window and calls `planDose` after the interlock checks.

Ordinary one-second ticks slide the Home window. The scheduled preview is refreshed at minute boundaries, clock corrections, zone changes, forecast status changes and input changes. This avoids redrawing from an outdated prediction while keeping the two time windows separate. The 20-second measurement deliberately crosses no minute boundary.

Each step passed both firmware builds, the statistics bench compile, all 28 CTest targets and 122 Python scenarios. All 22 Home and Next Watering PNGs matched the pre-change files byte for byte after each step. Net cost per profile was 192 B of flash for 536 B less static RAM. The fixed workload performed no extra settings or statistics writes.

Three interleaved runs of the single-owner and final SIL builds measured median total Home drawing time for 133 frames at 4.11 → 3.44 ms with forecasts off and 4.53 → 4.81 ms with forecasts on. The ranges overlap substantially. The calculation counts show the change clearly, but these host timings establish no consistent speedup. Measure actual display and controller timing on the ESP32.

### Optimization 6 · Hardware acceptance and decision

- As soon as hardware is available, capture the checkpoint baseline **before** comparing optimized builds. Record minimum free heap, largest free block, task stack margins and worst loop/STOP latency during boot, display updates, AP setup, TLS, cloud exchange, retries, active pumping and statistics writes. Repeat after a long reconnect cycle. Use a supervised bench.
- Compare identical workloads and build flags. Keep the smallest maintainable set of changes that preserves behavior and meets the reviewed budget. If the target remains out of reach, review build options and feature combinations separately. Any proposed partition change needs a recovery and data migration plan before implementation.

## 4. Review after each phase

| Revision and change | Standard free B | Network free B | Static RAM B, standard / network | Device heap and timing | Verification |
| --- | ---: | ---: | --- | --- | --- |
| f1f20fd baseline | 103,984 | 41,440 | 54,512 / 55,736 | Pending hardware | 25/25 CTest, 122 Python |
| Optimization 1, reporting only | 103,984 | 41,440 | 54,512 / 55,736 | Pending hardware | 26/26 CTest, 122 Python |
| Optimization 2, startup | 103,984 | 41,456 | 54,512 / 55,728 | Pending hardware | 26/26 CTest, 122 Python |
| Optimization 2, shared calendar | 104,128 | 41,584 | 54,512 / 55,728 | Pending hardware | 26/26 CTest, 122 Python |
| Optimization 3, IDF cloud transport | 104,080 | 92,480 | 54,520 / 54,528 | Pending hardware | 27/27 CTest, 122 Python |
| Optimization 3, smaller session counter | 104,112 | 92,464 | 54,512 / 54,520 | Pending hardware | 27/27 CTest, 122 Python |
| Optimization 4, portal JSON | 120,832 | 109,312 | 54,492 / 54,500 | Pending hardware | 28/28 CTest, 122 Python |
| Optimization 5, forecast ownership | 120,720 | 109,200 | 53,956 / 53,964 | Pending hardware | 28/28 CTest, 122 Python |
| Optimization 5, shared preview | 120,736 | 109,200 | 53,956 / 53,964 | Pending hardware | 28/28 CTest, 122 Python |
| Optimization 5, fixed future window | 120,640 | 109,120 | 53,956 / 53,964 | Pending hardware | 28/28 CTest, 122 Python |

Optimization 4 passed the stats flash bench compile. The browser check passed at 390 and 320 pixels, including rescan, incorrect password, hidden network and successful connection. The separate `wifi_portal_json` test exercises the firmware codec directly.

Both Optimization 3 runs also passed the stats flash bench compile. No firmware was uploaded.

For Optimization 2, all four runs (scan helper, restored baseline, startup and calendar) passed both ESP32 builds, the stats bench compile and all 26 CTest targets including 122 Python scenarios. The network gap at the end of Optimization 2 was 23,952 B. The bench was compiled only. Device startup and runtime heap still need hardware verification.

After **each individual change**, run `.\build.ps1 -Release -Test` from SW. Compare both profiles against the previous passing report and the fixed baseline. Save the results before the next build overwrites them. Stop and investigate any failure or unexpected change before continuing. Use `.\build.ps1 -Release -CloseSimulator -Gui` for the final test and local launch.

Keep each experiment independently reversible. Report regressions as well as improvements. Stop when further complexity outweighs the measured benefit.
