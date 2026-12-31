# SW · Firmware and simulation

**One C++ application controls the ESP32 and the Windows test bench.** The application reads contacts, counts meter pulses and draws the Sprinkl display. On Windows a virtual board and tank respond to the same output commands, so a test can compare the controller’s estimate with the water that actually moved in the model.

[PumpoMat](../README.md) · [Windows download](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/releases/latest) · [Build from source](#build-from-source) · [Run a two-litre test](#run-a-two-litre-test) · [Development plan](SIL-PLAN.md)

![The shared controller uses a hardware abstraction layer to run on Arduino or the Windows SIL runtime. Each target receives feedback from its own board and water system.](../docs/figures/software-loop.svg)

## Follow one watering request

1. **Request.** The panel or [local dashboard](NETWORK.md) submits a dose. [Watering.cpp](lib/PumpoMat/src/Watering.cpp) tracks the job, including a refill if the low float opens. [Weekly.cpp](lib/PumpoMat/src/Weekly.cpp) handles scheduled starts.
2. **Permission.** [Controls.cpp](lib/PumpoMat/src/Controls.cpp) qualifies inputs and issues a re-arm pulse separately from the run command. The [hardware interlock](../HW/README.md#trace-a-low-level-trip) can interrupt coil power even when the command remains high.
3. **Measurement.** [Flow.cpp](lib/PumpoMat/src/Flow.cpp) accounts for metered or timed flow. All supply water crosses the inlet meter. Only part of the pump discharge passes through the outlet meter, so its calibrated pulses per litre must represent total discharge. See [calibration](PHASE-B.md#adaptive-calibration).
4. **Feedback.** [Dashboard.cpp](lib/PumpoMat/src/Dashboard.cpp) draws the controller screens through the shared display interface. The physical TFT and [Qt panel](desktop/Panel.cpp) use the same RGB565 drawing operations.

The [Wi-Fi setup plan](WIFI-PLAN.md) covers mobile onboarding and simulator testing. The simulator includes the [Sprinkl web app](NETWORK.md#sprinkl-web-app-on-windows). The [local web plan](WEB-PLAN.md) defines the shared read-only API for the simulator and ESP32. The existing [network interface](NETWORK.md) remains available during development.

[Watering statistics](WATERING-PLAN.md#4-statistics-and-charts) record tap fills, automatic pump-out, estimated rainfall, scheduled demand, delivery and rain savings. The simulator can query seven local dates, 52 weeks, 12 calendar months and the current year. Open **Stats.** on Home for [Lawn Water](WATERING-PLAN.md#watering-9--lawn-water), estimated rain, watering, tap fill, rain pump-out and **YTD**. Use **Options** to change the period or browse one bar at a time. Savings exclude manual watering. **Setup → Clear Statistics** keeps the schedule, rain credit and deferred dose. Factory Reset preserves history. In **Setup**, [Wi-Fi](NETWORK.md#wi-fi-on-the-controller) is followed by [Open-Meteo settings](PHASE-A.md#open-meteo) and **Dev.Mode**. PumpoMat.exe supports [simulated forecasts](SIL.md#simulated-forecasts) and opt-in [live weather](SIL.md#live-forecasts) from [Open-Meteo](https://open-meteo.com/). The [ESP32 client](NETWORK.md#esp32-weather) compiles with both firmware profiles. On-device verification is pending.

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

[GitHub Actions](../.github/workflows/build.yml) runs the native suite and Python scenarios for changes under `SW/` or `.github/`. CTest counts the entire Python suite as one entry. Download **sil-results** for the offline report, logs and any available failure evidence. A manual workflow run also builds a release preview. New `milestone-*` tags publish packages after verification.

[Simulator guide](SIL.md) · [Board model](HARDWARE.md) · [Hydraulics](WATER.md) · [Test engine](TEST-ENGINE.md) · [Release procedure](SIL.md#milestone-releases)
