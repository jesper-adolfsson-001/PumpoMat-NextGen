# PumpoMat software-in-the-loop plan

## Current status

Phases 1 through 8.9.4 are complete. [Milestone 2](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/releases/tag/milestone-2-sprinkl-sil) includes the Windows simulator and runtime dependencies, ESP32 firmware and test reports. All 17 CTest entries passed, including the suite of 64 Python scenarios.

The controller hardware is built. Manual checks confirmed that the valve coil control, pump relay control, float switches, LED, TFT display and flow meters behaved as expected. These checks establish a functional baseline for continued product and user interface development. They do not establish timing accuracy, sensor calibration or hardware behaviour during power interruptions and combined faults.

Phase 9 and the remaining phase 10 work are deferred. Neither blocks application development.

## Goal and execution paths

Develop and debug one embedded C++ application on ESP32 and Windows. Run the same control logic, button handling, startup animation and screen drawing in both environments. Verify the real electronics and timing on the bench.

```mermaid
flowchart TB
    APP[Portable application and UI] <--> HAL[HAL contract]
    HAL <--> ESP[Arduino / ESP32]
    APP <--> NET[Portable clock, REST routes and status]
    NET <--> WEB[ESP32 Wi-Fi or Windows Qt Network]
    WEB <--> LOCAL[Browser, NTP and optional HTTPS exchange]
    ESP <--> REAL[Physical controller]
    HAL <--> SIL[MSVC SIL runtime]
    SIL <--> HW[Hardware simulator]
    HW <--> PHY[Water system]
    GUI[Qt controller panel] <--> HW
    LAB[Parameters and faults] <--> HW
    LAB <--> PHY
    TEST[Python and pytest scenarios] <--> PIPE[JSON Lines over standard streams]
    PIPE <--> ENGINE[C++ test session]
    ENGINE <--> SIL
```

## Three layers

1. **Portable application.** Own startup, control state, input qualification, button debounce, flow accumulation, diagnostics and rendering. Use a small HAL for time, delays, GPIO, serial, PWM, pulse counters and RGB565 drawing/presentation. Keep state per controller instance. Keep Windows, Qt, Arduino and ESP-IDF dependencies outside this layer. Firmware sees only signals available on the board.
2. **Execution environments.** Keep PlatformIO watercontroller, Arduino setup/loop, ESP32 PCNT, LEDC, SPI and Adafruit ST7735/GFX. On Windows use native MSVC C++ and CMake. Simulate the peripherals the firmware uses. Give each run a deterministic microsecond clock. Advance hardware and physics through blocking delays, including during re-arm. Preserve 32-bit firmware clock wrap. Support pause, reset, step by time or loop, slow motion, real time, 2x, 10x, 100x and unrestricted execution. GUI refresh must be independent of simulation time.
3. **Simulated environment.** Separate board electronics from hydraulics. A single engine drives both the Qt 6 Widgets GUI and headless tests. Timestamp all external inputs, faults and transitions for replay.

## Hardware model

Use the [firmware baseline](BASELINE.md) for GPIO assignments. Keep the simulated wiring independently testable against that table. Model buttons, LED, active-low backlight, a 160 x 128 RGB565 TFT with partial updates, two PCNT channels, supply monitoring, input conditioning, series float contacts, independent restart latches, drivers, pump relay and valve coil. Start with logical behaviour and configurable delays. Add measured bounce, thresholds, filtering and release times where relevant.

Trace command, GPIO, latch permission, driver, coil, physical actuator and flow separately. A series float opening can interrupt coil power before a filtered trip clears permission. Check the selected board revision against the [interlock requirements](../HW/TANK-INTERLOCK-REQUIREMENTS.md). Test power-up disarmed, field or logic supply loss, simultaneous trip and re-arm, held re-arm and command stuck high. A recognized trip requires a fresh valid edge with command off and safe inputs, followed by a separate command. Firmware has no latch readback. Verify circuit timing on hardware.

## Physical model

Start with supply → valve → inlet meter → tank → pump → outlet meter → load. Confirm plumbing and calibrate against the installation. Integrate actual flows in consistent units. Use dV/dt = inlet + collected rain − outlet − leakage − overflow. Bound stored volume, track overflow separately and handle dry running. Model float positions, hysteresis and contact delay. Accumulate fractional flow pulses from actual litres passed, then route edges through input conditioning to PCNT.

Illustrative defaults only, editable in JSON and the GUI.

