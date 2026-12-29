# PumpoMat networking and time

## First run on Windows

1. From `SW`, run `.\build.ps1 -Release -Gui`. Leave the simulation running through the startup animation.
2. Click **Network...** in the toolbar. Copy the **Browser key**. Open the address shown in Chrome, normally [http://127.0.0.1:8080/](http://127.0.0.1:8080/). If another process owns 8080 the dialog shows a free port. Each simulator instance has its own port and session key.
3. Paste the key into **Device key** and choose **Connect**. With healthy inputs, choose **Enter test**, then **Rearm**, then **Pump → On**. Watch the firmware command and hardware relay separately. Trip the low float and check that the pump stops. Try rearming after the float recovers.
4. Close the Network dialog to keep working. Networking continues until you exit PumpoMat. A restarted process requires a fresh key.

The Windows controller dashboard listens only on IPv4 loopback. The page contains no key. The browser keeps the key in its input field and sends it in the `X-PumpoMat-Key` header. No browser access from other machines is needed. Keep the local HTTP service off the public internet.

## Virtual Wi-Fi in PumpoMat.exe

Open **Network... → Virtual Wi-Fi** and check **Use virtual routers for controller connections**. Leave the main **Wi-Fi** switch on. The controller now needs a simulated connection before the local dashboard, NTP and outbound requests work. Uncheck the virtual router option to restore the normal simulator connection.

1. Choose **Sprinkl Home**, enter the fictional password `garden-demo` and click **Connect**. Watch association, DHCP and the simulated address. **Greenhouse** uses `plants-demo` and **Guest** is open. Use only fictional credentials. Nothing in this tab scans or changes Windows Wi-Fi.
2. Select a router in the upper table. **Edit** changes its name, test password, signal and visibility. A blank password makes it open. **Add** and **Remove** change the router list. **Rescan** lists powered, visible networks by signal strength. Type a hidden SSID in the editable list. Below −95 dBm a router is out of range.
3. **Toggle power** on the connected router. The dashboard returns HTTP 503 until automatic retry succeeds. Restore power to observe recovery. **Toggle DHCP** affects new address requests. Press **Reconnect** to test it on an existing link. Association and DHCP delays use real milliseconds and share the controller's 30-second connection budget.
4. Try a wrong password of at least eight characters. The setup session stays open for correction. **Cancel setup** returns to the previous network. **Forget network** clears the simulated selection. Changing routers does not affect the Internet, NTP or Railway fault switches.

The virtual router list, the simulation switch and the saved controller connection survive a restart. See [Saved Wi-Fi and recovery](#saved-wi-fi-and-recovery). The displayed IP and setup AP are simulated. The browser still uses the loopback URL under **Network and time**. To try the setup page on a phone, follow [Test on phone](#test-on-phone).

## Saved Wi-Fi and recovery

PumpoMat.exe remembers **Use virtual routers**, the edited routers and the last verified connection across launches. A profile from before WiFi 6 has no saved network, so connect once after upgrading. When simulation is enabled, the dashboard waits for the virtual controller to reconnect. The controller can still water offline.

| Stored beside `firmware.ini` | Contents |
| --- | --- |
| `wifi-station.dat` | Last verified SSID and fictional password, plus the controller Wi-Fi on/off setting |
| `wifi-routers.dat` | Simulation switch and virtual router names, fictional passwords, signal levels and hidden flags |

The files are protected with Windows DPAPI for the current user and replaced atomically. These are test networks. Keep using fictional passwords. The simulator never applies them to Windows Wi-Fi. Power faults, DHCP faults, delays, temporary hotspot credentials, phone access and setup URLs are session-only. The phone portal still uses local HTTP.

- **Test recovery** by connecting to Sprinkl Home, increasing the association delay, starting a different connection and closing before it gets an address. Reopen the simulator. It should reconnect to Sprinkl Home. New credentials are committed only after address assignment.
- **Turn Wi-Fi off** retains the network. **Forget network** clears the selection. **Factory Reset** clears the selection and restores the controller Wi-Fi default. Both leave virtual routers intact. Unchecking **Use virtual routers** bypasses the simulation without forgetting the saved network.
- **Save failed** means the previous record remains in place. Check that the settings folder is writable, then retry. Controller settings and Wi-Fi are separate records. If the Wi-Fi part of a factory reset fails, retry **Reset saved Wi-Fi** in the network dialog.
- If a file is unreadable, restore a known good copy with the simulator closed or use the recovery button in **Network... → Virtual Wi-Fi**. **Reset saved Wi-Fi** clears only controller Wi-Fi. **Restore default routers** replaces the unreadable router list. Each asks for confirmation.

## Mobile setup preview on this PC

Open **Network... → Virtual Wi-Fi**, check **Use virtual routers for controller connections**, then select **Open mobile setup**. This starts or reuses the controller's ten-minute setup session and opens a separate page in the PC's default browser. Starting setup disconnects the virtual station. The ordinary dashboard may report 503 until the virtual controller reconnects.

1. Select **Sprinkl Home** and try a fictional wrong password of eight characters or more. Wait for the rejection, then enter `garden-demo`. **Show** toggles visibility. **Guest** is open and needs no password.
2. To try a hidden network, edit **Greenhouse** in the desktop dialog, enable **Hide from scans** and choose **Rescan** in the browser. Select **Other network** and enter `Greenhouse` and `plants-demo`.
3. Watch the joining and address assignment steps. To test failure, toggle DHCP off on the target router. Restore it and retry in the same session. A successful trial saves the selection for the next launch. **Cancel setup** returns to the previous network.
4. Reopen the preview from the desktop if the page is refreshed or setup closes. Renewing the code on the TFT invalidates the old page. Reopening an active session keeps its original deadline.

The preview listens only on IPv4 loopback. It uses a separate temporary port and session key. The page removes the key fragment from the address bar and sends the key in a request header. Router passwords travel in a local POST body, never in a URL. The setup listener accepts no controller commands. After success it allows a final status read for up to 15 seconds. Cancelling, disabling simulation or changing sessions closes it.

## Test on phone

The phone stays connected to your existing home network. Its browser configures a virtual controller with fictional routers in PumpoMat.exe. Enable TFT QR to scan the setup link directly on the Sprinkl screen. Keep the simulator running so its display can update.

1. Put the phone and PC on the same trusted home network. The PC can use Ethernet. In **Network... → Virtual Wi-Fi**, enable **Use virtual routers for controller connections** and click **Test on phone**. Opening the dialog leaves phone access off.
2. Select the physical adapter connected to your home network and click **Enable TFT QR**. Close **Network...**. This choice lasts until disabled or the simulator exits. When setup is idle, enabling the feature opens no listener. If a setup session is already running, it immediately gets a phone link.
3. On Sprinkl open **Setup → Wi-Fi → Connect** (or **Change**). Scan the code marked **SCAN WITH YOUR PHONE** using the phone camera. Use only fictional credentials. For example, choose **Sprinkl Home** and type `garden-demo`. The page uses unencrypted local HTTP. Keep the QR private and avoid sharing screenshots while it is active.
4. Check that the phone reports **Connected** and the simulator shows the same network. On success, setup changes stop immediately and the result remains readable for up to 15 seconds. The QR disappears. **New** replaces a pending link and restarts the ten-minute window. **Cancel** stops setup and restores any previous network.
5. To revoke access, open **Network... → Virtual Wi-Fi → TFT QR on → Disable TFT QR**. The same dialog shows a larger copy of the active link if the TFT is too small for your camera. Turning off virtual routers or resetting factory settings also disables phone testing.

For a single session without enabling TFT QR for the rest of the run, select **Show QR now** in the original phone dialog. Keep the dialog open and scan its large code. Closing this one-time dialog stops sharing and cancels an unfinished setup that it started.

If the phone cannot open the page, check the selected adapter and try **Refresh** before sharing. The listener accepts only clients on the selected private IPv4 subnet. Guest network isolation, VPN routing or a local firewall can prevent access. The simulator does not change firewall settings. To retry after expiry in TFT mode, press **Connect** or **Change** on Sprinkl again and scan a fresh code. No port forwarding is needed.

The controller API stays on localhost. Phone access uses its own temporary port and session key, serves only setup routes and closes on cancellation, timeout, adapter loss or session replacement. It is off on every launch.

## Wi-Fi on the controller

1. In PumpoMat.exe enable **Network... → Virtual Wi-Fi → Use virtual routers for controller connections**. Leave the **Wi-Fi** switch under **Network and time** on. Close the dialog to use the controller. On first use, Home offers Wi-Fi setup in the empty schedule area without interrupting offline operation.
2. From Home press **Setup**, then **Next** four times and **Open**. **Back** leaves the controller offline. **Connect** opens a ten-minute setup session. On an existing connection the button reads **Change**.
3. With phone testing off, the QR contains a simulated access point name and temporary password. **Info** shows manual details and **QR** returns to the code. **New** renews the password and countdown. **Cancel** restores the previous selection. The countdown uses real time independently of controller speed.
4. The simulator creates no physical hotspot. Complete the trial via **Open mobile setup** or directly under **Network... → Virtual Wi-Fi** with a fictional router password such as `garden-demo` for **Sprinkl Home**. The TFT switches to connection status after the address is assigned. The QR password and router password are separate.
5. **Menu** offers Reconnect, Forget network and Turn Wi-Fi off/on. Confirm forgetting with the centre key. Turning Wi-Fi off retains the saved network. On Home and in every menu, a three-section ring surrounds the round status light. Cyan sections light clockwise from the left as signal strength increases. The ring stays visible when the light blinks, turns amber when disconnected and disappears when Wi-Fi is off. The internet field reflects the simulator switch. NTP reports a successful sync for the current Wi-Fi session. Losing the router clears the sync indicator while the controller clock keeps running. A time request interrupted by a network outage must be retried.

On [ESP32](#esp32), the QR joins the temporary hotspot directly. No Windows adapter or simulator is needed.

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

The status response includes the read-only forecast shown under **Setup → Next watering**. `nextDay` counts local dates since 1970-01-01 and `nextMinute` counts minutes since midnight. `nextOutcome` is `off`, `waiting`, `invalid`, `covered`, `deferred`, `deliver` or `limited`. A zero day means there is no scheduled date available. The forecast reports `nextNominalLitres`, `nextDebtMl`, `nextRainMl`, `nextLitres` and `nextCarryMl`. Rain is the expected deduction at that date. Reading status never spends credit or changes the schedule.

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

An unconfigured controller works offline. Open **Setup → Wi-Fi → Connect** or **Change** and scan the TFT QR. Join the temporary `PumpoMat-XXXX` hotspot, stay connected if the phone warns that internet is unavailable, then open [192.168.4.1](http://192.168.4.1/) if the setup page does not appear. Use **Info** for the name and password. **New** replaces them with a fresh session password and key for the same device.

Choose a 2.4 GHz router or enter the name manually. The controller keeps the last working configuration until the new router assigns an address and the NVS write succeeds. **Cancel** and the ten-minute timeout restore the previous settings. After success, check the assigned IP and NTP status on the TFT if the phone disconnects. Internet reachability is displayed as untested. **Turn off** retains the connection settings and **Forget** clears them.

Older builds used `PM_SSID` and `PM_PASSWORD`. These are ignored. Provision once on the TFT after upgrading. The Wi-Fi record uses the separate `pmwifi` NVS namespace. This build does not enable flash encryption. Review storage protection before deployment.

Phone setup and SNTP work without a dashboard key. For the optional dashboard, copy [NetworkConfig.example.h](src/NetworkConfig.example.h) to the Git-ignored `src/NetworkConfig.h`, set a unique `PM_DEVICE_KEY` of at least 16 characters and rebuild. Use port 80 at the TFT address on a trusted isolated LAN. The dashboard uses plain HTTP. Keep verbose HTTP logging disabled to avoid recording form data. Set `PM_NTP` to change the time server. A configured HTTPS URL, bearer token and trusted CA PEM also enable the 30-second cloud exchange once the clock is valid. Only the firmware loop applies commands.

### ESP32 cloud exchange

Cloud and weather requests run sequentially on the outbound worker. Both use the ESP-IDF TLS transport. Each cloud POST opens its own connection to the configured hostname and uses only `PM_CLOUD_CA`. The weather request uses its own trust bundle and receives no cloud token.

Configure an HTTPS endpoint with a DNS hostname, optional numeric port and optional path and query. URL credentials, fragments, literal IPv6 hosts and whitespace are unsupported. The [cloud POST](src/CloudPost.h) reuses one 2,049-byte buffer for the outgoing and incoming header blocks. Keep each block within 2,048 bytes including the request or status line and final blank line. The status JSON is sent separately. The device ignores response bodies and never follows redirects.

Return a single command of at most 63 bytes in a complete HTTP/1.0 or HTTP/1.1 200 response. Missing or duplicate commands, 204 responses and replies arriving after a Wi-Fi session change or the five-second deadline cause no action. The controller still checks allowed paths and interlocks. A cloud command cannot start a manual watering dose.

[Cloud SIL tests](tests/cloud_exchange_tests.cpp) replace the ESP-IDF socket and clock with test doubles. Run the real certificate, hostname, connection loss and heap checks on the device before deployment.

### ESP32 weather

Forecasting starts disabled. Connect to Wi-Fi, wait for a valid clock, enter the location in [Setup → Open-Meteo](PHASE-A.md#open-meteo), enable **Use forecast** and save. The device sends the saved coordinates directly to **api.open-meteo.com** over HTTPS. Neither the dashboard key nor the optional cloud service is needed. Saving the setting off stops future requests. **Forget location** and save to remove the coordinates.

The forecast client uses the [ESP-IDF certificate bundle](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/protocols/esp_crt_bundle.html). Keep firmware trust roots up to date. TLS failures leave a usable cached forecast in place for up to six hours from receipt. With no usable data, watering uses local credit alone. See the [refresh policy](OPEN-METEO-PLAN.md#3-refresh-and-dispatch). Avoid verbose HTTP logging because the query contains coordinates.

Weather data by [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The controller filters liquid precipitation by hourly probability and sums it over the requested window.

Every SIL build checks `watercontroller` and a separate `network_check` image that links all network components with dummy settings. Never flash the compile-check image. No upload is part of the build. The [network test](tests/network_tests.cpp) exercises the Qt dialog, TLS availability, real local sockets, mock NTP, DST boundaries, command interlocks, faults and mock cloud responses. On-device Wi-Fi, real time-server access and an actual cloud deployment need separate verification.
