# Wi-Fi setup from a phone

[Software](README.md) · [Existing network interface](NETWORK.md) · [Firmware roadmap](FIRMWARE-PLAN.md) · [SIL roadmap](SIL-PLAN.md)

Connect an installed controller to a home router without a cable, a firmware rebuild or a cloud account. Use the same setup page and connection logic in PumpoMat.exe and on ESP32. Keep the main dashboard redesign separate.

## Current status

**WiFi 1–8 are complete. WiFi 9 is deferred until the ESP32 hardware is available.** Both firmware configurations compiled locally. All 24 CTest targets passed, including the 84 Python scenarios. Development can continue in PumpoMat.exe while physical verification is pending.

## At the controller

1. On first boot, offer setup and allow offline use. To change networks, open **Setup → Wi-Fi → Connect / Change**. Place Wi-Fi between calibration and Test. Also offer **Status**, **Reconnect**, **Forget network** with confirmation, and **Wi-Fi On/Off**.
2. Start a temporary, password-protected access point (AP) only on local request. Show a unique device name, a fresh session password, a Wi-Fi QR code, remaining time and Cancel on the TFT. Use a second screen for connection help if needed on the 160 × 128 display.
3. Join from a phone. Try to open the captive portal automatically and show `http://192.168.4.1/` as a fallback. The portal works without internet access. Show nearby networks, signal and security, Rescan, manual entry for hidden names and a password visibility control.
4. Test one selection at a time. Show progress through association and address assignment. Report rejected credentials, missing router and DHCP failure separately. Keep the portal available for another attempt within the original ten minutes.
5. Once the router assigns an address, save the working configuration, close setup and show confirmation and the IP on the TFT. Attempt time sync separately. Show signal on Home and distinguish Wi-Fi, internet and time sync on Status.

## Ownership and transitions

```mermaid
flowchart TD
  Boot --> Enabled{Wi-Fi enabled?}
  Enabled -->|No| Off
  Enabled -->|Yes| Saved{Saved network?}
  Saved -->|No| Idle[Offer setup]
  Saved -->|Yes| Join[Join saved network]
  Idle -->|Local request| Setup[Temporary AP]
  Online -->|Local change| Setup
  Setup -->|Submit| Trial[Test candidate]
  Trial -->|Failed| Setup
  Trial -->|IP and successful save| Online
  Setup -->|Cancel or expiry| Saved
  Trial -->|Cancel or expiry| Saved
  Join -->|IP assigned| Online
  Join -->|Failure| Retry[Backoff]
  Online -->|Link lost| Retry
  Retry --> Join
```

The shared [manager](lib/PumpoMat/src/WifiManager.h) has one owner. Run it on the network worker, outside the control loop. Pass monotonic milliseconds, independent of NTP. The driver starts radio work without waiting and reports only the current attempt. A new attempt invalidates old events. The storage adapter must replace one complete configuration atomically, separate from water settings and statistics.

- Keep trial credentials in RAM. On failed validation or save, retain the old record. Cancel and expiry restore the saved connection if available. A power cut during a trial must boot with the prior record.
- Use a 30-second join budget and retry saved networks after 1, 2, 4, 8, 16, 32 and then 60 seconds. A router outage never starts an AP. Off retains the network, Forget removes it and factory reset clears it and restores defaults.
- Keep watering, interlocks and monotonic timers independent of network activity. Weekly starts still require a valid clock. A missing internet route alone must not discard a working LAN connection.
- Separate setup access from controller authentication. No actuator commands on the setup service. Never put home credentials in URLs, logs, diagnostic exports, source control or shared status. Use temporary session access, expire it on completion and keep the browser key separate. Review credential storage protection before hardware deployment.

## Two ways to test on Windows