| Parameter | Example |
|---|---|
| Capacity / initial volume | 300 / 150 L |
| Low / high thresholds and hysteresis | 30 / 270 L and 5 L |
| Inlet / pump rates | 30 / 50 L/min |
| Valve opening / closing | 200 / 200 ms |
| Pump startup | 500 ms |
| Meter calibration | 660 pulses/L inlet, 450 pulses/L outlet until calibrated |
| Leakage | 0 L/min |
| Light / heavy collected rain | 5 / 80 L/min |
| Mechanical float delay | 20 ms |

## Fault injection

Implemented in [SIL](SIL.md#sensor-faults) for independent stuck float contacts, stuck valve and pump relay positions and 0–200% pulse reporting. The Inputs panel supports concurrent live faults and clearing. The CLI supports timed changes and clearing with repeated `--at` events. Faults are session-only. The table below lists the overall scope including future scenarios.

Inject at the failing component. Support immediate, scheduled, conditional, periodic, concurrent and temporary faults, manual clearing and seeded random events. Save scenarios as JSON.

| Component | Faults |
|---|---|
| Each float and wiring | Stuck open/closed, intermittent, shifted threshold, open/short circuit |
| Valve and driver | Stuck open/closed, restricted, leaking, open coil, shorted MOSFET, stuck output |
| Pump and relay | Failure to start, reduced capacity, blockage, dry run, welded contacts, open coil |
| Each flow meter | Missing, extra or absent pulses, calibration error |
| Buttons and latches | Bounce, stuck, disconnected, failed re-arm, stuck permission |
| Supplies and MCU | Field or logic loss, brownout, reset, freeze, stuck GPIO |
| Tank and supply | Leakage, overflow, reduced pressure, no water |

[Phase 8.4 scenarios](tests/python/test_lab.py) verify that the high float cuts coil power while a jammed valve continues passing water and generating pulses. They also cover overflow, frozen firmware, no-flow trips, pulse scaling, brownouts and recovery. The broader fault catalogue above remains a roadmap.

## Windows application

- **Virtual controller** shows scaled firmware pixels, brightness and LED. Support mouse and keyboard press, release, hold, simultaneous buttons, power and reset.
- **Simulation laboratory** shows tank level, floats, actuator positions, live flow, overflow and dry run. Provide tabs for physical parameters, active faults, internal hardware signals and charts.
- Share run, pause, step, reset, speed and virtual time controls. Include serial output, event log, test results, chart cursors, zoom, recording, replay and CSV export.

## Implementation and acceptance milestones

| Phase | Deliverable and check |
|---|---|
| 0 | Preserve standalone reference, check pin map, clean ESP32 build and Windows compiler |
| 1 | Extract portable application and ESP32 HAL, compile on both toolchains and check behaviour |
| 2 | [Native SIL clock, runtime, GPIO and headless runner](SIL.md). Dual build enforced |
| 3 | [Qt virtual controller](SIL.md#virtual-controller) with animation, actual pixels, buttons, LED, PWM and manual inputs |
| 4 | [Board model](HARDWARE.md) with counters, supplies, independent latches, drivers and interlock tests |
| 4.1 | [Voltage and power paths](HARDWARE.md#voltage-model), adjustable thresholds, USB, ramps, dips and brownout tests |
| 5 | [Closed-loop filling, pumping, rain, overflow, floats and metering](WATER.md) |
| 6 | Interactive water system and editable parameters |
| 6.1 | [Networking and time](NETWORK.md). Shared HTTP dashboard, status, configuration and command handling, NTP, accelerated or wall clock, simulated link failures and outbound HTTPS exchange. Verify with local TCP, UDP and cloud fixtures on Windows and compile ESP32. Defer the Railway service and deployment. |
| 7 | Component fault injection, schedules, presets and visualization |
| 8.1 | [C++ test engine and control interface](TEST-ENGINE.md). Verify deterministic headless sessions and protocol recovery through process pipes. |
| 8.2 | [Python API and pytest integration](TEST-ENGINE.md#python-and-pytest). Per-test engine process, typed commands and snapshots, structured failures and CTest registration. |
| 8.3 | [Preconditions and restart tests](TEST-ENGINE.md#preconditions-and-restarts). Seed firmware settings, rain credit and calendar time. Save and restore committed NVM. Test power loss during weekly watering and guard against repeated delivery. |
| 8.4 | [Hardware, water and fault injection API](TEST-ENGINE.md#hardware-and-fault-injection). Configure physical parameters and voltage thresholds, operate Test controls, schedule and clear simultaneous component faults and compare physical, electrical and firmware states. |
| 8.5 | [Signal recording, assertions and screenshots](TEST-ENGINE.md#recording-and-assertions). Capture exact board events, periodic samples and presented TFT pixels. Check sequences and response deadlines. Save evidence on pytest failures. |
| 8.6 | [Windows GUI Test Runner](TEST-ENGINE.md#windows-test-runner). Discover and select pytest cases, run and cancel isolated sessions, inspect final TFT images and open failure evidence. |
| 8.7 | [Offline HTML reports and signal plots](TEST-ENGINE.md#html-reports-and-signal-plots). Compare measurements and deadlines on a shared time axis, inspect screenshots and failures, export CSV and retain partial GUI runs. |
| 8.8 | [Automated regression suite](TEST-ENGINE.md#automated-regression-suite). Run end-to-end pytest cases for watering, weekly scheduling, rain, calibration, interlocks, faults and recovery through CTest or the Windows Test Runner. |
| 8.9.1 | Connect the existing Git history to an empty private GitHub repository. Verify visibility before the first push. Publish the current branch and milestone tag, then compare local and remote commit IDs. |
| 8.9.2 | Build both PlatformIO ESP32 profiles and the Windows MSVC/Qt simulator on GitHub Actions. Keep the local build script usable independently. |
| 8.9.3 | Run the native SIL tests and Python regression suite on GitHub Actions. Retain the offline HTML report, logs and available failure evidence even when a test fails. |
| 8.9.4 | Package tagged milestones as downloadable releases after verification passes. Include the firmware, Windows simulator and runtime dependencies, test reports and version information. |
| 9 | **Deferred.** Add live signal charts, session recording and replay, and measurement export to the interactive simulator. Automated test reports already include signal plots and CSV export. |
| 10 | **Partially complete.** Manual hardware checks are complete and the Windows package shipped in phase 8.9.4. Defer comparison of measured and simulated signals, calibration and documentation of remaining model limitations. |

Milestones are a virtual controller after phase 3, a closed water loop after phase 6 and a complete test bench after phase 10. Add tests throughout.

## Test script engine

The annotated tag `milestone-1-sprinkl-sil` marks the pre-engine baseline. Phase 8.1 establishes the process boundary. Phase 8.2 runs Python scenarios against that interface. Phase 8.3 adds reproducible starting conditions, committed NVM images and a clock that advances through outages. Phase 8.4 drives the existing board and water models from Python. Phase 8.5 records observations in the engine and evaluates them in Python. Phase 8.6 adds a modeless Windows runner that starts a separate Python worker and shows per-test results as they arrive. Phase 8.7 shares the same reporter between the Windows runner, pytest and CTest. Each report embeds the selected cases and their available observations in a standalone HTML file.

Each scenario has three parts.

1. **Preconditions** - create an isolated session, set initial tank volume and rain, then boot the shared firmware.
2. **Actions** - exercise controller commands or drive the real button handling. Advance virtual time explicitly. The existing SIL runtime owns firmware execution, board state and water balance.
3. **Evaluation** - compare firmware observations with relay state and physical delivery. Repeat from reset and check reproducibility. Keep test assertions in the client.

Run one session per process with private in-memory NVM. Keep the desktop user's presets and storage untouched. Headless and GUI-launched runs use the same pytest fixtures, commands and snapshots. Keep the versioned transport separate from test logic so Python needs no C++ bindings.

## Build and test strategy

Keep the working PlatformIO project under SW. Use lib/PumpoMat for shared code, src for the Arduino entry point and ESP32 adapter, then add targets/sil, simulation/{engine,hardware,physics,faults,scenarios}, desktop, tests, config and docs. Keep the frozen reference outside all normal build inputs.

From phase 2, every SIL executable and test build, including Visual Studio builds, must depend on an incremental `pio run -e watercontroller`. Also build the network_check profile with dummy settings so the compiler links the optional Wi-Fi, web and TLS components. Fail on any build failure. Never upload automatically. Plan a PowerShell wrapper with default build and tests, -Run, -Test and -Release. Retain independent PlatformIO builds. Use CMake, CTest and GoogleTest for the larger suite.

Test empty/full boot, buttons held at startup, debounce, valid and rejected re-arm, both float trips, 24 V loss and restoration with logic powered, pulse accumulation and rollover, stuck valve, pump without flow, contradictory floats and frozen firmware during trips. Report expected and observed signals with timestamps. Separate tests of existing behaviour from future fault detection requirements.
