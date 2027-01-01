# Running PumpoMat SIL on Windows

From the SW folder, use PowerShell with the [baseline toolchain](BASELINE.md).

## GitHub Actions builds

The [build workflow](../.github/workflows/build.yml) runs on branch pushes and pull requests that change files under `SW/` or `.github/`, including documentation in those directories. Changes confined to the root README, `docs/`, `MECH/` or `HW/` skip software CI. Manual runs and `milestone-*` tags work regardless of which files changed.

The workflow installs the locked Python dependencies before CMake discovers tests, requires Qt and builds Release in `SW/build/ci` with Visual Studio 2022. CMake runs both PlatformIO environments before compiling the simulator. The workflow checks both firmware binaries and the GUI, CLI and test engine executables, then runs the full Release CTest suite including pytest.

In GitHub Actions, open the run **Summary** to see pass, failure and skip counts and elapsed times. CTest counts the Python suite once. The Python row breaks it down by scenario. Missing or incomplete reports show as unavailable.

Download **sil-results** from the summary or under **Artifacts** within 14 days. Extract the ZIP and open `ci/sil-reports/Release/suite.html` offline. The archive includes CTest logs and JUnit XML. If a scenario using the `sil` fixture fails, look under `sil-failures/` for available traces, snapshots and TFT images. Failed tests keep the run red while the upload step collects available files. A build failure before CTest starts produces no test archive.

Local builds still use `.\build.ps1 -Release -Test` independently of GitHub Actions.

### ESP32 size checks

Open `build/firmware-size/summary.md` after a build or see **ESP32 firmware size** on the Actions run. The **firmware-size** artifact includes the summary and `firmware-size.json` with section totals and ranked symbols and objects. The report compares each binary with the smaller of its two OTA slots. Overflow fails the build. The 64 KiB reserve is advisory.

Follow the [optimization plan](OPTIMIZATION-PLAN.md) for before-and-after measurements. Static RAM figures exclude dynamic allocations such as task stacks.

## Milestone releases

Use **Actions → Build firmware and test simulator → Run workflow** on main to preview the [release packages](RELEASES.md). Download **milestone-assets** within 14 days. A manual run never publishes a release.

To publish, create a new annotated tag on the reviewed commit and push only that tag to the public repository. Replace the example version with an unused milestone name.

```powershell
git tag -a milestone-2-sprinkl-sil -m "Sprinkl SIL milestone 2" HEAD
git push nextgen refs/tags/milestone-2-sprinkl-sil
```

Only new `milestone-*` tag pushes trigger publication. The workflow rebuilds the tagged commit, runs the complete suites and tests the extracted Windows package. A separate job checks the asset hashes and tag commit before creating a GitHub Release. It never replaces an existing release. Ordinary branch and pull request builds keep their usual test artifacts.

## Live forecasts

1. In **Setup → Watering → Open-Meteo**, set the location, enable **Use forecast** and select **Save watering**. Run the simulator at 1× with the current Windows time.
2. In **Forecast...**, select **Live / Open-Meteo**. Choose **Force online** to use your PC connection directly, or **Follow virtual router** to require virtual Wi-Fi and internet as well.
3. Select **Apply live forecast**, then **Allow and remember** to permit sharing the saved location with Open-Meteo now and on future launches. **Cancel** keeps the existing source. The simulator remembers Live and its connection choice, including **Force offline**. When enabled and online, it requests a fresh forecast at startup without opening the dialog. The status shows the source, qualifying rainfall, last successful update and next regular attempt in UTC. A live forecast does not add water to the tank.
4. Closing the dialog leaves live updates running. To pause requests, turn **Use forecast** off and save. To revoke permission and return to simulated weather on future launches, select **Simulated hourly rain** and choose **Apply and refresh**. Enabling Live again requires fresh permission. Simulated rain rows, response delays and faults remain session-only.

