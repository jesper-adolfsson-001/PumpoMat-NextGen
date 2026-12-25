# PumpoMat networking and time

## First run on Windows

1. From `SW`, run `.\build.ps1 -Release -Gui`. Leave the simulation running through the startup animation.
2. Click **Network...** in the toolbar. Copy the **Browser key**. Open the address shown in Chrome, normally [http://127.0.0.1:8080/](http://127.0.0.1:8080/). If another process owns 8080 the dialog shows a free port. Each simulator instance has its own port and session key.
3. Paste the key into **Device key** and choose **Connect**. With healthy inputs, choose **Enter test**, then **Rearm**, then **Pump → On**. Watch the firmware command and hardware relay separately. Trip the low float and check that the pump stops. Try rearming after the float recovers.
4. Close the Network dialog to keep working. Networking continues until you exit PumpoMat. A restarted process requires a fresh key.

Only IPv4 loopback listens on Windows. The page contains no key. The browser keeps the key in its input field and sends it in the `X-PumpoMat-Key` header. No browser access from other machines is needed. Keep the local HTTP service off the public internet.

## Time and connectivity

The Windows controller clock starts from Windows UTC. **Sync NTP** sends a real UDP request to the selected host on port 123. The client checks the response against the request, ignores invalid replies and retains the current clock on timeout. This is a seconds-resolution simulation clock, not a change to Windows time. NTP requires a reachable time source. The automated tests use an isolated UDP responder.

**Set UTC** applies the editable UTC date and time. **Follow simulation speed** is on by default. It advances this clock with simulated microseconds, including pause, step and acceleration. With the option off, elapsed wall time advances the clock even while paused. The **Advance** commands restore simulation timing. The clock-only shortcut moves the calendar without simulating the skipped interval. The time zone can be set in the browser to UTC or Europe/Stockholm with EU summer time rules. A simulated MCU restart resets the Windows clock source to host time and the zone to Stockholm. The firmware's monotonic timers and debounce logic are independent of clock adjustments.

| Simulator control | Effect |
|---|---|
| Wi-Fi off, frozen MCU, logic power lost or Fail requests | Local requests return 503. Internet operations unavailable |
| Internet off | Browser still works. No NTP or cloud exchange |
| NTP off | Time sync unavailable. Clock continues |
| Railway off | Outbound exchange unavailable. NTP and local control still work |
| Added latency | Adds 0–5000 ms of real time before processing an HTTP request or sending an outbound request |

A pause allows monitoring and blocks new commands. Network traffic uses wall time, even at 100x. The headless runner and ordinary test windows do not start sockets. There is no automatic public time request or cloud upload on Windows startup.

## REST contract

The same [portable code](lib/PumpoMat/src/Network.cpp) supplies the dashboard, status JSON and operation names for both transports. All API requests need the device key. POST requests have an empty body.

| Method and path | Effect |
|---|---|
| GET / | Browser dashboard |
| GET /api/status | UTC Unix seconds, zone, offset in minutes, readiness, supply and float inputs, alarm flags, command outputs, rearm history and accumulated inlet/outlet pulses |
| POST /api/water/{litres} | Request one local dose with automatic low-level refill in whole litres up to the shared Max/run setting from Home. Requires the outlet meter and qualified inputs. Cloud responses cannot start this operation |
| POST /api/test/enter | Enter Hardware Test from Home |
| POST /api/water/timed/{litres} | Explicit local timed dose after warning and confirmation. Requires the outlet meter off, a dose within Max/run and a pump duration of at most 30 minutes. Cloud commands cannot start a dose. |
| POST /api/stop | Stop both commands and exit Test, cancel manual watering or cancel a rain pump-out. Overrides a queued request |
| POST /api/rearm | Request rearm of eligible channels |
| POST /api/pump/on or /api/pump/off | Request a specific pump command |
| POST /api/valve/on or /api/valve/off | Request a specific valve command |
| POST /api/zone/utc or /api/zone/stockholm | Set the controller display zone in memory |

Status flags are 0 or 1. `activeAlerts` contains space-separated [permanent alert IDs](PHASE-A.md#warning-and-error-history) and `latestAlert` identifies the newest event, including restored history. Empty strings indicate no active alerts or no history respectively. The draining flag indicates an automatic rain pump-out. The stillFull flag reports pumping beyond the volume target, and rainTimeout indicates a latched unmetered timeout. The rainLimitTrip flag indicates that the absolute rain pump time was reached. The inletOffFlow and outletOffFlow flags report independent warnings for measured flow with the corresponding command off. Entering Test is blocked during rain pump-out. Zero UTC means no sync yet on ESP32. A supply alarm means field power is low. A float conflict means both float contacts are open with field power present. These are raw observations, not a fault diagnosis. The dashboard has no privileged access to simulated water volume or hardware latches.

**Water now** on the dashboard asks for confirmation before posting the dose. Both metered and timed jobs can open the inlet automatically when low. The inlet uses its own meter or configured fill time. During refill manualBusy stays true, manualStatus shows Refilling and STOP cancels the entire job. Status includes manualAllowed, manualBusy, manualStatus, requestedLitres and deliveredMl. The shared job fields also report scheduled delivery. weeklyEnabled indicates an enabled weekly program and weeklyJob identifies the current or most recent job as scheduled. When jobTimed is true, deliveredMl is estimated. The runLimit field supplies the shared maximum in litres to the browser. The current drain setting is drainMsPerL. tankPercent is −1 when unknown and rainCreditMl is the current effective rain depth converted to millilitres over the configured watering area. The inletMl and outletMl totals accumulate separately, using meter pulses when the corresponding inletEnabled or outletEnabled flag is true and elapsed command time otherwise. The last delivery stays visible until another job or a reboot. A malformed dose returns 400, an unavailable start returns 409 and a queued start returns 202. Confirm the actual outcome in status. A browser disconnect does not cancel an accepted dose. See [manual watering](PHASE-B.md).

Raw hardware controls require Test. An inactive remote test expires after 45 simulated seconds without a command. Status polling does not prolong it. Missing outlet flow requires local acknowledgement. See the [Phase A guide](PHASE-A.md).

HTTP 202 queues one request for the firmware loop. Interlocks can still reject it. Check status after the next loop. A busy slot returns 409. A bad device key returns 403. Time zone changes return 200. Commands do not bypass input qualification or the independent hardware latches.

```powershell
$base = 'http://127.0.0.1:8080'
$headers = @{ 'X-PumpoMat-Key' = (Read-Host 'Browser key') }
Invoke-RestMethod "$base/api/status" -Headers $headers
Invoke-RestMethod "$base/api/test/enter" -Headers $headers -Method Post
Start-Sleep -Milliseconds 100
Invoke-RestMethod "$base/api/rearm" -Headers $headers -Method Post
```

## Outbound REST for a future Railway service

The device initiates a POST to the exact endpoint you configure. It sends the same status JSON with `Authorization: Bearer <token>`. Use a separate service token. Endpoint and token are session-only in Windows. Use **Exchange now** or enable **Every 30 seconds**. Leave it off until the endpoint is trusted. The Windows client permits HTTP only for a test service on literal 127.0.0.1. Use HTTPS elsewhere. Verification is enabled and redirects are not followed.

Return HTTP 204 for no action or HTTP 200 with one optional response header such as `X-PumpoMat-Command: /api/valve/off`. Only the shared POST paths are recognized. No port forwarding or inbound cloud connection is required. This preliminary protocol has no durable command queue, command IDs or delivery acknowledgements. Define those, device enrollment, authorization and logging when implementing the Railway backend. No Railway resources are created here.

## ESP32

The standard firmware leaves Wi-Fi off by default. Copy [NetworkConfig.example.h](src/NetworkConfig.example.h) to `src/NetworkConfig.h` (Git ignored). Set SSID, password, a unique device key of at least 16 characters and the NTP host. Use only a trusted isolated LAN because the local web server uses plain HTTP. The serial monitor prints the DHCP address. Connect on port 80. ESP32 uses system SNTP and separate FreeRTOS tasks for the browser and optional outbound client. Configure an HTTPS URL, bearer token and trusted CA PEM to enable the 30-second outbound exchange after time sync. Only the firmware loop applies commands.

Every SIL build checks `watercontroller` and a separate `network_check` image that links all network components with dummy settings. Never flash the compile-check image. No upload is part of the build. The [network test](tests/network_tests.cpp) exercises the Qt dialog, TLS availability, real local sockets, mock NTP, DST boundaries, command interlocks, faults and mock cloud responses. On-device Wi-Fi, real time-server access and an actual cloud deployment need separate verification.