| Mode | What to exercise |
| --- | --- |
| Local simulation | Extend **Network...** with editable fictional routers, signal, security, connection and DHCP delay, router and DHCP availability, internet and NTP faults, AP state, clients, forget and **Open mobile setup**. Keep Windows Wi-Fi untouched. |
| Phone on the same LAN | Explicitly enable a short-lived setup-only listener. Scan a URL QR code to open the shared page on a real phone. Use fictional credentials. Keep the existing controller API on loopback. Close the listener when setup ends. |

The simulator phone QR opens a page over the existing LAN. The hardware QR joins the ESP32 hotspot. Radio behaviour, phone captive portal detection and router interoperability need a hardware check.

## Delivery and verification

| Phase | Deliverable | Acceptance |
| --- | --- | --- |
| WiFi 1 | Shared manager, driver and storage contracts, deterministic C++ tests | Exercise first boot, timed setup, trial, commit, rollback, link loss, retries and reset with test doubles. Existing transports stay unchanged. |
| WiFi 2 | [Virtual routers and **Network...** controls](NETWORK.md#virtual-wi-fi-in-pumpomatexe) | Scan, vary signal and delay, fail authentication or DHCP, unplug and restore a router. |
| WiFi 3 | TFT setup menu, status, Home indicator and QR | Verify offline dismissal, physical entry, countdown, cancel, reconnect, forget and readability in SIL. |
| WiFi 4 | [Shared mobile portal](NETWORK.md#mobile-setup-preview-on-this-pc) | Test scanning, hidden names, validation, errors, retry and success in a local browser. |
| WiFi 5 | [Opt-in LAN setup testing](NETWORK.md#test-on-phone) | Complete setup on a phone, verify expiry and reject control routes and stale sessions. |
| WiFi 5.1 | [Phone link on the simulated TFT](NETWORK.md#test-on-phone) | Enable once, use Connect or Change, scan the TFT, renew and cancel. |
| WiFi 6 | [Windows persistent settings and recovery](NETWORK.md#saved-wi-fi-and-recovery) | Reopen the simulator, interrupt a replacement, test storage errors and factory reset. |
| WiFi 7 | [ESP32 driver, NVS, SoftAP, DNS and station integration](NETWORK.md#esp32) | Replace compile-time router settings, preserve dashboard authentication, verify AP shutdown, reconnection and NTP. |
| WiFi 8 | [End-to-end SIL regression](#wifi-8-verification) | Cover the fault matrix above, Wi-Fi loss during watering, clock validity, isolation and secret-free traces. |
| WiFi 9 | [Hardware verification and operator guide](#wifi-9-deferred) · **Deferred** | Check actual phones, RF, power cycling and router replacement. Document recovery. |

Build both ESP32 configurations and run the Windows suite at each step. Use the virtual router for automated fault injection and reserve physical radio checks for WiFi 9.

## WiFi 1 verification

The [manager](lib/PumpoMat/src/WifiManager.cpp) accepts a radio driver and a configuration store. The [native tests](tests/wifi_tests.cpp) supply both in memory, advance a millisecond clock across rollover and inject link and storage failures. They need no sockets, router, real passwords or Qt window.

From `SW`, run the full Release build and suite, then optionally repeat just the manager checks.

```powershell
.\build.ps1 -Release -CloseSimulator -Test
.\build\Release\wifi_tests.exe
```

The CTest name is `wifi_manager`. The portable code also compiles in both PlatformIO environments. WiFi 1 leaves the ESP32 boot path and Windows listener unchanged. The real adapters and tests for interaction with watering remain on the roadmap.

## WiFi 2 verification

The [virtual radio](simulation/hardware/VirtualWifi.cpp) uses the shared manager with in-memory storage for isolated tests and a Windows profile in the desktop application. The [network dialog](desktop/WifiPanel.cpp) provides direct test controls until the TFT and mobile portal are available. **Virtual Wi-Fi** is opt-in so existing simulations start with their usual connectivity.

The `virtual_wifi` CTest exercises scan order, hidden networks, signal loss, delays, authentication, DHCP, power cycling, reconnection and removal. The `network_loopback` test drives the Qt controls and checks dashboard availability over HTTP. The virtual IP is illustrative. No additional listener opens.

## WiFi 3 verification

[Controller operation](NETWORK.md#wi-fi-on-the-controller) covers the status, setup code, help and network menu. Setup is optional and reached from the Wi-Fi row. The controller and network owner exchange requests and display data through [WifiUi](lib/PumpoMat/src/WifiUi.h), separately from HTTP status. Only the temporary simulated AP password goes to the display.

The `network_loopback` test uses the actual three button inputs and saves 160 × 128 frames under `build/desktop`. Decode `wifi-code.png` and `wifi-renewed.png` to check that the hotspot stays the same while the password changes. The [QR encoder](lib/PumpoMat/src/qr/) is Project Nayuki's [QR Code generator v1.8.0](https://github.com/nayuki/QR-Code-generator/tree/v1.8.0/c), vendored with its MIT license. The display uses version 3 with a four-module quiet zone.

## WiFi 4 verification

The [self-contained page](lib/PumpoMat/src/WifiPortalPage.h) needs no internet connection. Its [desktop transport](desktop/WifiPortal.cpp) serves a temporary local listener separate from the dashboard. It reads the virtual router list and submits trials to the same manager as the TFT and desktop dialog. The ESP32 transport is described below.

| Route | Purpose |
| --- | --- |
| GET / | Static setup page |
| GET /scan | Visible SSIDs, signal strength and password requirements |
| GET /status | Setup time remaining, trial state, reason for failure or successful address |
| POST /connect | Submit one trial as JSON with `ssid` and `password` |
| POST /cancel | Cancel the session and resume the saved connection |

The [`wifi_portal_json` test](tests/portal_json_tests.cpp) exercises the ESP32 portal codec on the host. It checks escaped and Unicode credentials, byte limits, malformed input, full scans, duplicate filtering, failed output writes and status fields. Qt independently decodes the generated responses. The ESP32 accepts a flat JSON object with exactly one `ssid` and one `password` string, up to 768 bytes in total. Use an empty password for open networks.

The `wifi_portal` CTest checks session access, isolation from controller commands, rescanning, hidden networks, validation, duplicate submission, authentication, DHCP, success and cancellation. For the optional browser check, run `build\Release\portal_tests.exe --browser` from SW with Node.js, the Playwright package and Edge available. It uses a fresh virtual radio and an isolated browser, captures phone-width screenshots in the working directory and requires no physical Wi-Fi.

## WiFi 5 verification

The [phone dialog](desktop/PhoneSetup.cpp) opens a dedicated [setup listener](desktop/WifiPortal.cpp) only after explicit activation. The large QR includes the session key in the URL fragment. The desktop preview and phone have different keys. The physical ESP32 uses a hotspot QR instead.

- **Automated** — `network_loopback` opens and dismisses the opt-in dialog. `wifi_portal` checks IPv4 subnet selection, rejected controller routes, mismatched and stale keys, cancellation, expiry and the short read-only success window. It renders `phone-qr.png` with a dummy address and key so screenshots contain no usable session. The default test suite opens no LAN listener.
- **Physical phone** — follow [Test on phone](NETWORK.md#test-on-phone). Check the phone and TFT agree, repeat with a failed password and cancellation, then verify that the old code no longer works. This depends on the local network and phone.

## WiFi 5.1 verification

**Enable TFT QR** retains only the selected adapter for this simulator run. The temporary phone link travels over the private TFT channel and never enters the controller status API. The 160 × 128 display uses QR version 4 with a four-module quiet zone for a URL and version 3 for the simulated access point. A failed bind displays recovery instructions instead of a misleading hotspot code.

The `network_loopback` test renders a fixed dummy URL in `wifi-phone-tft.png` and checks that removing the URL clears the QR. The `wifi_portal` test verifies that renewal invalidates the prior key. On a phone, scan the TFT after **Connect**, press **New** and check that only the fresh code works. Confirm **Cancel** stops the active link without disabling phone mode.

## WiFi 6 verification

The [Windows adapter](desktop/WifiFiles.cpp) stores a protected controller record independently of the virtual test environment. The controller uses the shared manager to commit successful connections, Off, Forget and Factory Reset. The desktop profile also restores custom routers and the simulation switch. Neither test faults nor permission to serve a phone persist.

The [wifi_recovery test](tests/wifi_file_tests.cpp) uses isolated temporary profiles. It reopens the network host after a successful hidden-network connection and an interrupted replacement, blocks atomic replacement, checks recovery from corrupt storage and verifies that a factory reset retains the virtual routers. Existing headless and browser tests continue to use in-memory credentials.

## WiFi 7 verification

The [ESP32 driver](src/EspWifi.cpp) uses RAM for radio configuration and writes a single versioned NVS record after successful DHCP. The [network worker](src/EspNetwork.cpp) also handles local TFT requests, retries and SNTP. The [setup portal](src/EspPortal.cpp) serves the shared phone page with asynchronous scans and captive DNS. After a successful save, DNS stops and the phone has three seconds to read the result before AP shutdown. The dashboard and optional cloud exchange stay disabled during setup.

Both PlatformIO images compile. The native `wifi_manager` test checks record validation and the handoff between the controller and the network worker. The browser test simulates a pending scan before using the virtual router. Neither test exercises a physical ESP32.

## WiFi 8 verification

The [wifi_sil test](tests/wifi_sil_tests.cpp) runs the firmware, simulated meter inputs, virtual router controls, HTTP dashboard, UDP time service and SIL recorder in one process. It uses loopback sockets and fictional credentials.

| Scenario | Expected result |
| --- | --- |
| Missing router, incorrect password or failed DHCP | Setup remains available. Cancelling a failed replacement restores the working connection. |
| Setup active or wrong dashboard key | Water commands are rejected. The hotspot password grants no dashboard access. |
| No valid clock, internet unavailable or NTP unavailable | The LAN dashboard works when associated. No scheduled start occurs without a valid clock. A late reply from an interrupted sync cannot set the time. |
| Valid clock, internet lost before Monday at 05:00 Stockholm | The 10 L job starts on time. Losing the router after 2 L leaves local metering in control. The remaining 8 L finish the job once. |
| Router restored | The clock continues, the sync indicator requires a new sync and the next watering is Wednesday. |
| Manual job loses Wi-Fi and has no outlet pulses | The pump stops, the fault stays latched and a remote restart is rejected after reconnection. |
| Trace and HTTP checks | Both job outcomes appear in the complete trace. The test checks for router passwords, rejected passwords, hotspot passwords and the dashboard key in traces and response bodies. |

The existing manager, virtual radio, recovery, portal and network tests cover timeout, backoff, persistence, setup session isolation and controller commands. To repeat the integration scenario from `SW` after a Release build, run `.\build\Release\wifi_sil_tests.exe -platform offscreen`.

## WiFi 9 deferred

Resume with the [hardware setup instructions](NETWORK.md#esp32) when the controller is available. The ESP32 has not been flashed or tested for this milestone.

- [ ] Check phone QR joining, captive portal detection, manual fallback and QR renewal.
- [ ] Verify hotspot shutdown after success, cancellation and expiry. Confirm that setup clients cannot control watering.
- [ ] Test wrong passwords, missing routers, DHCP failure and replacement with a different router.
- [ ] Interrupt a trial by cutting power. Check that the previous network survives and a successful replacement persists across reboot.
- [ ] Check automatic reconnection, SNTP recovery and continued offline watering.
- [ ] Record the board, phone and router results and update the operator guide with verified recovery steps.