**Check clock** means simulator time differs from Windows by more than five minutes. **Wait 1 min** limits repeated real requests. Network failures, invalid data or rate limiting retain the previous usable result until expiry. See [refresh timing](OPEN-METEO-PLAN.md#3-refresh-and-dispatch).

Weather data by [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). PumpoMat filters hourly rain and showers by probability and sums the selected time window.

## Simulated forecasts

1. Enable **Use forecast** in [Setup → Watering → Open-Meteo](PHASE-A.md#open-meteo), set a location if needed and select **Save watering**. Leave the source set to **Simulated hourly rain** to work entirely offline.
2. Open **Forecast...** in the Windows toolbar. For a standalone test choose **Force online**. **Follow virtual router** requires a connected controller and virtual internet access.
3. With the clock running, choose **Next whole hour** or anchor the event to the next scheduled watering. Select **Apply and refresh**. The example line `0, 5, 0, 80` predicts 5 mm of rain, no showers and 80% probability in the first hour. Add lines in increasing hour order. Unlisted hours are dry. Clear all rows for a dry forecast.
4. Watch the qualifying depth for the current lookahead and the fetch counters. **Refresh active source** keeps storms at their original times. Applying again sets a new anchor. The timeline lives in simulator memory. A distant watering can fall outside the current hourly response until a later refresh.

To simulate a missed storm, keep physical tank rain at zero. To simulate unexpected rain, use a dry forecast and turn up the tank rain control. Set response delay or failed responses and apply to test fallback. The controller keeps running during a fetch. [Refresh timing and debt](OPEN-METEO-PLAN.md#3-refresh-and-dispatch) apply to rain-aware scheduled watering.

To replay a full season, open **Test Runner...**, select **test_forecast_season.py** and choose **Run selected**. The [seasonal checks](OPEN-METEO-PLAN.md#phase-8-seasonal-regression) use isolated settings and synthetic weather. They leave the open simulator's schedule and statistics unchanged.

## Windows Test Runner

Open **Test Runner...** in the main window header. Check scenarios or whole files, then click **Run selected**. Select a result to see its final TFT image, simulation time and measurements. Use **Select failed** to prepare a rerun or **Open evidence folder** to inspect a failure. Tests run in separate processes and leave the interactive controller running or paused as you left it. See the [runner guide](TEST-ENGINE.md#windows-test-runner).

Click **Open report** after a run for the [offline HTML report and signal plots](TEST-ENGINE.md#html-reports-and-signal-plots). GUI reports are saved under `build/sil-reports`. Release CTest writes `build/sil-reports/Release/suite.html` in a standard build.

## Scripted testing

Use the [phase 8.1 control engine](TEST-ENGINE.md) for a persistent headless test session with isolated storage and explicit time steps.

For [Python scenarios](TEST-ENGINE.md#python-and-pytest), run `uv sync --locked` from the SW folder before building. CTest then runs the pytest suite against the engine from that build.

[Preconditions and restarts](TEST-ENGINE.md#preconditions-and-restarts) cover weekly plans, clock corrections, power loss and saved firmware records.

See [signal recording and assertions](TEST-ENGINE.md#recording-and-assertions) for microsecond event timing, sampled values and TFT screenshots. Failed pytest scenarios using the sil fixture save evidence under `build/sil-failures`.

## Networking

Open **Network...** for the [local dashboard, NTP and outbound REST controls](NETWORK.md). Browser requests use a session key. The GUI listens on loopback. Headless simulations remain offline and deterministic.

## Manual watering

After the splash, enable the tank and press **V** for Water, **R** for Review and **P** to start the initial 10 L dose. Press **R** while pumping to cancel. Select **Setup** for firmware settings. See the [Phase B guide](PHASE-B.md).

## Sensor faults

For [scripted hardware and physical faults](TEST-ENGINE.md#hardware-and-fault-injection), use Python to apply changes immediately or schedule them against simulation time. See the [pytest examples](tests/python/test_lab.py).

Use **Inputs → Fault injection** directly in the main window. Changes apply immediately in manual and tank modes. **Clear all** shows the active fault count and restores normal operation. Resetting the controller and changing tank parameters preserve the faults. A fresh application launch starts without faults.

- Select **Normal**, **Stuck open** or **Stuck closed** independently for each float. This changes the electrical contact feeding both the series interlock and the filtered GPIO. Clearing a fault restores the current float position.
- **Valve** controls the physical water passage. Stuck open allows filling even when the coil is off. Stuck closed prevents filling.
- **Pump relay** controls the external motor contacts. Stuck open prevents pumping. Stuck closed keeps the pump powered even with the coil off. Motor startup time still applies. The Hardware panel shows the actual positions alongside commands and coil states. Clearing a fault restores the position the actuator would have reached with normal delays.
- Set each meter independently from 0% to 200%. At 100% the count is unchanged. At 200% each pulse counts twice. At 50% the board reports one pulse for every two received, including across separate batches. At 0% no pulses get through. The Water panel shows actual flow and tank volume, while the firmware sees the scaled pulses when metering is enabled.
- Clearing simulator faults leaves firmware errors latched. Acknowledge them in **Setup → Alerts** or **Dev.Mode** after checking the cause.

For a short SIL test, set usable volume to 1 L, Fill to 3.000 s/L and the factor to 150%. Enable the inlet meter and start the default tank near 269 L. Force the high float closed and open the valve in Test. At 30 L/min with 100% reporting the 1.5 L volume limit should trip first. Repeat from the same starting level with 37% reporting to trigger the 4.5 s time limit. Restore the correct usable volume and timing afterwards.

## Physical tank and rain

In **Water simulation**, select **Enable tank** and choose Dry, Light rain or Heavy rain. Manual testing remains the startup mode. See the [water guide](WATER.md) for the 300 L tank, JSON parameters, rain scenarios and CLI commands. While a simulator window is open, the build script selects the first free build/alternateN folder when its normal executable is in use. The -Gui switch launches the newly built copy.

## Graceful shutdown before a rebuild

Use `.\build.ps1 -Release -CloseSimulator -Test` to request a normal window close before building. Replace `-Test` with `-Gui` to launch the new version after testing. For shutdown alone run `.\close-simulator.ps1 -Release`. Omit `-Release` for Debug.

The script sends the standard Windows close request to a single simulator in this session at the normal build path. It leaves other configurations, alternate folders and unrelated copies alone. Closing ends the live simulation and its event log. Saved settings remain on disk. If multiple instances match or the application cannot exit within five seconds, the script never forces termination. The build checks for a locked executable again and uses the existing alternate folder logic. Builds without the switch leave all sessions running.

## Virtual controller

Run `.\build.ps1 -Gui` to check the ESP32 build, build and test the Windows targets and launch the controller. Add `-Release` for the optimized build. After building you can launch `build\Release\PumpoMat.exe` or `build\Debug\PumpoMat.exe` directly. Keep the adjacent Qt DLLs and platforms directory with the executable.

The window opens to fit your desktop. At 1,256 logical pixels wide you can watch the controller, Inputs, Hardware and Water simulation together. Power shares a tab with Inputs until the window reaches 1,720 pixels, when all five panels appear side by side. Narrower windows group all four simulator panels into tabs beside the controller. Resizing preserves the simulation.

1. Leave the floats closed and field supply healthy. Wait for the Sprinkl animation to finish and both channels to show REARM.
2. Press **R** for Setup, then **R** five times and **P** to open Test. In Test, press and release **R** for Rearm, then **V** for Valve or **P** for Pump. Press **R** during operation for Home while the test continues. From Home press **P** to return to Test or **R** to stop both outputs and exit Test. See the [Phase A guide](PHASE-A.md) for flow monitoring and compact soft keys. The three buttons also accept mouse input. Hold keys simultaneously to test interlocks. Allow at least 20 ms of virtual time for each press and release.

   From normal Home, press **P** to open Stats. on Lawn Water. Press **P** to cycle through estimated rain, watering, tap fill, rain pump-out and YTD. On a chart, **R** opens Options. Use **R** to move down and **P** to change a setting. Choose **Browse history** with **P**, use **V** and **P** for older and newer periods, then **R** to finish browsing. From the chart, **V** returns Home.
3. Open the low float to block the pump or the high float to block the valve. Toggle Field link to disconnect the field branch while the DC/DC converter stays connected. Use Power to vary the common input voltage. Restore the input, wait 50 ms and re-arm. Command indicators show firmware outputs. The Hardware panel shows the independent latches, drivers, coils and actuators.
4. Enter a pulse count and choose Send for either meter. PCNT shows the raw counter modulo 30,000. The firmware samples every 200 ms. Keep batches below a full wrap between reads when testing totals.
5. Pause to inspect a state. Hold a keyboard button while stepping by loop or 1 ms. Step loop during startup completes setup and the first loop. Max advances in 100 ms batches. Reset ESP32 restarts firmware and clears PCNT while preserving board power, latch state and simulation time. Power off ends the simulation and blanks the display. Power on starts a fresh run with the selected inputs.

The TFT uses the ESP32 build's Adafruit GFX source, fonts and RGB565 framebuffer format. Partial transfers are applied to a separate displayed image. The view uses integer scaling when space allows, with simulated backlight dimming. Screen timeout uses simulation minutes. While dark, the three panel buttons show Wake until a press wakes the TFT. The next press operates the displayed control. Timing excludes drawing, TFT transfer and serial overhead. The log keeps the last 2,000 lines, with virtual timestamps in hours, minutes, seconds and microseconds.

### Hardware view

With the pump running, choose **Freeze MCU** in **Hardware**. Under **Inputs**, open the low float, then watch **Hardware**. The TFT retains the last firmware command. The pump GPIO remains high while the permission clears, coil power drops and the relay opens. Close the float again and verify that the relay stays open. Resume the MCU to continue. See the [board model, timing assumptions and CLI scenario](HARDWARE.md).

**Advance** runs 1 minute, 10 minutes or 1 hour of simulated time and pauses at the end. Firmware, clock, float contacts, flow, rainfall and watering all progress together. Press Pause to stop early. The header shows the controller weekday and local time followed by elapsed simulation time. Speed changes never adjust the Windows system clock.

To test automatic pump-out at ×1 speed, start with pump-out OFF and the tank already full. With healthy power and both floats wet, set **Setup → Rain management → Rain pump-out** to 1 L and save. The pump should start after you release Save and the full signal remains stable for 500 ms. With manual floats, press **STOP** while still full. The pump should stay off until you simulate at least 500 ms below full followed by 500 ms full. The [SIL regression](tests/sil_tests.cpp) also checks timed mode, interrupted starts and booting full.

To test a scheduled start, enable the tank and weekly program, return to Home and select **Advance → Clock only: 30 s before next watering**. This shortcut pauses just before the next eligible start (or stays put if already closer). It jumps the calendar without replaying water movement. Rain credit ages across the skipped local dates. Select Run or **Advance → Simulate 1 min** to cross the start time. The shortcut requires an enabled schedule and is unavailable during watering, testing, calibration or rain pump-out.

When you move the calendar backwards, the controller still protects every date through the last recorded watering. Both **Nxt** and the clock shortcut look beyond that date, even if it is weeks ahead.

To repeat a test, choose **Advance → Reset clock and watering history...** while the controller is idle. Cancel resumes the previous run or advance. Confirming clears the saved watering date and result, sets the controller clock to Windows time, enables **Follow simulation speed** and leaves the simulator paused. Previously watered dates can run again when you resume. The weekly program, [alert history](PHASE-A.md#alert-storage), other settings, rain balances, deferred dose, charts, tank contents and elapsed simulation time are preserved. This command is available only in the Windows simulator.

**Pause** stops virtual time. **Freeze MCU** allows the board to keep operating. **Drop 3.3 V** removes logic power and disarms both channels. Restore it to reboot. The field supply remains independently controllable. Loop stepping is unavailable while the MCU is frozen or unpowered. Time stepping still works.

### Power controls

Start at 24 V with Field link connected and USB power unchecked. Enter Test, rearm, turn on the pump and select the 20 V preset. The field monitor should go low and both channels should disarm while the controller keeps running. Restore 24 V and issue a fresh re-arm. A full loss of DC/DC power with USB unchecked restarts the firmware on recovery.

- Change the input with the slider, numeric field or presets. Use **Thresholds** to edit minimum and restart voltages. Changes apply immediately on OK and last for the current application session, including simulated resets.
- Select a target voltage and duration in milliseconds. **Ramp to target** changes the input gradually. **Temporary dip** switches immediately and restores the prior voltage after that much virtual time. Run or step virtual time to progress. A new profile or manual voltage change replaces the previous profile.
- **USB power** supplies the ESP32 independently in the model. **Drop 3.3 V** on Hardware overrides both sources. The master Power button ends a run. Use the 0 V preset for a supply interruption within a run.
- See [voltage model](HARDWARE.md#voltage-model) for the assumptions and examples.

### Qt setup on a new machine

Install Qt 6.5 or newer for MSVC x64 with Widgets, Test and the Windows and offscreen platform plugins. Point CMAKE_PREFIX_PATH at the kit directory, or reproduce the local setup from SW with Python 3.13 and these commands.

```powershell
python -m venv build/qt-tools
./build/qt-tools/Scripts/python.exe -m pip install aqtinstall==3.3.0
Push-Location build
./qt-tools/Scripts/python.exe -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --archives qtbase -O Qt
Pop-Location
.\build.ps1 -Test
```

The local Qt kit is under build, so deleting that directory also removes it. With Qt present the build includes the virtual controller and offscreen GUI tests. Without Qt the default build retains the eight headless tests. The -Gui option requires Qt. The GUI test saves full, compact and hardware screenshots under build/desktop.

## Headless runner

```powershell
.\build.ps1 -Run
```

The script checks the PlatformIO watercontroller build, builds the native MSVC targets, runs CTest and launches a six-second virtual run at maximum speed. Use `-Release` for optimized binaries. Omit `-Run` or use `-Test` to stop after tests. No hardware connection or upload is involved.

## Example scenario

This run issues re-arm, starts the pump, injects 15 outlet pulses and opens the low float. Times are absolute microseconds from power-up.

```powershell
.\build\Debug\pumpomat_sil.exe --us 4600000 --speed max `
  --at 4030000 rearm-key 0 --at 4051000 rearm-key 1 `
  --at 4072000 rearm-key 0 --at 4093000 rearm-key 1 `
  --at 4114000 rearm-key 0 --at 4135000 rearm-key 1 `
  --at 4156000 rearm-key 0 --at 4177000 rearm-key 1 `
  --at 4198000 rearm-key 0 --at 4219000 rearm-key 1 `
  --at 4240000 rearm-key 0 --at 4261000 rearm-key 1 `
  --at 4282000 rearm-key 0 --at 4303000 rearm-key 1 `
  --at 4324000 rearm-key 0 --at 4345000 rearm-key 1 `
  --at 4366000 pump-key 0 --at 4387000 pump-key 1 --at 4408000 rearm-key 0 --at 4429000 rearm-key 1 `
  --at 4450000 pump-key 0 --at 4500000 pump-key 1 `
  --at 4550000 flow-out 15 --at 4550500 low-ok 0
```

Expect the pump command high at 4,470,000 µs and low at 4,551,000 µs. The series contact cuts coil power at 4,550,500 us. The latch clears at 4,550,750 us. The firmware reacts on the next poll. For automatic float and pulse inputs use [water mode](WATER.md).

Output is tab-separated virtual time, signal and value. Redirect to a file for comparison. The final row reports completed loops. The CLI trims serial line endings. The C++ event log retains them.

| Argument | Meaning |
|---|---|
| `--water` | Enable the default 300 L tank |
| `--initial L` | Enable the tank and set the initial litres |
| `--rain T RATE` | Set collected L/min at time T in microseconds, or use off, light or heavy |
| `--us N` | End time inclusive, default 6000000 |
| `--speed RATE` | 0.5, 1, 2, 10, 100 or max (default). Pacing depends on host performance. |
| `--at T SIGNAL VALUE` | Schedule an input or pulse batch, repeat as needed |
| `--threshold DEVICE MIN RESTART` | Set minimum and restart in mV for converter, monitor, floats, meters, relay or valve |
| `--ramp START TARGET DURATION` | Ramp from current voltage to TARGET mV, times in microseconds |
| `--dip START TARGET DURATION` | Temporary voltage step to TARGET mV, times in microseconds |
| `--help` | Show usage |

| Signal | Value |
|---|---|
| valve-key, rearm-key, pump-key | 0 pressed, 1 released |
| low-fault, high-fault | 0 normal, 1 stuck open, 2 stuck closed. Works with or without --water |
| valve-fault | 0 normal, 1 stuck open (flow), 2 stuck closed (no flow) |
| pump-fault | 0 normal, 1 relay stuck open (off), 2 relay stuck closed (on) |
| in-percent, out-percent | Percentage of generated pulses reported, integer 0–200 |
| low-ok, high-ok | 1 float contact closed, 0 open |
| field-ok | 1 connect field branch, 0 disconnect it independently of converter input |
| mv | Common DC input in millivolts, 0 to 30000 |
| usb | 1 connect simulated USB power, 0 disconnect |
| logic-ok | 0 drop logic supply, 1 power up the MCU |
| freeze | 1 suspend the MCU with outputs held, 0 resume |
| flow-in, flow-out | Sensor edges at that instant, counted with logic and meter power, even if FIELD_OK is low |

Inputs initially read high, outputs low and counters zero. Press and release are separate actions. Allow the four-second animation, 50 ms input qualification and 20 ms key debounce. Counter hardware wraps at 30,000. The firmware can only infer one wrap between samples, so use realistic pulse rates.

## Embedding the runtime

[Runtime.h](targets/sil/Runtime.h) exposes a single-threaded C++17 API. Each instance owns one portable application and a Windows fiber that preserves the firmware stack while delayed. Keep calls on one host thread. Scheduling is cooperative. A firmware loop that never returns or delays can block the host.

- `advance(us)` runs unrestricted through the requested instant, including events and firmware wakeups there. `advance(0)` starts setup at time zero. The 64-bit simulation clock drives wrapping 32-bit milliseconds and microseconds. A constructor offset supports rollover tests.
- `at(t, callback)` schedules external changes even inside firmware delays. Equal-time callbacks run in insertion order before the firmware wakes. Callbacks can schedule other events and read or change I/O. Avoid recursive advancement.
- `stepLoop()` completes the current or next loop, including setup if needed. It stops before the following iteration.
- `play(rate)` enables `tick(elapsedWallUs)`. Feed elapsed time from the host independently of display refresh. `pause()` disables ticking. Explicit time and loop steps still work. `reset()` unwinds firmware, discards scheduled actions, clears traces and returns paused at zero.
- Read `output()`, `input()`, `count()` and `backlight().highAt(t)` to inspect signals. The backlight uses 5 kHz, 12-bit active-low PWM. The runtime computes phase on demand.
- Read `events()` and call `clearEvents()` periodically during long runs. Headless mode records text, serial output and signal changes. The [virtual controller](desktop/Window.cpp) supplies a caller-owned [RGB565 display](desktop/Panel.cpp).

Only explicit firmware delays consume virtual time in this model. SPI transfers, drawing, serial writes and CPU instructions have zero simulated duration. The default buffered intro therefore ends at 4,026,000 µs. This is a deterministic software test environment, with physical timing still subject to bench checks.
