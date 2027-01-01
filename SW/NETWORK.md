# PumpoMat networking and time

## Sprinkl web app on Windows

1. Launch the Release simulator and let it finish starting. Open **Network…** in the toolbar.
2. Choose **Pair this PC** to open a signed-in tab in the default browser. Alternatively copy **Web password** and open [Sprinkl](http://127.0.0.1:8080/app/) using the port shown in Network if 8080 is occupied.
3. For manual login, paste the password and select **Connect**. Browse **Home**, **Schedule**, **Stats**, **Forecast** and **Setup**. Home shows the tank, flow rates, output commands, active alerts, rain credit, qualifying forecast, the last scheduled watering outcome and the next planned dose. The **H** and **L** circles show the high and low floats. Green means wet, white means dry and a dashed amber ring means the supply is off or the floats disagree. A diagonal blue triangle with a question mark means the water is between the floats and the exact level is unknown. It does not imply a half-full tank. Moving dashes indicate measured inlet or outlet flow. Timed rates and approximate litres are marked ≈. Stats shows history and current meter readings. Use **Water now** on Home for manual watering. Use **Schedule** to edit weekly watering and rain settings. Use **Forecast** for rain and Open-Meteo settings. Use **Setup** for controller settings, alerts and maintenance. Its **Maximum per run** reading links to **Schedule → Weekly watering**.
4. Toggle **Internet** off to verify local use. Toggle **Wi-Fi** off to see the last readings marked as disconnected. Restore Wi-Fi for automatic retry. Reload to reconnect to the current page using the same tab. Unsaved edits and confirmations are discarded. Use **Disconnect** to sign out.

The new app is bundled into PumpoMat.exe. No web development server or external assets are needed. The simulator serves this app only to the same PC. Use a narrow window for a mobile preview. The temporary phone setup portal remains separate. The original control page below still opens with the adjacent address button.

### Browser access and Dev.Mode

In **Setup → Connectivity → Web access** on the TFT, turn on the web server and choose **Pair with QR**. On hardware, scan from a phone on the same trusted LAN. The simulator listens on this PC only. Use **Pair this PC** there. Treat the QR as private. It grants one login, expires after two minutes and is cancelled by Back or a new code. Wi-Fi setup uses a different QR.

**Show password** reveals the password for 20 seconds. Windows protects the saved configuration with per-user DPAPI in `web-access.dat`. ESP32 stores it in NVS so the TFT can show it again. Browser Setup → **Change web password** requires the current password and a new one of 16–32 printable ASCII characters without spaces. **New password** on the TFT generates a fresh 16-character password. Both operations enable protection and sign out everyone.

Sessions last 30 minutes or up to 30 days with **Remember this browser** on password login. Only the session token is remembered. Restart, **Disconnect all** and access setting changes revoke sessions. Up to eight are active at once. The next login replaces the session closest to expiry.

Password protection is on by default. Turning it off allows anyone who can reach the server to view Home and supported statistics. Sign in for operator controls. Plain HTTP exposes credentials and sessions to network observers. Use a trusted isolated LAN, a unique password and no internet port forwarding.

Open **Setup → System → Dev.Mode** on the controller to test the pump and valve. Browser Setup shows whether Dev.Mode is active. Test entry, rearm and raw output commands are available only on the controller. The general STOP command remains available. Revoking browser sessions leaves a locally operated test under TFT control.

### Controller and alerts

Open **Setup** with the simulator running. Check the field supply, float contacts, valve and pump in the Controller panel. Return the TFT to Home before making changes.

- **Alerts** shows recent events. Select **Dismiss** or **Acknowledge** on an eligible active event and confirm. Its history remains available.
- **Display, meters & protection** lets you change brightness, sleep, meter calibration, usable tank volume, timing and protection limits. Choose **Review controller settings**, check any change to timed watering or automatic pump-out, then **Save settings** within 30 seconds. **Reload saved** discards the draft.
- **Maintenance** opens calibration, clear rain credit, clear statistics or factory reset on the simulator TFT. Choose **Open on TFT**, then use the buttons under the simulated display. Use the left button to back out. Unanswered prompts expire after 30 seconds of simulated time, so use 1× speed for testing.

Factory reset restores defaults and resets Wi-Fi while retaining statistics and diagnostic history. Clear statistics has its own confirmation. Opening a calibration prompt leaves the outputs idle until the local operator starts the wizard.

### Statistics

Choose **Stats**, select a period and tap a bar for its breakdown. **Older** and **Newer** move between pages. **Latest** returns to the current period. Daily history covers seven days, weekly history covers 52 weeks and monthly history covers 12 months. **YTD** starts on January 1 in the controller’s calendar.

**Lawn water** combines rainfall, rain pump-out, scheduled and manual watering. The amber left marker shows the fixed daily share of the manual plan. The green right marker shows ET₀ scaled by the lawn factor. Select a bar or **YTD** for the target depths in mm, schedule mode and day counts. ET₀ uses completed dates only, including in Manual mode. See the [comparison guide](ET0-PLAN.md).

**Watering** compares delivered and saved water in litres or mm. The savings percentage excludes manual watering. The other charts show estimated rain in mm, tap fill and rain pump-out in litres. The ≈ symbol indicates an estimate. A dash means no recorded activity. Gaps indicate incomplete coverage. **Refresh** reads committed records without interrupting watering.

### Open-Meteo

Open the **Forecast** tab or follow the arrow on the Home forecast card. Operator access is required for the chart and location settings. Each six-hour row shows qualifying rain in green, total precipitation from rain and showers, and peak hourly probability. Times follow the forecast location when available. **Refresh** asks the active source for a new forecast using the saved settings. A valid cached forecast can still be used while offline.

### Time zone

Open **Setup → Time zone** in the simulator browser or **Setup → Display & time → Time zone** on the controller. The factory default is **Manual → Europe/Stockholm**. In the browser, review and save with the controller idle on Home. On the TFT, Edit opens at the current region. Select advances through the current initial and city, and Next cycles the choices at each level. Select UTC directly from the region list. Finish with Save settings. The browser groups cities by region and preselects the saved zone. Older aliases can be kept without becoming new choices.

- **Location** is available after enabling and saving **Use forecast for watering** with coordinates in Open-Meteo. The controller keeps its current zone until a valid live forecast provides the new one. On Windows, choose Live in the simulator Forecast window and grant consent. Simulated rain has no location metadata.
- Disabling Open-Meteo or forgetting coordinates returns the clock to Manual with the last zone intact. Enabling forecasts again leaves Manual selected. No location requests are issued while forecasts are off.
- **Manual** works without a location or network. A clock source is still required to know the current UTC instant. The controller applies local rules for 2024 through 2040. Update the firmware if time zone legislation changes or before the rules expire. Outside that range the table holds its nearest end offset.
- Home, daily totals and scheduled watering use the controller clock. Forecast intervals use the forecast location. A repeated hour can only claim one watering for a date. Changing the zone directly into a due minute records a missed start to prevent an unexpected pump run. Earlier records retain their original dates.

Use **Check location in Google Maps** to preview the coordinates before saving. In **Schedule → Rain & delivery**, **Measure in Google Maps** opens the saved location. Hover over or tap **?** for instructions on tracing the roof or lawn. Opening either link shares the coordinates with Google and may leave them in browser history.

Edit the location in decimal degrees, choose 6–96 hours in six-hour steps and set minimum precipitation probability from 0–100% in five-point steps. Choose **Review weather settings** and confirm with **Save settings**. Keep the TFT idle on Home when saving. The simulator’s [Forecast dialog](SIL.md#live-forecasts) controls consent and live versus simulated data.

### Schedule and rain

Leave the running simulator idle with the TFT on Home. In **Schedule**, select the watering days, local start, weekly target and maximum per run. Adjust rain credit and the minimum delivery. Automatic pump-out uses litres with the outlet meter enabled or seconds with it disabled. Zero turns it off.

For **Automatic ET₀**, first save Open-Meteo with a location under Forecast and choose mm under Weekly watering. Set the lawn factor and weekly maximum. Keep the fallback at or below the maximum. For example, a 140 m² lawn with three watering days and a 1,000 L run limit supports up to 21.4 mm/week. The saved reading updates as weather arrives. A missing week uses the fallback. Switching to litres or turning off Open-Meteo restores Manual. See the [ET₀ guide](ET0-PLAN.md).

Choose **Review changes** to preview the next dose. Check the rain deductions, deferred amount and warnings. **Edit** returns to the draft. Confirm within 30 seconds to save. Changing the weekly schedule clears existing debt. Enabling automatic pump-out with a full tank can start the pump after the floats qualify. **Reload saved** discards the draft and reads the controller again. Use it after a conflict or uncertain save.

### Water now

Run the simulator and leave its TFT on Home. Choose **Water now**, enter whole litres, select **Review** and check the amount and mode. Choose **Start watering** within 30 seconds. A disabled outlet meter uses timed delivery and an estimated volume. **Cancel** dismisses the review. It never starts a job.

The progress panel and **STOP** stay available across tabs. A disconnect or reload does not cancel watering. A reload reads the current job again without repeating the start command. After Disconnect, sign in again to reconnect. If communication fails, use the controller's middle STOP key. Wait for the controller to confirm the result before trying another dose.

The [versioned watering routes](WEB-PLAN.md#web-4--water-now) are restricted to the local simulator. ESP32 web deployment remains a later phase.

## First run on Windows

1. From `SW`, run `.\build.ps1 -Release -Gui`. Leave the simulation running through the startup animation.
2. Click **Network...** in the toolbar. Copy the **Web password**. Open the address shown in Chrome, normally [http://127.0.0.1:8080/](http://127.0.0.1:8080/). If another process owns 8080 the dialog shows a free port. Each simulator instance has its own port.
3. Paste the web password into **Device key** and choose **Connect**. For hardware tests follow [Browser access and Dev.Mode](#browser-access-and-devmode).
4. Close the Network dialog to keep working. Networking continues until you exit PumpoMat.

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
3. On Sprinkl open **Setup → Connectivity → Wi-Fi → Connect** (or **Change**). Scan the code marked **SCAN WITH YOUR PHONE** using the phone camera. Use only fictional credentials. For example, choose **Sprinkl Home** and type `garden-demo`. The page uses unencrypted local HTTP. Keep the QR private and avoid sharing screenshots while it is active.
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

**Set UTC** applies the editable UTC date and time. **Follow simulation speed** is on by default. It advances this clock with simulated microseconds, including pause, step and acceleration. With the option off, elapsed wall time advances the clock even while paused. The **Advance** commands restore simulation timing. The clock-only shortcut moves the calendar without simulating the skipped interval. A simulated MCU restart resets the Windows clock source to host time and restores the saved time zone. The firmware's monotonic timers and debounce logic are independent of clock adjustments.

| Simulator control | Effect |
|---|---|
| Wi-Fi off, frozen MCU, logic power lost or Fail requests | Local requests return 503. Internet operations unavailable |
| Internet off | Browser still works. No NTP or cloud exchange |
| NTP off | Time sync unavailable. Clock continues |
| Railway off | Outbound exchange unavailable. NTP and local control still work |
| Added latency | Adds 0–5000 ms of real time before processing an HTTP request or sending an outbound request |

A pause allows monitoring and blocks new commands. Network traffic uses wall time, even at 100x. The headless runner and ordinary test windows do not start sockets. There is no automatic public time request or cloud upload on Windows startup.

## REST contract

The same [portable code](lib/PumpoMat/src/Network.cpp) supplies the dashboard, status JSON and operation names for both transports. Legacy dashboard requests use the web password. POST requests have an empty body. Windows requires a matching Origin on every POST. [Dev.Mode controls](#browser-access-and-devmode) are local to the controller on both platforms.

| Method and path | Effect |
|---|---|
| GET / | Browser dashboard |
| GET /api/v1/info | [Web API version and features](WEB-PLAN.md#web-1-contract) for an authenticated client |
| GET /api/v1/status | Legacy fields plus [live Home readings](WEB-PLAN.md#web-3-live-home) from the same controller iteration |
| GET /api/status | UTC Unix seconds, zone, offset in minutes, readiness, supply and float inputs, alarm flags, command outputs, rearm history and accumulated inlet/outlet pulses |
| POST /api/water/{litres} | Request one local dose with automatic low-level refill in whole litres up to the shared Max/run setting from Home. Requires the outlet meter and qualified inputs. Cloud responses cannot start this operation |
| POST /api/water/timed/{litres} | Explicit local timed dose after warning and confirmation. Requires the outlet meter off, a dose within Max/run and a pump duration of at most 30 minutes. Cloud commands cannot start a dose. |
| POST /api/stop | Stop both commands and exit Test, cancel manual watering or cancel a rain pump-out. Overrides a queued request |
| POST /api/zone/utc or /api/zone/stockholm | Legacy in-memory zone selection. Returns 409 once a location or manual zone controls the clock. |

Status flags are 0 or 1. `activeAlerts` contains space-separated [permanent alert IDs](PHASE-A.md#warning-and-error-history) and `latestAlert` identifies the newest event, including restored history. Empty strings indicate no active alerts or no history respectively. The draining flag indicates an automatic rain pump-out. The stillFull flag reports pumping beyond the volume target, and rainTimeout indicates a latched unmetered timeout. The rainLimitTrip flag indicates that the absolute rain pump time was reached. The inletOffFlow and outletOffFlow flags report independent warnings for measured flow with the corresponding command off. Entering Test is blocked during rain pump-out. Zero UTC means no sync yet on ESP32. A supply alarm means field power is low. A float conflict means both float contacts are open with field power present. These are raw observations, not a fault diagnosis. The dashboard has no privileged access to simulated water volume or hardware latches.

The status response includes the read-only forecast shown under **Setup → Watering → Next watering**. `nextDay` counts local dates since 1970-01-01 and `nextMinute` counts minutes since midnight. `nextOutcome` is `off`, `waiting`, `invalid`, `covered`, `deferred`, `deliver` or `limited`. A zero day means there is no scheduled date available. The forecast reports `nextNominalLitres`, `nextDebtMl`, `nextRainMl`, `nextLitres` and `nextCarryMl`. Rain is the expected deduction at that date. Reading status never spends credit or changes the schedule.

**Water now** on the dashboard asks for confirmation before posting the dose. Both metered and timed jobs can open the inlet automatically when low. The inlet uses its own meter or configured fill time. During refill manualBusy stays true, manualStatus shows Refilling and STOP cancels the entire job. Status includes manualAllowed, manualBusy, manualStatus, requestedLitres and deliveredMl. The shared job fields also report scheduled delivery. weeklyEnabled indicates an enabled weekly program and weeklyJob identifies the current or most recent job as scheduled. When jobTimed is true, deliveredMl is estimated. The runLimit field supplies the shared maximum in litres to the browser. The current drain setting is drainMsPerL. tankPercent is −1 when unknown and rainCreditMl is the current effective rain depth converted to millilitres over the configured watering area. The inletMl and outletMl totals accumulate separately, using meter pulses when the corresponding inletEnabled or outletEnabled flag is true and elapsed command time otherwise. The last delivery stays visible until another job or a reboot. A malformed dose returns 400, an unavailable start returns 409 and a queued start returns 202. Confirm the actual outcome in status. A browser disconnect does not cancel an accepted dose. See [manual watering](PHASE-B.md).

HTTP 202 queues one request for the firmware loop. Interlocks can still reject it. Check status after the next loop. A busy slot returns 409. A bad device key returns 403. Time zone changes return 200. Commands do not bypass input qualification or the independent hardware latches.

```powershell
$base = 'http://127.0.0.1:8080'
$headers = @{ 'X-PumpoMat-Key' = (Read-Host 'Web password') }
Invoke-RestMethod "$base/api/status" -Headers $headers
$headers['Origin'] = $base
Invoke-RestMethod "$base/api/stop" -Headers $headers -Method Post
```

## Outbound REST for a future Railway service

The device initiates a POST to the exact endpoint you configure. It sends the same status JSON with `Authorization: Bearer <token>`. Use a separate service token. Endpoint and token are session-only in Windows. Use **Exchange now** or enable **Every 30 seconds**. Leave it off until the endpoint is trusted. The Windows client permits HTTP only for a test service on literal 127.0.0.1. Use HTTPS elsewhere. Verification is enabled and redirects are not followed.

Return HTTP 204 for no action or HTTP 200 with one optional response header such as `X-PumpoMat-Command: /api/stop`. Windows accepts only STOP and time zone changes from this exchange. Legacy ESP32 behavior remains separate. No port forwarding or inbound cloud connection is required. This preliminary protocol has no durable command queue, command IDs or delivery acknowledgements. Define those, device enrollment, authorization and logging when implementing the Railway backend. No Railway resources are created here.

## ESP32

An unconfigured controller works offline. Open **Setup → Connectivity → Wi-Fi → Connect** or **Change** and scan the TFT QR. Join the temporary `PumpoMat-XXXX` hotspot, stay connected if the phone warns that internet is unavailable, then open [192.168.4.1](http://192.168.4.1/) if the setup page does not appear. Use **Info** for the name and password. **New** replaces them with a fresh session password and key for the same device.

Choose a 2.4 GHz router or enter the name manually. The controller keeps the last working configuration until the new router assigns an address and the NVS write succeeds. **Cancel** and the ten-minute timeout restore the previous settings. After success, check the assigned IP and NTP status on the TFT if the phone disconnects. Internet reachability is displayed as untested. **Turn off** retains the connection settings and **Forget** clears them.

Older builds used `PM_SSID` and `PM_PASSWORD`. These are ignored. Provision once on the TFT after upgrading. The Wi-Fi record uses the separate `pmwifi` NVS namespace. This build does not enable flash encryption. Review storage protection before deployment.

The ESP32 server starts disabled on a fresh standard build. Enable it under **Setup → Connectivity → Web access**. Use port 80 at the TFT address. Configuring a private `PM_DEVICE_KEY` of at least 16 characters enables the legacy write routes and changes the first-boot server default. The web password is generated separately. Keep verbose HTTP logging disabled to avoid recording form data. Set `PM_NTP` to change the time server. A configured HTTPS URL, bearer token and trusted CA PEM also enable the 30-second cloud exchange once the clock is valid. Only the firmware loop applies commands.

### Fresh ESP32 installation

Web 10.3 changes the flash map on 4 MiB ESP32 boards. The old filesystem overlaps the expanded second app slot. For an empty development controller, use a one-time clean USB installation. **Erase removes all settings, credentials, statistics and web files.** Disconnect pump and valve outputs, confirm the board and port, and close the serial monitor. Run each command from SW, replacing COM5 with the verified port. Proceed only if the previous step succeeded.

```powershell
pio run -e watercontroller
pio run -e watercontroller -t erase --upload-port COM5
pio run -e watercontroller -t upload --upload-port COM5
```

Then install the matching web bundle below, configure Wi-Fi and enable web access on the controller. The controller can initialize blank LittleFS on first write. Do not erase on routine updates with the same layout. Controller Factory reset cannot change the partition table. Returning to an older layout requires another clean installation.

### ESP32 Sprinkl assets

The ESP32 serves Sprinkl at /app/ with read-only status and Home data plus local password management. Install the matching asset package after updating firmware. The temporary Wi-Fi setup portal is separate.

**Bench procedure for a supervised controller with outputs isolated**

1. Build the configured watercontroller profile from SW. Keep firmware.bin and web/sprinkl.pmw from the same .pio/build/watercontroller directory together. Flash only the intended private controller firmware. Never flash network_check or use uploadfs over statistics.
2. Close the serial monitor. Run the USB installer below from SW, replacing COM5 with the controller port. Reset the board when prompted. USB is required for installing assets in this phase. This procedure does not install firmware over Wi-Fi.

       uv run --with pyserial python tools/web_bundle.py --port COM5 --bundle .pio/build/watercontroller/web/sprinkl.pmw

3. During the startup animation the tool sends the bundle identity. After the animation the board requests blocks over USB. Installation delays normal startup. It ends on verification, a 2-second stalled block or the 20-second transfer limit. A successful run reports a verified matching bundle. Normal operation resumes after the attempt.
4. On the same trusted LAN, open http://DEVICE-IP/app/ using the TFT address. Include the trailing slash. The legacy dashboard at / remains available even if the bundle is missing. A 503 recovery page indicates that neither retained release matches the firmware. Retry with the matching bundle. If space is low, inspect usage before retrying and preserve the statistics files.

Firmware rollback selects a matching prior bundle automatically when available. Archive the original bundle with every firmware release for recovery. Actual board validation is pending.

### ESP32 cloud exchange

Cloud and weather requests run sequentially on the outbound worker. Both use the ESP-IDF TLS transport. Each cloud POST opens its own connection to the configured hostname and uses only `PM_CLOUD_CA`. The weather request uses its own trust bundle and receives no cloud token.

Configure an HTTPS endpoint with a DNS hostname, optional numeric port and optional path and query. URL credentials, fragments, literal IPv6 hosts and whitespace are unsupported. The [cloud POST](src/CloudPost.h) reuses one 2,049-byte buffer for the outgoing and incoming header blocks. Keep each block within 2,048 bytes including the request or status line and final blank line. The status JSON is sent separately. The device ignores response bodies and never follows redirects.

Return a single command of at most 63 bytes in a complete HTTP/1.0 or HTTP/1.1 200 response. Missing or duplicate commands, 204 responses and replies arriving after a Wi-Fi session change or the five-second deadline cause no action. The controller still checks allowed paths and interlocks. A cloud command cannot start a manual watering dose.

[Cloud SIL tests](tests/cloud_exchange_tests.cpp) replace the ESP-IDF socket and clock with test doubles. Run the real certificate, hostname, connection loss and heap checks on the device before deployment.

### ESP32 weather

Forecasting starts disabled. Connect to Wi-Fi, wait for a valid clock, enter the location in [Setup → Watering → Open-Meteo](PHASE-A.md#open-meteo), enable **Use forecast** and save. The device sends the saved coordinates directly to **api.open-meteo.com** over HTTPS. Neither the dashboard key nor the optional cloud service is needed. Saving the setting off stops future requests. **Forget location** and save to remove the coordinates.

The forecast client uses the [ESP-IDF certificate bundle](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/protocols/esp_crt_bundle.html). Keep firmware trust roots up to date. TLS failures leave a usable cached forecast in place for up to six hours from receipt. With no usable data, watering uses local credit alone. See the [refresh policy](OPEN-METEO-PLAN.md#3-refresh-and-dispatch). Avoid verbose HTTP logging because the query contains coordinates.

Weather data by [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The controller filters liquid precipitation by hourly probability and sums it over the requested window.

Every SIL build checks `watercontroller` and a separate `network_check` image that links all network components with dummy settings. Never flash the compile-check image. No upload is part of the build. The [network test](tests/network_tests.cpp) exercises the Qt dialog, TLS availability, real local sockets, mock NTP, DST boundaries, command interlocks, faults and mock cloud responses. On-device Wi-Fi, real time-server access and an actual cloud deployment need separate verification.
