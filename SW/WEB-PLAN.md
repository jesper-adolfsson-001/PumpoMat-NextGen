# PumpoMat · Local web application

**[Web 11](#web-11--regression) verified locally.** All 32 Release CTest groups passed, including 123 Python scenarios. The full Edge suite passed with two simultaneous browser sessions on the same simulated controller. Both ESP32 profiles and the statistics bench compiled. The hosted workflow and Web 12 hardware checks remain pending.

**Web 10.1** adds [local login and pairing](#web-101--local-authentication-and-qr-pairing) to the Windows simulator and ESP32. **Milestone 4 · Web 10** packages the [Sprinkl web client](web/index.html) for the ESP32 and adds USB installation, verification and recovery. The ESP32 client uses read-only status and Home capabilities. Full interactive controls remain on Windows. Web 1 provides the shared API on Windows and ESP32. The existing dashboard stays in place. The controller must continue to water, log and accept physical controls with no browser, internet or Railway connection.

**Web 1 verified locally.** All 28 Release CTest targets passed, including 123 Python scenarios. Both ESP32 profiles and the statistics bench compiled. The simulator launched successfully. Physical flash usage under load, heap margins and device behavior remain open for bench validation.

## Architecture

```mermaid
flowchart LR
    LAN[Phone or PC on home Wi-Fi] --> HTTP[Local HTTP adapter]
    Browser[Development browser] --> Qt[Simulator loopback adapter]
    HTTP --> API[Shared versioned API]
    Qt --> API
    API -->|Read| Snapshot[Published controller snapshot]
    API -.->|Future validated requests| Queue[Controller command queue]
    TFT[Embedded controls] --> Core[Controller loop]
    Queue --> Core
    Core --> Snapshot
    Core --> Store[Settings and statistics]
    Remote[Remote browser] -.-> Railway[Future Railway relay]
    Railway <-.->|Device initiates connection| Gate[Restricted device adapter]
    Gate -.-> API
```

- Use one responsive application, served locally without external scripts, fonts or a CDN. Keep navigation, rendering and chart interaction in the browser. Show the connection state, age of the latest response and explicit units. Start with Home, Schedule, Stats and Setup.
- The controller owns calibration, interlocks, dose planning, schedule execution, statistics and all writes. Readers use a snapshot. Never hold a controller lock during socket activity, formatting or filesystem access. Page large histories and bound response sizes.
- The ESP32 and Qt adapters own transport checks. Authenticate before dispatch. Keep the provisioning hotspot, browser session and cloud identity separate. The simulator stays on loopback by default. Phone testing needs a separate, explicit time-limited LAN opt-in.
- Local HTTP provides no transport encryption. Keep the ESP32 on an isolated trusted LAN. Keep credentials out of logs, shared pages and query strings. The single-use ticket lives in a URL fragment until the client removes it. Remote access requires a separate protected transport.
- Start with one outstanding poll per client, back off on failure and stop background polling on hidden tabs. Disable actions when disconnected, stale or unready. Never retry a start after an ambiguous response. Reconcile with the controller first.

## Web 1 contract

[Shared GET dispatcher](lib/PumpoMat/src/Network.cpp) · [ESP32](src/EspNetwork.cpp) · [Qt](desktop/NetworkHost.cpp) · [Existing commands and setup](NETWORK.md#rest-contract)

| Method and path | Result |
|---|---|
| `GET /api/v1/info` | `{"apiVersion":1,"features":["status","home"],"statusMaxBytes":1855}` |
| `GET /api/v1/status` | Same fields as `GET /api/status`, plus the Web 3 `home` object. |
| `GET /` | Existing public dashboard shell, with no embedded key. |

Send the session token in `X-PumpoMat-Key` for authenticated API requests. Web 10.1 supersedes the original key flow. The simulator adds watering, schedule, weather, stats, setup and alerts on loopback.

Read info first. Require the supported major version and check each feature before using it. Ignore unknown additive fields. Breaking changes require a new versioned path. Responses are JSON with caching disabled. The status limit excludes the terminating byte. A missing required session or invalid token returns 403, unknown authenticated routes return 404 and serialization overflow returns 500 with `{}`. An offline simulator can return 503. A disconnected device can time out. A successful read with `ready=0` does not authorize operation.

| Status group | Interpretation |
|---|---|
| Clock and readiness | `ready`, UTC Unix seconds (`utc=0` when unsynchronized), `zone` and `offsetMinutes`. The forecast location can have its own clock. |
| Inputs and outputs | Numeric flags 0 or 1 for supply, float contacts, trips, meter enables, rearming, pump and valve commands. A command is not proof of flow. `tankPercent=-1` means unknown. |
| Water and schedule | `requestedLitres`, `deliveredMl`, `runLimit` in litres, `rainCreditMl`, meter totals in mL and cumulative pulses. `nextDay` counts local calendar days from the Unix epoch, `nextMinute` counts minutes after midnight. Use `nextOutcome` before displaying a preview. `nextRainMl` represents applied rain credit. |
| Alerts and jobs | Space-separated `activeAlerts`, `latestAlert`, `manualStatus`, and numeric mode flags. Respect controller availability and interlocks. |

The [socket test](tests/network_tests.cpp) lists required fields and types. Browser clients must avoid arithmetic on counters beyond JavaScript's safe integer range. Do not infer missing forecast, time or level data from zeros.

For future writes define a request ID, expiry, expected settings revision and completion status. Reject stale edits and duplicates, preserve STOP priority and recheck interlocks in the controller loop. HTTP 202 only confirms queueing. The existing POST routes keep their original semantics during migration.

### Proposed API expansion

Keep the snapshot small. Each adapter advertises only capabilities it implements and authorizes. Shared capabilities must use the same controller logic. These routes are proposals for later phases.

| Resource under `/api/v1/` | Reads | Changes |
|---|---|---|
| `status` | Current snapshot, later flow rates, depth and freshness | None |
| `watering` | Active job, source, progress and result | Confirm a bounded dose, stop |
| `schedule`, `rain` | Saved parameters, debt and controller-calculated preview | Validate and save a revision together with its dependent fields |
| `weather` | Forecast blocks, location time, fetch state and thresholds | Refresh or save settings |
| `stats`, `alerts` | Bounded periods and alert history | Acknowledge alerts, require local confirmation to erase history |
| `setup` | Redacted settings, sensor and interlock states | Scoped local maintenance only |

Keep configuration secrets write-only. Never relay a user-provided path to the legacy POST handler. The existing optional cloud command exchange predates these rules and needs a separate review before reuse.

## Web 2 simulator shell

Follow the [connection instructions](NETWORK.md#sprinkl-web-app-on-windows). The Qt build embeds the four public files from the web directory. The simulator serves only those files under /app/ and keeps the original dashboard at /. The web password is separate from Wi-Fi credentials and the temporary phone portal key.

The [browser client](web/app.js) discovers the API version before reading status. Navigation uses local fragment links. Home, Schedule, Stats, Forecast and Setup use the capabilities advertised for the current connection. Home shows controller state, Schedule reports the next preview, Stats shows current counters and Setup shows selected settings. Web 4 adds confirmed watering on Home. Web 5 adds reviewed edits on Schedule. Web 6 adds the forecast chart and weather settings in Forecast. Web 7 adds read-only history alongside the current meter readings.

An active tab requests a fresh status two seconds after the previous request finishes when idle. Watering progress uses a shorter interval. Requests time out after six seconds. Failed polls leave the last reading visible with a warning and retry after 4, 8, 16 and then 30 seconds. Reconnection checks API compatibility again. A rejected key or incompatible version returns to the connection screen. Hiding the tab stops polling. A same-tab reload keeps the fragment and reconnects with fresh info and status reads. On pagehide outside the back-forward cache, the app transfers only a verified session token and timestamp through sessionStorage. Startup removes that entry immediately and accepts it only for a reload within 30 seconds. A handoff left by navigating elsewhere may remain in tab storage until the next app load or tab close. Disconnect before leaving a shared browser. Optional remembered sessions use localStorage. Edits, tickets and commands are never restored.

The standard network_loopback target checks asset availability, authentication and unknown paths. For the additional browser test run the following from SW after a Release build on Windows with Edge installed.

    uv run tests/web_shell.py

This standalone [Playwright test](tests/web_shell.py) starts a separate loopback simulator on an ephemeral port with simulated internet disabled. It checks desktop and narrow layouts, all tabs, wrong keys, incompatible API, disconnect, refresh, visibility changes, retry, credential handling and unexpected requests. Screenshots go to build/web-test. The first run needs the pinned test dependency from uv. [Web 11](#web-11--regression) runs the suite in CI.

## Web 3 live Home

The simulator and ESP32 publish the same readings in one snapshot. Only the local versioned status route adds the `home` object. Legacy dashboard and cloud payloads retain their original 1,536-byte buffer. The v1 response uses a 1,984-byte buffer including its terminator. The last scheduled event includes its local day, minute, outcome, volume in mL and historical depth in hundredths of a millimetre. Manual watering leaves this record unchanged. The browser requires both status and home capabilities and reuses its one existing poll. No additional forecast fetch, storage write or watering request is involved.

| Field in home | Meaning |
|---|---|
| `usableMl` | Usable float-to-float capacity in mL. Zero means unset. The browser estimates litres from the same rounded percentage shown on the TFT. An unknown level shows a diagonal blue triangle with a question mark without a volume estimate. |
| `inletRate10`, `outletRate10` | Tenths of L/min from the controller. A disabled meter uses calibrated timing while commanded. Mark those rates as estimates. Show the meter fault instead of a misleading zero on flow loss. |
| `credit10` | Current credit in tenths of a millimetre. |
| `localMinute` | Controller minute of day. A missing or stopped clock gives -1. |
| `forecastHours`, `forecastState`, `forecastUm` | Qualifying liquid precipitation in micrometres over the current lookahead. A valid dry forecast is ready with 0. Off, clock, missing, stale, incomplete or invalid data carry -1. |
| `nextDepth100` | Hundredths of a millimetre for the controller's next planned litres, using the configured watering area. Only show an amount for deliver or limited decisions. |

The controller computes a fresh forecast for the Home window and separately previews the scheduled window. The browser never subtracts the Home forecast from a scheduled dose. The header shows controller time and current activity. Active alert IDs are paired with descriptions. A connection failure keeps the last snapshot visible with a warning and age.

The TFT tests compare empty, 65% and full levels, meter pulses, missing flow, credit, forecast validity, lost clock and the next dose. The browser fixture uses measured inlet pulses to reach 156 of 240 L. A 1 mm credit and 2 mm of qualifying forecast leave 280 L (2 mm) in its scheduled preview. Browser tests also inject exceptional snapshots for rendering checks, bound the polling frequency and check that the next dose fits above the phone navigation at 390 by 780 pixels.

## Web 4 · Water now

Use the [local web app](NETWORK.md#sprinkl-web-app-on-windows). Only the simulator's IPv4 loopback adapter advertises watering. Both targets publish the manual default, the effective whole-litre limit and a pending flag inside `home`. The default comes from the saved TFT amount. A web dose leaves that setting unchanged. Timed doses respect the same 30-minute pump-time cap as the controller.

Watering POSTs require an operator session and matching Origin. Browser disconnect revokes the session. Each review grants one confirmation for at most 30 seconds of real time, regardless of simulation speed. Reboot, changes in manual eligibility, a different review, STOP or cancellation invalidate it. Keep new writes disabled on the ESP32 until protected local access is available. The legacy dashboard and cloud contract remain unchanged.

| POST under `/api/v1/watering/` | Behavior |
|---|---|
| `review/metered/{litres}` or `review/timed/{litres}` | Validate on a copy of the controller snapshot. Return the amount, mode, request ID and expiry. No output or queue change. |
| `start` | Supply the ID in `X-PumpoMat-Request`. Consume it before rechecking mode, limits, availability and the shared manual command gate. A 202 queues one request. |
| `cancel` | Revoke the matching review without touching an active job. |
| `stop` | Clear any review and supersede a pending dose or stop an active job or rain pump-out. An idle controller rejects it. |

The firmware loop still arbitrates TFT inputs and interlocks. A browser must observe status before displaying a start as active. During a job the client polls every 750 ms after each response and shows delivered or estimated litres, refill and stop checks on every tab. The controller continues if the tab closes. Failed acknowledgements trigger status reconciliation without automatic resubmission. A disconnected browser cannot guarantee a stop. Use the controller STOP key if the link is lost.

The loopback suite checks invalid litres, origin and key rejection, duplicate confirmations, cancellation, expiry, TFT conflicts, reboot, refill, interlock loss and STOP priority. The browser suite runs isolated metered and timed controllers, drops an accepted start response, tries a double submission, rejoins an active job, stops from another tab and verifies timed completion.

## Web 5 · Schedule and rain

The [Schedule editor](NETWORK.md#schedule-and-rain) is available on Windows loopback. The controller evaluates drafts with the same local calendar, forecast window, credit ageing, debt rules and dose planner as the TFT. Only a successful write changes the running settings. Weekly edits clear debt. Changes to rain policy or the run limit alone preserve it. Calibration, watchdogs, weather and the inactive pump-out setting stay unchanged.

| Route | Contract |
|---|---|
| `GET /api/v1/schedule` | Read saved settings, revision, outlet mode and current debt in mL. |
| `POST /api/v1/schedule/review` | Pass the complete flat settings object plus revision in `X-PumpoMat-Settings` (up to 1,024 bytes of JSON). Return the next controller decision, deductions, carry and warnings with a single-use ID. |
| `POST /api/v1/schedule/save` | Pass the ID in `X-PumpoMat-Request`. Consume the ticket, check freshness and require an idle controller on Home before saving. |

Monday is bit zero of the days mask. The start minute is local. Weekly targets use whole litres or tenths of a millimetre. Areas and depth settings use tenths, retention uses permille and zero disables pump-out. The browser converts units for display.

Both writes require a matching Origin and all requests require the operator session. A new review replaces the previous ticket. A ticket expires after 30 real seconds. Reboot, saved configuration changes and a new schedule claim invalidate older drafts. A lost acknowledgement requires reloading saved settings. The browser never retries a write. A full tank must still pass the 500 ms float qualification and normal interlocks when pump-out is enabled without a physical Save key.

Loopback SIL covers invalid values, authorization, stale drafts, failed storage, reboot, a 602 L preview versus dispatch, the spring DST gap, debt clearing and one-shot full-tank activation. Browser tests cover narrow and desktop layouts, metered and timed confirmation, cancellation, concurrent tabs and reloading saved values.

## Web 5.1 · Tank display

Home uses an inline cylindrical SVG tank. The fill follows the controller percentage. The H and L markers match the TFT. A wet high float opens its contact and a wet low float closes its contact. Green means wet and white means dry. When the exact level is unknown, the diagonal triangle appears only if the low float is wet and the high float is dry. A missing supply or conflicting contacts turn both markers amber and suppress the triangle. The text identifies the reason and omits litres. Only positive metered flow without a meter fault lights up the respective pipe. Stale readings suppress flow indicators. Reduced motion removes level transitions, ripples and moving dashes.

The browser suite exercises 0%, 25%, 65%, 100%, unknown and meter faults, along with measured and timed flow. This change uses existing status fields and adds no firmware or API requirements.

## Web 6 · Open-Meteo

Select **Forecast** in the navigation bar or follow the arrow on Home. The chart uses the same controller snapshot, six-hour blocks and probability threshold as the TFT. Each row gives the local interval, qualifying and total rain in mm and peak hourly probability. The controller calculates each endpoint independently so local time jumps and fractional offsets work even if the browser is elsewhere. Replay data without a location clock uses controller time. The controller continues to use the separate scheduled window for dose planning.

| Loopback route | Behavior |
|---|---|
| `GET /api/v1/weather` | Authenticated settings, source, provider status, refresh availability, cache age and up to 16 blocks. Times are local wall-clock seconds, depths are micrometres. The saved coordinates appear only in this dedicated local response among the v1 reads. |
| `POST /api/v1/weather/review` | Send the revision, enabled flag, signed latitude and longitude in millionths of a degree, hours and minimum POP in the settings header. Both coordinates may be null when disabled. |
| `POST /api/v1/weather/save` | Confirm the one-use review ID within 30 seconds. Recheck source, revision and idle state. Successful changes invalidate cached weather and pending replies. |
| `POST /api/v1/weather/refresh` | Supply the current revision in the request header. A 202 queues a refresh of the active provider. The next reads show the result. |

Writes share the schedule origin and key checks. Live consent and source selection stay in the Windows simulator. Sprinkl keeps coordinates out of its own URL and browser storage. The optional Google Maps link opens a separate tab with the selected coordinates in the destination URL. Forecast previews the draft, while Schedule uses the saved location. No map assets are embedded. A valid cache remains visible when offline. Stale or incomplete data has no bars. Tests cover time changes, a 45-minute offset, offline refresh, threshold filtering, invalid and conflicting edits, failed storage, source controls and clearing location data on disconnect.

## Web 7 · Statistics

The [Stats tab](NETWORK.md#statistics) reads committed history through the same StatsView and StatsHistory used by the TFT. Each authenticated local GET uses its own view. Browsing leaves the panel selection, queued events and storage untouched. The browser reloads the selected page periodically while Stats is visible. Changing metric, selected bar or unit reuses the page.

| GET route | Retained periods | Page numbers, newest page first |
|---|---|---|
| `/api/v1/stats/day/0` | 7 local days | 0 |
| `/api/v1/stats/week/{page}` | 52 Monday-based ISO weeks | 0–6, eight per page with four on the oldest page |
| `/api/v1/stats/month/{page}` | 12 calendar months | 0–1, six per page |
| `/api/v1/stats/year/0` | Current calendar year to date | 0 |

Bars are chronological within each page. Volumes in mL and depths in micrometres preserve historical areas and per-source estimate flags. Lawn depth combines estimated rainfall, rain pump-out, scheduled and manual watering. The watering chart includes saved water. Saved share divides saved volume by scheduled delivery plus saved volume. Weekly lawn water shows the configured target and, when coverage permits, the mean of the last four completed weeks on the latest page.

Missing activity, partial periods, coverage gaps, pending writes and storage problems have separate indicators. The controller returns no bars if the clock or history is unavailable. SIL tests cover year boundaries, all weekly pages, a damaged record, estimates, gaps, a write between reads and a read during scheduled watering. Browser tests use synthetic records to verify browsing, units, saved share, YTD and responsive layouts.

## Web 8 · Setup and alerts

[Setup](NETWORK.md#controller-and-alerts) runs on the Windows loopback adapter. An operator session protects settings reads. Writes also require a matching Origin, a running simulator and an idle controller on Home. The controller owns validation, persistence, alert state and all actuator decisions.

| Local route under /api/v1 | Contract |
|---|---|
| GET setup | Current settings revision, display, meters, tank span, timings, protection limits and TFT state. Excludes credentials and location. |
| POST setup/review and setup/save | Submit all setup fields and the revision using X-PumpoMat-Settings. Confirm the server candidate with X-PumpoMat-Request within 30 seconds. The ticket is bound to the resource and revision and consumed on save. |
| GET alerts | Up to 16 newest events with local time or uptime, code, status and available action. |
| POST alerts/ack | X-PumpoMat-Request identifies one event at one log revision and boot. Use the same eligibility and acknowledgement as the TFT. |
| POST setup/calibrate, setup/clear-rain, setup/clear-stats and setup/factory | Pass the current settings revision in X-PumpoMat-Request. HTTP 202 opens a prompt on the TFT. Only local buttons can start calibration or confirm a reset. |

The browser displays litres and submits whole millilitres for usable tank volume. Meter constants use pulses per litre and timings use milliseconds per litre. The review highlights timed scheduling, pump-out mode and an unlimited rain pump duration. Reload saved values after concurrent edits.

Unanswered prompts expire after 30 controller seconds. A short input guard consumes a key already in motion. Scheduled watering and automatic pump-out take priority over an unanswered prompt. Once the operator takes over, normal TFT rules apply.

The SIL suite exercises failed persistence followed by reboot, stale and cross-resource requests, dismissal and replay, calibration cancellation, prompt expiry, a scheduled start, separate physical confirmation for erasing statistics and retention after factory reset. Edge tests cover invalid input, review cancellation, save and reload, maintenance cancellation and layouts down to 320 pixels.

## Web 9 · Access and Dev.Mode

[Connection and local authorization](NETWORK.md#browser-access-and-devmode) use the Windows Network dialog and the simulated TFT. Access remains IPv4 loopback only. Web 10.1 replaces both role keys. Only the controller can operate Dev.Mode. Accepted watering continues independently.

| Role | Allowed operations |
|---|---|
| Viewer | Info, current status and bounded statistics. No POST, configuration, location or diagnostic access. |
| Operator | Viewer operations, reviewed changes, local maintenance prompts and STOP. Setup shows Dev.Mode status. |
| Local operator | Manage pairing, password and sessions, enter Dev.Mode and confirm maintenance on the TFT. |

Windows checks the Host and session, rejects mismatched Origins and requires exact Origin for every POST. Info returns the role and its feature set. Both the simulator and ESP32 leave Dev.Mode entry, rearm and direct pump and valve controls to the TFT. Browser Setup reports the current mode. Neither HTTP adapter exposes a diagnostics command route. The general STOP command remains available. The simulated cloud exchange accepts only STOP and zone changes.

The SIL tests check that browser requests cannot control Dev.Mode even while the controller is in a test. The browser suite verifies that Setup displays the active state and offers no test controls.

## Web 10 · ESP32 assets

[USB installation and recovery](NETWORK.md#esp32-sprinkl-assets) use the existing LittleFS volume. The [PlatformIO hook](tools/web_build.py) builds the four local files in fixed order and pins the exact bundle size and SHA-256 digest in the firmware. The compressed payload stays outside the OTA slots. Both OTA partitions and the existing statistics layout are unchanged.

- The binary manifest starts with PMWEB, format 1, API 1 and a reserved zero byte. Four little-endian 32-bit sizes describe independent gzip streams for HTML, CSS, JavaScript and SVG. The last 32 bytes hold SHA-256 over the manifest and compressed bytes. Only the firmware-pinned digest can be served. A changed bundle requires a matching firmware build.
- [WebAssets](src/WebAssets.cpp) selects a matching current or previous release at boot. It validates the manifest, bounds, exact EOF and digest before use. The HTTP adapter uses four fixed paths, explicit MIME types, gzip, Content-Length and no-store. Long transfers use 512-byte chunks outside the controller task. The original dashboard at / is independent of LittleFS. The setup hotspot stays separate.
- The optional serial loader runs after the intro, before Wi-Fi and watering start. A normal boot does not wait for USB. A matching request checks free space, reclaims only an abandoned stage, writes and syncs the candidate, then verifies the stored bytes. Rename preserves a validated current bundle as prior before publishing the stage. A reset between renames can still select prior. Staging files are never published. No whole-partition upload or formatting of a nonblank volume is used.
- The installer caps each package at 96 KiB. The preflight accounts for the rounded new file, 8 KiB allocation allowance and a provisional 128 KiB reserve in addition to existing usage. The measured 33,993-byte package requires 176,128 free bytes under this rule. Two complete bundles occupy 67,986 payload bytes and a third during staging brings that to 101,979 bytes before allocation overhead.
- Local tests cover packaged byte parity, USB framing, API mismatch, insufficient space, interrupted writes and renames, corruption, recovery, rollback, short transfers, response metadata, version changes and retained history. Edge loads the gzip streams using a loopback fixture with ESP32 capabilities. Physical USB, LittleFS power cuts and free space, network latency and heap measurements remain Web 12 bench work.

## Web 10.1 · Local authentication and QR pairing

- Setup → Connectivity → Web access controls the server, password requirement, password reveal, pairing, password generation and session revocation. The simulator listens on loopback. On hardware the operator enables the server locally on a trusted LAN. The Wi-Fi setup portal and the cloud have separate credentials.
- Generate a 16-character password with system randomness. Store the controller configuration in ESP32 NVS or a per-user DPAPI file on Windows. The TFT can reveal the password, so use a unique device password. Replacing it requires local confirmation or an authenticated browser session and the current password.
- Password protection off gives anonymous visitors read-only access. Remove the separate viewer key. Operator actions continue to require authentication. Dev.Mode remains local.
- The QR contains a random single-use fragment with a two-minute lifetime. Remove the fragment before sending the pairing request. Do not include the password in a URL. A fresh code invalidates its predecessor.
- Keep a bounded table of eight sessions. A normal login lasts 30 minutes. Remembering a browser is optional for up to 30 days. Controller restart, local revocation and password changes invalidate sessions. Reload checks access again and never submits a pending action.
- Test the policy with deterministic clocks and storage failures, the TFT with simulated keys, the HTTP adapter with loopback requests and the browser with password, pairing, reload and revocation journeys. Board and phone checks remain part of Web 12. Coverage includes web_access, wifi file recovery, network_loopback and tests/web_shell.py.

## Web 10.2 – Location & Time

Historical design. [Web 10.4](#web-104--time-zone-simplification) supersedes the menu placement and independent lookup.

- Keep UTC as the clock source. Use a single saved controller zone for Home, scheduled starts, daily rain, local history boundaries and alerts. Forecast blocks still describe the forecast site. Existing controllers keep their previous clock behaviour until configured.
- In Setup, edit the location and select Automatic or a named manual zone. Preview coordinates in Maps. Show the effective zone, local clock, UTC offset, daylight saving and detection status. Use reviewed settings saves and reject stale drafts.
- Automatic uses a validated Open-Meteo response for the saved coordinates. With forecast deductions off, request only a time zone lookup, then stop. Never publish lookup rain as credit. The simulator requires an explicitly selected live source. Preserve the previous clock while offline or pending. Clearing an automatic location restores Stockholm. Manual selection works offline without coordinates.
- Store the IANA name with the controller settings. Use the pinned 2024–2040 rules offline, including fractional offsets, spring gaps and repeated hours. Preserve dated records and the last watering claim. Do not replay missed starts after a zone change. If a change lands on the scheduled minute, record a missed start through the existing claim path.
- SIL checks cover lookup with forecasting off, stale responses, restart, disabled networking, manual override, invalid zones, clock transitions, duplicate watering protection, historical dates and browser review. Build both ESP32 profiles and run the desktop suite. Physical clock and NVS checks remain bench work.

## Web 10.3 – ESP32 flash layout

The local checkpoint `web-10.2-before-repartition` preserves the previous layout. [pumpomat-4mb.csv](pumpomat-4mb.csv) applies to the production, network check and statistics bench profiles. Each OTA slot gains 384 KiB. Both remain bootable and use 64 KiB aligned offsets. LittleFS retains the `spiffs` label used by the ESP32 adapter.

| Region | Start | Size |
|---|---:|---:|
| Bootloader and partition table area | 0x000000 | 36 KiB |
| NVS | 0x009000 | 20 KiB |
| OTA selection | 0x00E000 | 8 KiB |
| Application 0 | 0x010000 | 1,664 KiB |
| Application 1 | 0x1B0000 | 1,664 KiB |
| LittleFS for history and web files | 0x350000 | 640 KiB |
| Core dump | 0x3F0000 | 64 KiB |

**Deployment** requires a [fresh USB install](NETWORK.md#fresh-esp32-installation) on the empty development board. The second slot overlaps the former filesystem. Neither a normal firmware update nor controller Factory reset changes the table. No in-place migration is provided. Reverting to the previous layout also requires a clean installation with matching firmware, table and web assets.

**SIL and build checks** validate the compiled table, checksum, slot alignment, boundaries, storage label and image fit. Test the capacity budget with retained weekly history and three web bundles. Exercise staging, rollback and recovery using the storage tests. Verify the real free space and flash behaviour on hardware before relying on the reserve.

**Measured on the Web 10.3 build**

| Profile | Image | Slot used | Free per slot | Growth before 64 KiB reserve |
|---|---:|---:|---:|---:|
| watercontroller | 1,239,520 B | 72.74% | 464,416 B | 398,880 B |
| network_check | 1,241,952 B | 72.89% | 461,984 B | 396,448 B |

The storage test budgets 55 four-KiB blocks for 54 weekly records plus one temporary replacement, 192 KiB for two prior packages at the 96 KiB limit, and 172 KiB for the current installation including reserve and allocation allowance. That leaves 56 KiB in this model. Three maximum-size bundles are **not** guaranteed to fit with these margins. The installer checks actual free space before staging. Use the bench to measure metadata and fragmentation on the device.

## Web 10.4 – Time zone simplification

This supersedes the Web 10.2 lookup policy. The clock is under **Setup → Time zone** on the web and **Setup → Display & time → Time zone** on the TFT. The factory default is Manual, Europe/Stockholm. Manual opens at the current zone and works offline. The picker offers Africa, America, Antarctica, Arctic, Asia, Atlantic, Australia, Europe, Indian, Pacific and UTC. Preserve other names for saved records and forecast detection. The TFT retains the current region, initial and city until Next changes the selection. Location is available only with Open-Meteo on and saved coordinates. Explain how to enable it when unavailable.

**Forecast → Open-Meteo** owns coordinates, map preview, watering forecast switch, lookahead and probability. Location uses the zone from a validated forecast for the current settings. Keep the current zone until a result is available. Simulated weather without zone metadata cannot detect a location. There is no separate time zone request.

Turning off forecasting or forgetting coordinates switches Location to Manual while preserving the effective zone. Older disabled automatic configurations follow the same rule on load. Re-enabling forecasts leaves Manual selected. Keep the existing calendar, history and duplicate-start safeguards.

**SIL verification** covers no requests when disabled, migration and restart, rejection of unavailable Location mode, delayed and stale replies, manual override, independent settings saves, TFT navigation and browser controls. Run the complete release and ESP32 build checks.

**Web 10.4 measurement.** The controller uses 1,240,448 bytes (72.80%) with 463,488 bytes free per OTA slot. The network check uses 1,242,896 bytes (72.94%). The compressed web bundle is 33,993 bytes.

## Web 11 · Regression

After a Release build, run `uv run tests/web_shell.py --regression-only` in SW to isolate the shared-controller journey. Omit the flag for the full Edge suite. The fixture uses its own simulator process, ephemeral loopback port and test credentials.

1. Sign in from a 390 × 844 touch viewport and a 1280 × 900 desktop with separate sessions on one controller.
2. Hold a phone status request for five seconds of browser time. Verify that no second poll starts while the first is outstanding.
3. Disconnect and recover three times. Check the last tank reading, disabled watering controls, 4/8/16/30-second retry sequence, capability discovery and recovery without writes.
4. Advance the phone clock through ten minutes of idle polling. Each of the 300 intervals must produce exactly one status read. HTTP and the controller run in real time. Resume the phone clock before interacting with the TFT.
5. Review a brightness change on desktop. Request the Clear Statistics prompt from the phone and leave it unconfirmed on the simulated TFT. Verify that the desktop save returns HTTP 409 and reloading restores the saved brightness.

The [Windows workflow](../.github/workflows/build.yml) runs the full browser suite after CTest and before packaging. Browser failure blocks packaging. Look for **Sprinkl browser checks** and the compressed package sizes in the job summary. The **web-screenshots** artifact contains fixture screenshots. **firmware-size** records flash and static RAM. Hosted verification requires a GitHub Actions run. Physical phone and device checks remain in Web 12.

## Memory and storage

Baseline from milestone 3 (`a9772fa`). Both builds originally used two 1,310,720-byte slots. Web 10.3 increases both to 1,703,936 bytes. Budget against the smaller slot and review both builds at every phase.

| Profile | Image B | Static RAM B | Free per slot B | Growth before 64 KiB reserve B |
|---|---:|---:|---:|---:|
| watercontroller | 1,201,616 | 54,012 | 109,104 | 43,568 |
| network_check | 1,213,136 | 54,020 | 97,584 | 32,048 |

**Web 1 measurement.** The default image grew by 16 bytes to 1,201,632 bytes. The network check grew by 224 bytes to 1,213,360 bytes. Static RAM was unchanged. This leaves 43,552 and 31,824 bytes respectively before the reserve. Use the smaller figure when planning web features. The default build can omit code gated by a private key.

**Web 3 measurement.** The default firmware is 1,202,112 bytes with 54,108 bytes of static RAM. The network check is 1,214,320 bytes with 54,116 bytes of static RAM. This leaves 43,072 and 30,864 bytes before the respective 64 KiB reserves. The increased HTTP stack buffer still needs hardware validation.

**Web 4 measurement.** The default image is 1,202,144 bytes and the network check is 1,214,496 bytes. Static RAM grew by 16 bytes for each build. Growth before the reserve is 43,040 and 30,688 bytes respectively.

**Web 5 measurement.** Default firmware uses 1,202,192 bytes and the network check uses 1,214,576 bytes. Static RAM is unchanged. The remaining space above the 64 KiB reserve is 42,992 and 30,608 bytes respectively. The Schedule editor and routes are bundled only in the Windows simulator.

**Web 6 measurement.** The default firmware remains at 1,202,192 bytes. The network check uses 1,214,640 bytes with 30,544 bytes above the 64 KiB reserve. Static RAM is unchanged. Chart serialization and web editing are simulator-only.

**Web 7 measurement.** Default firmware uses 1,202,208 bytes and the network check uses 1,214,656 bytes. The smaller remaining budget above the 64 KiB reserve is 30,528 bytes. Static RAM is unchanged. The web history API runs on the Windows simulator only.

**Web 8 measurement.** Default firmware remains at 1,202,208 bytes. The network check uses 1,214,672 bytes with 30,512 bytes above the advisory 64 KiB reserve. Static RAM is unchanged at 54,124 and 54,132 bytes respectively. The full browser assets and maintenance routes are still simulator-only.

**Web 9 measurement.** Both firmware sizes and static RAM measurements are unchanged from Web 8. The access changes run on the Windows simulator. The network check still has 30,512 bytes above the advisory reserve.

**Web 10 measurement.** The default image uses 1,202,672 bytes of flash and 54,156 bytes of static RAM. The network check uses 1,219,744 and 54,188 bytes respectively. The latter leaves 90,976 bytes in the application slot, or 25,440 above the advisory 64 KiB reserve. Measure the private configuration separately before deployment.

**Web 11 measurement.** The browser tests and CI changes leave the Web 10.4 firmware, static RAM and web package sizes unchanged. All figures below are bytes.

| Profile | Firmware | Free per slot | Static RAM | Compressed web package |
| --- | ---: | ---: | ---: | ---: |
| watercontroller | 1,240,448 | 463,488 | 55,044 | 34,003 |
| network_check | 1,242,896 | 461,040 | 55,052 | 34,003 |

The [size report](tools/firmware_size.py) reads both generated partition tables and reports growth budget and shared LittleFS capacity in JSON and Markdown. The reserve is advisory. The network check uses dummy credentials and must never be flashed. Measure a real deployment profile before shipping.

- The `spiffs` partition holds LittleFS and has 655,360 bytes total as of Web 10.3. [StatsStorage](lib/PumpoMat/src/Stats.h) allows 54 current weekly records of up to 542 bytes each with [ET₀ 7](ET0-PLAN.md), or 29,268 bytes of payload plus a temporary replacement. Legacy files, metadata, block allocation, fragmentation and recovery space also consume storage.
- Free capacity remains unmeasured. Use the [statistics bench](STATS-PLAN.md) on an isolated board with full retention. Reserve room for safe weekly replacement and interrupted updates. Measure compressed web assets and both old and staged bundles before approving filesystem deployment.
- Use a dedicated web directory with a versioned manifest and an atomic switch after validation. Never upload a whole filesystem over user data. Keep an embedded recovery page and a compatible fallback for firmware rollback. If space is insufficient, reduce assets before considering a partition change.
- Static RAM excludes stacks, heap, display buffers and TLS. Measure minimum free heap, largest allocation, stack margins and STOP latency with simultaneous browser traffic, weather refresh and history writes on hardware. Avoid overlapping TLS sessions.

## Implementation and verification

Every phase extends automated SIL coverage. Run the full Release suite and compare both firmware profiles before moving on. Use deterministic mock services in CI. Keep physical checks separate from simulation results.

| Phase | Deliverable | SIL acceptance |
|---|---|---|
| **Web 1 · Foundation** | Memory audit, version discovery and read-only snapshot. | `firmware_size_tests` checks reserve and partition parsing. `controller` checks bounded serialization and pending STOP. `network_loopback` checks authentication, version, schema, legacy parity, active watering, unsupported routes, Wi-Fi loss and offline internet. |
| **Web 2 · Application shell** | Mobile navigation, connection screen, API adapter and simulator asset serving. | Browser tests exercise narrow and desktop layouts, wrong keys, unsupported versions, refresh, reconnect and offline assets. Verify no external requests or saved secrets. |
| **Web 3 · Home** | Tank, rates, outputs, alerts, rain credit, forecast and next dose. | Compare snapshots against TFT and simulated meters through empty, full, missing sensor, stale forecast and lost clock cases. Bound polling and mark stale data. |
| **Web 4 · Water now** | Confirmed metered or timed watering, live progress and STOP after local authorization is ready. | Test invalid amounts, duplicate submission, concurrent TFT start, disconnect after acceptance, refill, interlock trip, STOP and reboot without replay. |
| **Web 5 · Schedule and rain** | Edit weekly schedule, limits, automatic pump-out, credit and debt settings. | Compare preview with dispatch. Cover stale edits, invalid ranges, save failure, reboot, DST and enabling pump-out on an already full tank. |
| **Web 5.1 · Tank display** | Cylindrical gauge, triangular unknown level and measured flow indicators. | Check level states, narrow layouts, flow sources and reduced motion. |
| **Web 6 · Open-Meteo** | Location, lookahead, POP, refresh and six-hour forecast. | Replay local-time transitions, fractional offsets, missing coverage, stale cache, location changes and offline operation. Compare eligible amounts to the TFT. |
| **Web 7 · Statistics** | Browse daily, weekly, monthly and YTD history with bounded queries. | Compare to stored totals across year boundaries, gaps and corruption. Check paging, read-only navigation, estimated flags and simultaneous logging. |
| **Web 8 · Setup and alerts** | Alerts, controller settings and supervised maintenance. Keep destructive actions locally confirmed. | Test alert acknowledgement, invalid edits, calibration cancellation, power loss during save, separate clear-history confirmation and factory reset retention. |
| **Web 9 · Access and Dev.Mode** | Operator and viewer access, expiry, revocation and controller-only diagnostics. | Verify denied operations have no effects. Cover session expiry, wrong origin, lost connection, controller-only operation and STOP priority. |
| **Web 10 · ESP32 assets** | Compress, stream and atomically install compatible assets within measured storage limits. | Use filesystem fixtures for insufficient space, interrupted staging, corrupt manifests, recovery, history preservation and rollback. Check response types and cache invalidation. |
| **Web 10.1 · Local authentication and QR pairing** | Persistent local password, optional anonymous read-only access, one-use TFT pairing, session management and password changes. | Verify reboot persistence, failed saves, wrong passwords, throttling, expiry, QR replay, revocation, role restrictions and browser reload. |
| **Web 10.2 · Location & Time** | Shared controller clock, automatic detection, manual zones and offline persistence. | Clock, scheduling, storage, transport and browser checks. |
| **Web 10.3 · Flash layout** | Two 1,664 KiB OTA slots and 640 KiB LittleFS. | Validate generated partitions, firmware fit, web staging and storage headroom. |
| **Web 10.4 · Time zone simplification** | Manual or Location in Setup. Use the normal forecast for detection. | Disabled, restart, manual override, controller and browser tests. |
| **Web 11 · Regression** | Automate browser journeys in CI and record resource changes. | Run phone and desktop flows against the same simulated controller, exercise slow links, repeated reconnects, long polling sessions and TFT conflicts. Run all existing suites. |
| **Web 12 · Hardware** | Supervised device and phone validation, then release review. | Reproduce each bench scenario in SIL first. Repeat on hardware with isolated outputs, measure heap and latency, verify network loss, power interruption, asset recovery and retained history. Record hardware evidence separately. |

## Later milestones

**[Milestone 5 · Local Wi-Fi deployment](OTA-PLAN.md).** Require local authorization, authenticated firmware, an idle controller, preserved settings and statistics, and a supervised rollback check. Keep direct GitHub installation deferred.

**Milestone 6 · Railway.** Start with a restricted reverse tunnel for API calls. Railway serves the same web bundle, signs users in and checks which devices and operations they may access. The device opens an authenticated outbound encrypted connection. No inbound router ports or forwarding of arbitrary URLs, cookies or local browser keys. Start read-only with info and status. The device must independently enforce the allowed operations and keep provisioning, diagnostics, firmware installation and destructive maintenance local.

Evaluate the existing outbound HTTPS exchange for a status-only prototype. For interactive use, test a reconnecting WebSocket with bounded frames, request IDs, deadlines and a single owner for the device connection. A permanent TLS session competes with the weather client. Measure before choosing the transport. Never queue watering commands for delivery after a reconnect. Test unauthorized accounts, device isolation, revoked access, stale replies, duplicate requests, disconnects and continued autonomous watering.

[Railway networking limits](https://docs.railway.com/networking/public-networking/specs-and-limits) · [OWASP WebSocket security guidance](https://cheatsheetseries.owasp.org/cheatsheets/WebSocket_Security_Cheat_Sheet.html)
