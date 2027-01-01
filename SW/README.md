# SW · Firmware and simulation

**One C++ application controls the ESP32 and the Windows test bench.** The application reads contacts, counts meter pulses and draws the Sprinkl display. On Windows a virtual board and tank respond to the same output commands, so a test can compare the controller’s estimate with the water that actually moved in the model.

[PumpoMat](../README.md) · [Windows download](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/releases/latest) · [Web app](#explore-sprinkl-in-a-browser) · [Build from source](#build-from-source) · [Run a two-litre test](#run-a-two-litre-test) · [Development plan](SIL-PLAN.md)

![The shared controller uses a hardware abstraction layer to run on Arduino or the Windows SIL runtime. Each target receives feedback from its own board and water system.](../docs/figures/software-loop.svg)

## Follow one watering request

1. **Request.** The panel or [local dashboard](NETWORK.md) submits a dose. [Watering.cpp](lib/PumpoMat/src/Watering.cpp) tracks the job, including a refill if the low float opens. [Weekly.cpp](lib/PumpoMat/src/Weekly.cpp) handles scheduled starts.
2. **Permission.** [Controls.cpp](lib/PumpoMat/src/Controls.cpp) qualifies inputs and issues a re-arm pulse separately from the run command. The [hardware interlock](../HW/README.md#trace-a-low-level-trip) can interrupt coil power even when the command remains high.
3. **Measurement.** [Flow.cpp](lib/PumpoMat/src/Flow.cpp) accounts for metered or timed flow. All supply water crosses the inlet meter. Only part of the pump discharge passes through the outlet meter, so its calibrated pulses per litre must represent total discharge. See [calibration](PHASE-B.md#adaptive-calibration).
4. **Feedback.** [Dashboard.cpp](lib/PumpoMat/src/Dashboard.cpp) draws the controller screens through the shared display interface. The physical TFT and [Qt panel](desktop/Panel.cpp) use the same RGB565 drawing operations.

## Local firmware packages

[OTA 1](OTA-PLAN.md#ota-1--local-package-tools) adds local signing and offline verification of the controller firmware and its matching Sprinkl web bundle. The normal test build uses temporary keys. [OTA 2](OTA-PLAN.md#ota-2--controller-approval) adds controller approval and maintenance interlocks exercised by SIL. [OTA 2.1](OTA-PLAN.md#ota-21--configurable-local-approval) adds **Setup → Connectivity → Firmware update → Local approval** on the controller. [OTA 3](OTA-PLAN.md#ota-3--virtual-storage-and-boot) exercises signed test packages, trial boots and rollback in isolated simulator storage. [OTA 4](OTA-PLAN.md#ota-4--local-api) connects authenticated loopback uploads to virtual storage. [OTA 5](OTA-PLAN.md#ota-5--sprinkl) adds the Sprinkl upload screen under **Setup → Firmware update**. Use the signed test files in `build/Release/ota-sil`. Installation on the ESP32 still uses USB.

## Explore Sprinkl in a browser

Launch the [Release simulator](#build-from-source), let the controller reach Home and choose **Network → Pair this PC**. The bundled app opens in a signed-in tab. For password login, use the address shown in Network, normally [127.0.0.1:8080/app/](http://127.0.0.1:8080/app/). Reloading the tab restores the page while the session is valid. Unsaved edits are discarded.

| Page | What to try in the Windows simulator |
| --- | --- |
| **Home** | Compare high and low float states with the tank graphic, inspect flow, alerts and the last scheduled result, or review and start **Water now**. A triangle means the exact level between the floats is unknown. |
| **Schedule** | Set watering days, local start time, weekly target and **Maximum per run** under **Weekly watering**. Adjust the collection and lawn areas, rain credit, minimum delivery and automatic pump-out. Review the next dose before saving. |
| **Stats** | Pick a period and select a bar to see its sources. Browse older records or return to **Latest**. |
| **Forecast** | Set coordinates, check the pin in Google Maps and configure Open-Meteo. Each six-hour interval shows total rain and showers, qualifying rain and peak hourly precipitation probability. |
| **Setup** | Review alerts, calibrate meters and adjust protection limits. Expand **Time zone** just below **Display, meters & protection**. Dev.Mode is visible here, but direct pump and valve tests stay on the controller panel. |

Keep the controller idle on Home when reviewing changes. Changing the weekly schedule clears deferred demand. Enabling automatic pump-out when the tank is already full can start the pump once the float inputs qualify.

### Access and pairing

The Windows app listens on the same PC. [Virtual Wi-Fi](NETWORK.md#virtual-wi-fi-in-pumpomatexe) simulates routers and connection failures. The [temporary phone portal](NETWORK.md#test-on-phone) tests Wi-Fi onboarding separately.

On ESP32, [install the matching web assets](NETWORK.md#esp32-sprinkl-assets), enable **Setup → Connectivity → Web access** and choose **Pair with QR** on the TFT. This one-use login expires after two minutes. The Wi-Fi setup QR joins the temporary hotspot instead. The ESP32 app currently supports Home, status and local password management. Use the controller panel for scheduling and settings.

Password protection defaults to on. Disabling it permits anonymous viewing of supported readings. Operator actions still require sign-in. [Local access](NETWORK.md#browser-access-and-devmode) uses HTTP, so keep it on a trusted network and avoid port forwarding.

## From rainfall to a scheduled dose

```mermaid
flowchart TD
    A["Automatic pump-out · litres"] --> B["Estimate rain and applied depth · mm"]
    B --> C["Age unused credit by local date"]
    C --> D["Apply credit to carried demand first, then today's target"]
    F["Valid qualifying forecast"] --> E["Defer eligible new demand"]
    D --> E
    E --> G["Apply minimum delivery and run limits"]
    G --> H["Request watering"]
    G --> I["Carry deferred demand"]
    I -->|Next scheduled run| D
```

[ScheduledDose.cpp](lib/PumpoMat/src/ScheduledDose.cpp) calculates both the preview and the scheduled request. A forecast can postpone new demand. Previously deferred demand stays due until delivery or real credit covers it. Manual watering leaves credit and savings unchanged.

**Example.** A 300 L automatic pump-out from a 30 m² collection area implies **10 mm** of direct rain. Discharging those 300 L over a 140 m² lawn adds **2.14 mm** of applied water. [Lawn Water](WATERING-PLAN.md#watering-9--lawn-water) shows **12.14 mm** before any scheduled or manual watering. The Estimated Rain chart shows only the 10 mm.

This estimate assumes the collector and lawn received the same rain. Stored tap water, overflow and delayed pump-out can distort the amount or the date. With automatic pump-out disabled, this method records no new rain.

### Forecast and local time

The [ET₀ plan](ET0-PLAN.md) describes an optional weekly target based on reference grass water loss. In **Test Runner → test_et0.py**, replay daily losses through the same dose calculation used by previews and scheduled starts. Both clients support [live ET₀ retrieval](ET0-PLAN.md#live-open-meteo-retrieval). Manual remains the default. In **Setup → Watering → Weekly watering** on the TFT or **Schedule → Weekly watering** in the simulator browser, choose **Automatic ET₀** with mm and Open-Meteo enabled. Set the lawn factor and a weekly maximum that fits your run limit. The saved weekly target serves as fallback. Test seven daily readings in the simulator’s **Weather forecast** dialog.

**Stats → Lawn Water** compares actual water received with the fixed target (left marker) and factor-adjusted ET₀ demand (right marker). **YTD** includes both totals and their day counts. With Open-Meteo enabled, Manual mode also collects ET₀. [Reading the comparison](ET0-PLAN.md).

- **Open-Meteo** starts off. The default lookahead is 48 hours, adjustable from 6 to 96 hours. The default minimum hourly probability is 30%. Missing, stale or incomplete forecasts cannot reduce a dose. See [forecast refresh and dose rules](OPEN-METEO-PLAN.md).
- **Windows** supports [simulated forecasts](SIL.md#simulated-forecasts) independently of tank rain. [Live forecasts](SIL.md#live-forecasts) require consent to send saved coordinates to Open-Meteo. The simulator remembers the source and connection across restarts. The [ESP32 client](NETWORK.md#esp32-weather) uses HTTPS.
- **Setup → Display & time → Time zone** defaults to **Manual → Europe/Stockholm**. Choose a region and city or UTC. **Location** becomes available with forecast watering enabled and coordinates saved. The controller keeps its current zone until a live forecast supplies one. Switching forecasts off returns to Manual with the last zone. See [clock rules](NETWORK.md#time-zone).

### Read the water history

On the controller, **Stats.** starts with **Rain Forecast** when Open-Meteo is enabled. Continue to **Lawn Water → Estimated Rain → Watering → Tap Fill → Rain Pump-Out → YTD**. In the browser the forecast has its own tab.

[History](WATERING-PLAN.md#4-statistics-and-charts) covers seven local dates, 52 weeks, 12 calendar months and the current year. Watering separates scheduled, manual and saved water in litres or mm. Savings exclude manual watering and predicted rain. **Clear Statistics** keeps the schedule, rain credit and deferred dose. **Factory Reset** preserves history.

## Where the targets differ

[Hal.h](lib/PumpoMat/src/Hal.h) defines the hardware abstraction layer (HAL). Keep application decisions in [lib/PumpoMat/src](lib/PumpoMat/src/) and target-specific operations in the adapters.

| Interface | ESP32 | Windows software-in-the-loop (SIL) |
| --- | --- | --- |
| Execution | Arduino [setup and loop](src/main.cpp) | [Runtime](targets/sil/Runtime.cpp) advances a virtual microsecond clock through firmware calls and delays |
| Inputs and outputs | [Esp32Hal](src/Esp32Hal.cpp) reads GPIO and PCNT counters and writes the command and re-arm pins | [Board](simulation/hardware/Board.cpp) models supply rails, input filters, permissions, coil power and actuator delays |
| Water | Float contacts and flow pulses from the installation | [Water](simulation/physics/Water.cpp) integrates flow, rain, leakage and overflow and generates contact changes and pulses |
| Network | [ESP32 adapter](src/EspNetwork.cpp) with optional local configuration | [Qt host](desktop/NetworkHost.cpp) serves the dashboard on loopback and offers [temporary phone setup](NETWORK.md#test-on-phone) |
| Test access | Physical inputs and observable outputs | [Engine](simulation/engine/Session.cpp) accepts JSON Lines over standard streams from the [Python client](pumpomat_sil/) |

The [default tank](config/tank-300L.json) starts at 150 L out of 300 L. The model sets the low and high thresholds at 30 and 270 L, with a 30 L/min inlet and a 50 L/min pump. Changing the simulated pulses per litre changes the sensor model. Changing the controller’s calibration changes how it interprets those pulses. Keeping them separate makes calibration errors testable.

## Build from source

Run these commands from **SW** in PowerShell. For the Windows build, follow the [Visual Studio 2022 prerequisites](BASELINE.md) and [Qt setup](SIL.md#qt-setup-on-a-new-machine). Install the locked Python environment before configuring CMake so it discovers pytest.

```powershell
uv sync --locked
.\build.ps1 -Release -Test
```

Use `.\build.ps1 -Release -Gui` to launch the simulator after verification. For a prebuilt copy, extract the [Windows package](RELEASES.md) and open `PumpoMat.exe`. Select **Test Runner** to run scenarios in isolated sessions while the interactive controller stays open.

| Target | Entry point | Purpose |
| --- | --- | --- |
| ESP32 | `pio run -e watercontroller` | Build the application firmware. See [fresh USB installation](NETWORK.md#fresh-esp32-installation) when changing layouts. |
| Network check | `pio run -e network_check` | Compile the optional network paths with dummy settings |
| Stats flash bench | `pio run -e stats_flash_check` | Build the isolated [storage verification program](STATS-PLAN.md#stats-7-verification) for a spare ESP32 |
| Desktop | `build/Release/PumpoMat.exe` | Interact with the virtual controller, board and water system |
| Headless | `build/Release/pumpomat_sil.exe` | Run timed inputs and inspect the event log |
| Test engine | `build/Release/pumpomat_engine.exe` | Drive one controller session through the [JSON Lines protocol](TEST-ENGINE.md#protocol-version-1) |

The [CMake build](CMakeLists.txt) runs both [PlatformIO profiles](platformio.ini) before building the simulator. It uses the ESP32 build’s Adafruit GFX source for the display. These build commands leave hardware untouched.

**Firmware updates** · [Local OTA and USB recovery](OTA-PLAN.md). Try signed test packages under **Setup → Firmware update** in the simulator. Standard ESP32 builds use USB pending supervised rollback and output checks.

The [4 MiB partition map](pumpomat-4mb.csv) reserves **two 1,664 KiB application slots** and **640 KiB for LittleFS**. The [layout tests](tools/test_partition_layout.py) check the generated firmware profiles. Moving from the previous layout requires a [clean USB installation](NETWORK.md#fresh-esp32-installation) that erases settings, credentials, history and web assets. Install the matching web bundle afterwards.

In Test Runner, select **test_watering_season.py** to replay [a watering season](tests/python/test_watering_season.py) or **test_stats.py** to inspect [statistics and displays](TEST-ENGINE.md#stats-regression-scenarios).

## Run a two-litre test

After the Release build, run this single [Water Now scenario](tests/python/test_watering.py) and open the report.

```powershell
uv run --locked python -m pytest -q tests/python/test_watering.py::test_water_now --engine build/Release/pumpomat_engine.exe --sil-report build/sil-reports/water-now.html
```

Open `build/sil-reports/water-now.html` in a browser. The test checks the relay before and after pickup, the final tank balance, the absence of active alerts and a delivered volume within 0.01 L of the request.

![Recorded virtual events from the two-litre test. At 4,130 ms the coil turns on and at 4,140 ms the relay closes. At 7,040 ms the coil turns off and at 7,045 ms the relay opens.](../docs/figures/water-now-trace.svg)

In this run the firmware reported **2.002 L** and the water model delivered **2.004 L**. The pulse count and the model’s integrated volume have different resolutions. The 10 ms pickup and 5 ms release intervals above are simulated relay delays. The middle of the run is omitted to make both transitions visible.

## Verification and releases

After a Release build, run `uv run tests/web_shell.py` from **SW** for the separate [Playwright checks](tests/web_shell.py) in Microsoft Edge. They exercise pairing, access restrictions, responsive layouts, settings and watering against a local fixture. Physical ESP32 and phone verification remains open. See the [web implementation plan](WEB-PLAN.md).

[GitHub Actions](../.github/workflows/build.yml) runs the native suite and Python scenarios for changes under `SW/` or `.github/`. CTest counts the entire Python suite as one entry. Download **sil-results** for the offline report, logs and any available failure evidence. A manual workflow run also builds a release preview. New `milestone-*` tags publish packages after verification.

[Simulator guide](SIL.md) · [Board model](HARDWARE.md) · [Hydraulics](WATER.md) · [Test engine](TEST-ENGINE.md) · [Release procedure](SIL.md#milestone-releases)
