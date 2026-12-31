# Headless SIL test engine

Phase 8.1 provides a C++ controller session and a JSON Lines executable. The client owns the assertions. Phase 8.2 adds a typed Python client and an isolated pytest fixture.

## Windows Test Runner

From the SW folder, run `uv sync --locked` once to install the locked pytest environment. Build and open the Release simulator with `.\build.ps1 -Release -Gui`. The runner uses the project's Python source files and the engine beside the active PumpoMat.exe. This also works for Debug and alternate builds.

1. Open **Test Runner...** in the simulator header. The window discovers pytest cases under `tests/python` and initially checks all cases. Expand a file to see individual tests and parameter variations. Hover over a name to see its full pytest ID.
2. Check or uncheck files or individual cases. **All** and **None** change the entire selection. **Refresh** collects the current scripts again and clears the displayed results. Use it after adding or renaming tests.
3. Click **Run selected**. The selection is fixed for that run. The progress bar and counts cover that selection. The table retains earlier results for cases outside the selection. Test time includes pytest setup, execution and teardown.
4. Select a completed row to inspect its outcome, captured text and any traceback. For tests using the `sil` fixture, the runner also shows the final TFT image, elapsed simulation time, tank level, firmware delivery, physical pumping and supply totals, and active alerts. The image is taken before fixture teardown. Tests without a controller session have text results only.
5. For a failed scenario, click **Open evidence folder** when available to view `state.json`, `trace.csv` and `tft.png`. Use **Select failed** and then **Run selected** to rerun failures.

**Cancel** ends the worker and its test engines. Completed results stay visible. Active and queued cases are marked cancelled. Closing the runner also cancels an active run. Interrupted tests may have no final screenshot or evidence. The main simulator, its clock, virtual NVM and tank settings are independent of the runner. Test scripts execute as local Python code.

The GUI uses the SW folder's `.venv` first, then the Python interpreter found at build time or python.exe on PATH. Discovery errors appear in the details pane. Fix the reported problem and use **Refresh**. The command-line pytest workflow below remains available.

## HTML reports and signal plots

After a Windows Test Runner run, click **Open report** to launch the report in your default browser. Each run gets its own file under `SW/build/sil-reports/run-*.html`. Discovery alone does not produce a report. The runner saves an incomplete copy after collection and each completed scenario. If cancelled, the latest saved copy marks remaining cases unfinished. Cancellation before collection finishes may leave no file.

For a command-line report from the SW folder, run

```powershell
uv run --locked python -m pytest tests/python --sil-report build/sil-reports/manual.html
```

Use `-k water_now` or other pytest selectors to narrow the run. An existing report at the requested .html path is replaced. The standard CTest Python suite writes `sil-reports/<configuration>/suite.html` under the current build directory. Test failures still produce a report and retain their normal failing exit status.

Open the file locally with JavaScript enabled. The report embeds its scripts, trace data and available TFT images and needs no network connection. It includes captured output and failure text, so review it before sharing.

- Filter by outcome or search the pytest ID or description. Pick a scenario to inspect its test duration, final simulation time, TFT image, water measurements, alerts and any assertion traceback.
- Choose which signals to show. Up to eight appear initially. Each track has its own vertical scale. All share elapsed simulation time. Move the cursor to read the last recorded value, click to pin, drag across an interval to zoom and use **Full range** to reset.
- Teal shows observed values. Digital events use steps. Lines between periodic measurements are visual guides. Orange diamonds mark expected numeric or boolean values. Dashed orange lines mark response deadlines. Use **Inspect interval** to focus on a timing check.
- **Save CSV** downloads the retained points, including text events. Expand the state and event sections for more detail. The report flags dropped points. Tests without the sil fixture have pytest results only.

### Recording expected values

```python
def test_dose(sil):
    sil.boot()
    sil.advance(0.1)
    sil.record(events=["pump-coil", "pump-relay"],
               samples=["water.pumpedL", "firmware.deliveredMl"], period_us=50_000)
    sil.water(2)
    sil.advance(5)
    sil.check("water.pumpedL", 2, tolerance=0.01)
    sil.check("hardware.pump.engaged", False)
    sil.trace().assert_response(("pump-coil", 0), ("pump-relay", 0), within_us=10_000)
```

`sil.check` reads a scalar snapshot field without advancing time. It records expected and observed values before raising on a mismatch. Numeric tolerance is absolute and defaults to zero. Strings appear in the comparison list. Ordinary Python assertions still work and produce tracebacks on failure. Use `sil.check` for explicit plot markers.

The report captures the final recording, including attempted `trace.assert_response` comparisons. A deliberately caught assertion can appear as a mismatch in a passing test. Pytest determines the scenario outcome. A successful `reset()` or `record()` starts a new comparison history. Save evidence first if you need an earlier recording.

## Python and pytest

From the SW folder in PowerShell, use Python 3.10 or later and uv. The Python client uses only the standard library. The test suite also needs pytest.

```powershell
uv sync --locked
.\build.ps1 -Release -Test
uv run --locked python -m pytest -v
```

The build registers the entire Python suite as one CTest test named `python_scenarios` when Qt Core and pytest are available. CMake checks the SW folder's Windows .venv first, then its discovered Python interpreter. Without pytest the native tests still run. The last command above is useful for seeing individual scenario results or rerunning a test with `-k water_now`.

CTest passes the exact executable built for the selected configuration. For a direct run, use `--engine .\build\Debug\pumpomat_engine.exe` to override the default Release executable. An explicit path takes precedence over the `PUMPOMAT_ENGINE` environment variable.

### Automated regression suite

Phase 8.8 adds [15 end-to-end cases](tests/python/test_regression.py) to the existing Python suite. Each starts a fresh controller with simulated water and hardware. Tests use virtual time and need no internet connection, saved GUI profile or physical board.

Run the entire suite with the Release build above. To run just these cases, select **None** in the Windows Test Runner, check **test_regression.py** and click **Run selected**. For a separate offline report after building, run this from the SW folder.

~~~powershell
uv run --locked python -m pytest -v tests/python/test_regression.py --sil-report build/sil-reports/regression.html
~~~

| Area | What the cases verify |
| --- | --- |
| Manual delivery | A small tank forces three refills without overlapping coils. A separate 75 L job crosses the 30,000-pulse counter boundary. |
| Weekly delivery | A Monday dose consumes 7 L of rain credit, refills and persists across a reboot in both metered and timed modes. |
| Heavy rain | Automatic discharge earns credit once when pumping stops. Rain outruns the pump, overflow occurs and the system recovers when rain ends. |
| Calibration | All four inlet and outlet meter combinations go through the panel. Save persists volume, timing and meter settings. Cancelling during filling preserves the original settings. |
| Faults and recovery | An 18 V supply trips the field interlock. A jammed valve reaches the timed limit. Double readings trip each volume guard. A blocked pump requires acknowledgement before a successful retry. |

Compare the physical pumped volume with the controller's delivered volume in the plots. The timed weekly case allows a 1 L difference because two simulated pump starts consume time before flow begins. The metered case checks actual delivery within 0.02 L. These tolerances apply to the simulated equipment in these tests.

### Write a scenario

Save tests in `tests/python/test_*.py`. The `sil` fixture starts a fresh, unbooted engine for each test and closes it even when an assertion fails. See the [watering scenarios](tests/python/test_watering.py) and [session tests](tests/python/test_session.py).

```python
from pumpomat_sil import Session


# Precondition
#   The tank holds 150 L and no rain is falling.
# Execution
#   Request 2 L and wait five seconds.
# Expected result
#   The job ends without alerts and delivers at least 2 L but less than 2.1 L.
def test_two_litres(sil: Session):
    sil.reset(initial_l=150, rain_lpm=0)
    sil.boot()
    sil.advance(0.1)

    sil.water(litres=2)
    end = sil.advance(5)

    assert not end.firmware.manualBusy
    assert end.firmware.deliveredMl >= 2000
    assert 2 <= end.water.pumpedL < 2.1
    assert not end.firmware.activeAlerts
```

Place the three headings above the test, before any decorators, in one uninterrupted comment block. Wrap long lines with another `#` line. In parameterized tests, use a name in braces such as `{rate} L/min` to show the value for each case. Select a test in the Windows Test Runner to read its description before running it. Refresh discovery after editing. Each HTML report keeps the descriptions collected for that run, even for unfinished cases. Tests without comments still run.

Outside pytest, use `with Session() as sil:` in a script run from the SW folder. Pass `engine=...` to select another executable. The client negotiates protocol version 1 at startup and exposes `sil.commands`.

Simulation actions return an immutable [Snapshot](pumpomat_sil/state.py) with time_us, utc_us, loops, firmware, hardware and water. Nested field names match the JSON interface. Earlier observations stay unchanged as the simulation advances.

| Python call | Effect |
| --- | --- |
| `sil.reset(initial_l=150, rain_lpm=0)` | Start over with fresh virtual storage. Both keywords are optional. |
| `sil.boot()`, `sil.status()`, `sil.step()` | Finish startup, observe without advancing, or finish one loop. |
| `sil.advance(0.1)`, `sil.advance_us(100000)` | Advance by seconds rounded to microseconds, or by exact microseconds. |
| `sil.rain(lpm=3)` | Change the collection rate. |
| `sil.press("left")` | Press left, middle or right on the virtual controller. |
| `sil.water(litres=2)`, `sil.stop()` | Request watering or submit a stop through the firmware. |

A rejected request raises `CommandError` with command, code and time_us. Inspect the state with `sil.status()` or use `pytest.raises(CommandError)` for expected rejections. An executable launch failure, broken connection or response timeout raises `EngineError`. The default timeout is 30 wall-clock seconds per response and can be changed with `Session(timeout=60)`.

## Stats regression scenarios

Select **test_stats.py** for [history and panel checks](tests/python/test_stats.py) or **test_watering_season.py** for [seasonal scenarios](tests/python/test_watering_season.py). Click **Run selected**. The seasonal cases cover the three worked examples, a dry week, winter restart, a limited dose, missing time, failed storage, lost pulses and interrupted power. The native wifi_sil test checks offline accounting through reconnection. Each case starts an isolated engine. The final TFT screen appears in the runner and the offline report. The **Recorded comparisons** section includes expected and observed values for each statistics check.

Select **test_et0_season.py** for the [26-week Manual and Automatic comparison](ET0-PLAN.md#et₀-8--season-comparison). Both modes use the same measured storms, daily weather and outage dates. The test checks scheduled deliveries, the cap, fallback, recovery and YTD coverage.

Select **test_forecast_season.py** for [Open-Meteo seasonal checks](tests/python/test_forecast_season.py). These compare 26 scheduled starts with forecasts enabled, disabled and absent. They also verify the effect of storm timing, repeated false alarms, credit ageing, clock corrections, winter storage and a power cut. The tests supply hourly forecasts and operate the simulated high float independently.

Select **test_et0.py** for [daily evapotranspiration replay](ET0-PLAN.md#daily-replay-in-sil). The scenarios cover missing observations, clock changes, source replacement and offline recovery. Scheduled runs compare preview, demand, actual delivery, rain savings and outstanding debt. A zero share with no debt produces `no-demand` in both `firmware.nextOutcome` and the saved occurrence.

Select **test_open_meteo.py** to run the desktop HTTP client against a loopback service. This includes [ET₀ acquisition](ET0-PLAN.md#live-open-meteo-retrieval) across short and long days, failed requests, retry and independence from the rain forecast. The optional live Berlin check uses a separate temporary profile and never runs in the Python suite.

From **SW**, generate a separate report with the local Release engine.

```powershell
uv run --locked python -m pytest -q tests/python/test_stats.py tests/python/test_watering_season.py --engine build/Release/pumpomat_engine.exe --sil-report build/sil-reports/watering.html
uv run --locked python -m pytest -q tests/python/test_forecast_season.py --engine build/Release/pumpomat_engine.exe --sil-report build/sil-reports/forecast-season.html
```

Use `sil.stats("week", saved_ml=7000, writes=2)` to read committed history and assert exact integer or boolean fields. Omit expectations to inspect the returned dictionary. Periods are `day` (default), `week`, `month` and `year`. Optional `on=datetime.date(...)` selects the containing period in the controller's local calendar. The default is today. Weeks start on Monday. The current period ends today. Missing time, future dates and periods crossing the retained boundary raise `CommandError`. The query never steps the simulation or writes history.

| Fields | Meaning |
| --- | --- |
| `manual`, `scheduled`, `saved`, `collected`, `pump_out`, `demand`, `tap_fill` | Append `_ml`, `_um` or `_estimated` for millilitres, micrometres or the estimate flag for each series. |
| `lawn_um` | Estimated rainfall plus applied pump-out, manual and scheduled depths. `pump_out_um` uses the lawn area and `collected_um` uses the collection area. |
| `watered_ml`, `active_days`, `saved_permille` | Total delivery, days with recorded events, and tenths of a percent saved. Savings use saved divided by saved plus scheduled delivery. A value of −1 means the denominator is zero. |
| `writes`, `bytes_written`, `slots` | Successful logical file replacements, cumulative encoded bytes written and occupied week slots for the entire virtual NVM image. Counters survive power cycles and follow named images. They do not measure physical flash wear. |

## Preconditions and restarts

Use `reset` to prepare an unbooted board. The firmware loads the requested storage during `boot()`. This example schedules 6 L across three mornings and cuts power during Monday's 2 L dose. See [the full scenarios](tests/python/test_preconditions.py).

```python
from datetime import datetime, time, timedelta, timezone
from pumpomat_sil import Session, weekly


def test_power_cut(sil: Session):
    due = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
    plan = weekly(days=["Mon", "Wed", "Fri"], start=time(5), litres=6)
    sil.reset(initial_l=150, settings={**plan, "usable_ml": 240000},
              clock=due - timedelta(seconds=10), zone="UTC")
    sil.boot()
    sil.advance_to(due + timedelta(seconds=1))
    assert sil.status().hardware.pump.engaged

    restored = sil.power_cycle(off_seconds=1.25)
    assert sil.nvm().last.outcome == "claimed"
    sil.boot()
    assert sil.advance(5).water.pumpedL == restored.water.pumpedL
```

### Firmware settings

Pass a partial [Settings dictionary](pumpomat_sil/preconditions.py) to reset. Omitted fields use firmware defaults. Invalid combinations are rejected before replacing the current board. These values configure the controller's model of its tank and meters. Physical tank capacity, rates and pulse generation remain independent.

| Group | Fields and units |
| --- | --- |
| Weekly watering | Use `weekly(days=["Mon", "Thu"], start=time(5, 30), mm=1.5, use_rain=True)` or specify whole litres. The target covers the week. Start is local controller time. Raw fields are weekly_enabled, weekly_days (Monday bit 0), weekly_minute (since midnight), weekly_depth, weekly_target (tenths of mm when depth is true, otherwise litres) and weekly_rain. |
| Meters and tank | inlet and outlet are booleans. inlet_ppl and outlet_ppl are pulses per litre. usable_ml is the float span. fill_ms_per_l and drain_ms_per_l are milliseconds per litre. |
| Protection | run_limit_l, no_flow_s, timeout_percent (110 to 200 in steps of 5), off_flow_l, rain_limit_minutes (121 means unlimited), rain_pump_l and rain_timeout_s. |
| Rain | collect_area10 and water_area10 use tenths of a square metre. rain_retention_permille defaults to 850. rain_memory_days spans 1–14 local dates. rain_cap10 and minimum10 use tenths of a millimetre. |
| Display | backlight_percent and screen_minutes (0 means never). |

An enabled weekly plan with outlet metering disabled requires `approve_timed_weekly=True`, a usable tank span and a valid dose within the timed limit. Timed delivery cannot verify actual flow. Set `rain_mm` on reset for stored credit up to the configured cap. Use `rain_lpm` separately for ongoing physical collection.

### Storage and power

- `sil.nvm()` reads committed settings, rain depth and timestamp, deferred debt in microlitres, last weekly occurrence and saved alert IDs without forcing a write. The occurrence day counts local dates from 1970-01-01. A claimed date prevents automatic replay after a mid-job outage.
- `sil.nvm(save_as="wet")` copies both complete NVM records including calibration and alert history. `sil.reset(nvm="wet", clock=when, initial_l=120)` restores them into a fresh board. Supply the clock and physical conditions independently. A named image cannot be combined with settings or rain_mm. Up to 32 names of 1 to 64 characters are retained in this session only. Reusing a name replaces the image.
- `sil.reset()` starts with blank storage, default tank and no clock. Named copies remain available until the session closes.
- `sil.power_cycle(off_seconds=1)` disconnects USB and input voltage for one microsecond to one hour. It restores power and returns before firmware startup. Use `boot()` to finish the splash and first loop. Tank physics, rain, elapsed time and the simulated external clock continue through the outage. Unsaved edits and pending writes are lost.

### Calendar

Supply a timezone-aware datetime at a whole second after the Unix epoch and before 2100 UTC. The controller uses Europe/Stockholm with firmware daylight saving rules by default. Select `zone="UTC"` for a fixed offset. The host timezone and network are never consulted.

- `sil.set_clock(when, zone="UTC")` changes the time immediately without running physics or erasing history. Omit zone to keep the current one. Use `None` for loss of synchronization. The next firmware iterations process the change.
- `sil.advance_to(when)` runs all intervening physics and firmware in chunks of at most one hour. Large spans can take time. For fast setup, initialize the clock shortly before the event. Allow for the startup animation and interlock settling.
- `state.utc_us` is the simulation calendar in Unix microseconds (zero when unavailable). `state.time_us` is elapsed simulation time. The firmware sees whole UTC seconds. Use a short additional advance when checking outputs after a schedule boundary.

## Hardware and fault injection

Phase 8.4 uses the same board, power thresholds, relay delays, meter counters and water model as the interactive simulator. See [the hardware scenarios](tests/python/test_lab.py) for runnable examples.

### Example with a scheduled fault

```python
def test_blocked_pump(sil):
    sil.reset(initial_l=150, settings={"no_flow_s": 1})
    sil.boot()
    sil.advance(0.1)
    start = sil.water(10)
    sil.inject(at_us=start.time_us + 1_000_000, pump_lpm=0)
    sil.clear_faults(at_us=start.time_us + 4_000_000)

    blocked = sil.advance(1.2)
    assert blocked.hardware.pump.engaged
    assert blocked.water.outletLpm == 0

    stopped = sil.advance(2)
    assert "E03" in stopped.firmware.activeAlerts
    assert not stopped.hardware.pump.command
    assert sil.advance(1).water.pumpRateLpm == 50
```

### Configure the physical test bench

```python
sil.reset(
    initial_l=400,
    physics={"capacity_l": 500, "low_l": 50, "high_l": 450,
             "pump_lpm": 60, "outlet_ppl": 220},
    thresholds={"converter": (9000, 9500), "monitor": (20000, 22000)},
    settings={"outlet_ppl": 450},
)
```

The example generates 220 pulses per physical litre while firmware assumes 450. The actual and configured volumes can diverge. All fields in [Physics and Thresholds](pumpomat_sil/preconditions.py) are optional. Use `initial_l` for the starting level. Choose float positions and a starting level that fit the capacity.

| Reset option | Fields |
| --- | --- |
| physics | capacity_l, low_l, high_l, hysteresis_l, inlet_lpm, pump_lpm, leak_lpm, inlet_ppl, outlet_ppl, startup_ms and float_delay_ms |
| thresholds | converter, monitor, floats, meters, relay and valve. Each pair gives minimum and restart millivolts with 0 < minimum ≤ restart ≤ 30000. |

Volumes and rates use 0 to 100000 litres or L/min with millilitre precision. The tank requires positive capacity and hysteresis, with low plus twice hysteresis strictly below high. Physical pulse calibration accepts 1 to 1000000 pulses/L. Integer delays accept 0 to 3600000 ms.

### Apply or schedule changes

Call `sil.inject(...)` immediately or add `at_us=state.time_us + 500_000` to schedule half a second after a snapshot. This is absolute elapsed simulation time in microseconds. Submitting an event leaves time unchanged. Past times and invalid changes are rejected before anything is applied. Events at the same future timestamp run in submission order before the firmware wakes. A 1 ms physical tick ending at that timestamp completes first. Advance past the boundary to observe resulting flow, GPIO filtering and firmware reactions.

| Keyword | Meaning |
| --- | --- |
| low_float, high_float | `"open"`, `"closed"` or `"normal"` for the electrical contact. The water model continues tracking the real float. |
| pump_relay, valve | Same three values. Closed pump contacts force the motor on. An open valve passes inlet water. Normal restores the position determined by the driver and mechanical delay. |
| inlet_percent, outlet_percent | Integer pulse reporting from 0 through 200. Use 100 for normal. |
| inlet_pulses, outlet_pulses | Add 1 to 4294967295 electrical edges subject to power, scaling and PCNT wrap. No water is added or removed. |
| settings_write_failure | Use `sil.inject(settings_write_failure=True)` to reject settings and schedule claim writes. Chart and alert storage remain available. Restore with `sil.clear_faults()`. |
| inlet_lpm, pump_lpm, leak_lpm, rain_lpm | Change available flow, tank leakage or ongoing rain. A zero pump rate simulates blockage. Use a restricted inlet rate and stuck-open valve for a slow valve leak. |
| voltage_mv | Set 0 to 30000 mV immediately. Add either ramp_us for a linear ramp or dip_us for a temporary level. Durations are 1 to 3600000000 µs. A new voltage command supersedes an active ramp or dip. |
| usb, field_connected, logic_enabled | Boolean controls for the independent USB supply, field link and MCU logic supply. The external simulation calendar continues across brownouts. |
| frozen | Pause the powered CPU while physical time, interlocks and hydraulics continue. Use advance to run the bench while frozen or unpowered. |
| left, middle, right | True holds the button down, false releases it. Use timed changes for key holds and bounce. |

Unspecified fields retain their values at execution time. Clear one fault by restoring its normal value. `sil.clear_faults()` also accepts at_us. It restores normal contacts, 100% reporting, the configured tank rates, 24 V with USB off, connected field and logic, running MCU and released buttons. It keeps rain, accumulated water and pulse counts, saved records and future events. It does not acknowledge latched firmware errors. A fresh reset discards pending changes.

### Controller Test actions and observations

Use `sil.control("enter")`, then `sil.control("rearm")`, followed by `pump_on`, `pump_off`, `valve_on` or `valve_off`. Exit with `sil.stop()`. These requests use the firmware's local Test routes. Inspect the resulting state to see whether the interlocks allowed the action.

Compare water.lowClosed and water.highClosed with hardware.pump.contact and hardware.valve.contact. Each channel also exposes sensed (filtered input), rearm, armed, command, driver, coil and engaged. Check hardware.logicOk and hardware.frozen before relying on firmware observations. Hardware reports power rails, active overrides, key levels, LED and backlightHighTicks (active-low PWM out of 4096). Water exposes available rates, actual inlet/outlet/leak/spill rates, cumulative litres, startup and dry-run state.

## Recording and assertions

The engine timestamps board changes at the event source and can sample selected snapshot fields at a fixed interval. Both use elapsed simulation microseconds. The Python client evaluates assertions. See the [observation tests](tests/python/test_observations.py).

```python
def test_relay_release(sil):
    sil.boot()
    sil.advance(0.1)
    sil.record(events=["pump-contact", "pump-coil", "pump-relay", "low-ok"],
               samples=["water.pumpedL", "hardware.pump.engaged"], period_us=50_000)
    sil.water(10)
    running = sil.wait_until(lambda s: s.water.pumpedL > 0, timeout_us=2_000_000,
                             description="water begins flowing")
    sil.inject(at_us=running.time_us + 137, low_float="open", frozen=True)
    sil.advance(0.1)
    trace = sil.trace(stop=True)
    trace.assert_sequence(("pump-contact", 0), ("pump-coil", 0),
                          ("low-ok", 0), ("pump-relay", 0))
    trace.assert_response(("pump-contact", 0), ("pump-relay", 0), within_us=10_000)
```

The test freezes the firmware so the hardware interlock must release the pump. The current model has a 250 µs float filter and a 5 ms relay release delay. These are simulation assumptions awaiting bench measurements.

### Selecting signals

- A new session or reset starts a rolling trace of 4096 events. Call `sil.record(...)` to replace it. Use `capacity` from 1 to 65536 points. Each event and each scalar sample uses one point. The oldest points roll off first. Check `trace.dropped` for data loss. Both trace assertions reject incomplete recordings.
- Omit `events` for the runtime event stream with LED logging off. Explicitly include `"led"` for blink tests. Use `events=[]` with samples for periodic readings alone. Event filters match exact, case-sensitive source names. Digital transitions use 0 and 1. No initial transition is synthesized.
- Use `samples` for scalar fields such as `firmware.manualBusy`, `firmware.activeAlerts`, `water.volumeL`, `hardware.pump.coil`, `loops` or `utcUs`. The first sample is immediate. Subsequent samples occur after the water tick and queued inputs at that timestamp, before the next firmware wake. Firmware status reflects the most recent publication. The default period is 100000 µs, adjustable from 1000 to 3600000000 µs. Each list accepts up to 64 distinct names.
- `sil.trace()` copies the current trace without changing time. `sil.trace(stop=True)` freezes the recording while the simulation can continue. `trace.select("pump-relay")` returns matching points with time_us, signal and value. `trace.save_csv("build/relay.csv")` exports all retained points in emission order.

| Event group | Examples |
| --- | --- |
| Pump | pump, pump-contact, pump-cmd-pin, pump-arm-pin, pump-edge, pump-armed, pump-driver, pump-coil, pump-relay |
| Valve | valve, valve-contact, valve-cmd-pin, valve-armed, valve-driver, valve-coil, valve-open |
| Inputs | low-ok, high-ok, field-ok, valve-key, rearm-key, pump-key, pcnt-in, pcnt-out |
| Power | input-mV, converter-5v, logic-3v3, field-24v, float-supply, meter-supply, usb |
| Faults and water | low-fault, high-fault, pump-fault, valve-fault, in-percent, out-percent, rain-L/min, inlet-L/min, pump-L/min, leak-L/min, overflow, dry-run |
| Controller | system, serial, backlight, led |

### Timing checks

`trace.assert_sequence(...)` finds an ordered subsequence, allowing unrelated events between matches. It returns the matched points. `trace.assert_response(trigger, response, within_us=...)` pairs each trigger with a distinct later response in FIFO order, returning the measured delays. Equal timestamps use emission order. The limit is inclusive. A missing trigger, missing response or late response fails the check. Run through the final response window before asserting.

`sil.wait_until(predicate, timeout_us=..., step_us=10000)` checks the current snapshot and advances in bounded steps through the exact deadline. It returns the first matching observation. For short pulses that may fall between polls, use exact events.

### TFT screenshots and failure evidence

`shot = sil.screenshot("build/home.png")` saves the last presented 160 × 128 TFT image. Omit the path for an in-memory frame. Inspect `shot.labels`, `shot.pixel(x, y)` for an RGB tuple, `shot.rgb`, `shot.time_us` and `shot.revision`. The headless engine shares the desktop GFX renderer and partial transfer logic. The PNG shows framebuffer colours before backlight dimming. Check hardware.backlightHighTicks for PWM state. Capturing a frame never advances time.

Call `sil.save_evidence("build/example")` to write a PNG, CSV trace and JSON containing the snapshot, committed NVM, key labels and trace metadata. The pytest fixture attempts this automatically on test failure while the engine is available. Find the unique directory in the failure report under **SIL evidence**. The default parent is `build/sil-failures` under SW. Override it with `--sil-artifacts`. If the engine has crashed, pytest retains the original error and reports any capture failure.

## Run a two-litre watering scenario

In PowerShell from the SW folder, build with Qt 6.5 or later installed as described in [SIL.md](SIL.md). The engine requires Qt Core. Desktop builds also link Qt Network for the loopback weather fixture. Run `build/Release/network_tests.exe --live-weather` separately for an optional public HTTPS check using an isolated Berlin example profile. CI never invokes this option. The existing pumpomat_sil CLI can still build without Qt.

```powershell
.\build.ps1 -Release -Test
Get-Content .\tests\scenarios\water-now.jsonl |
  .\build\Release\pumpomat_engine.exe |
  ForEach-Object {
    $reply = $_ | ConvertFrom-Json
    if (!$reply.ok) { throw $reply.error.message }
    if ($reply.id -eq 6) {
      $reply.result.firmware | Select-Object manualBusy, deliveredMl, activeAlerts
      $reply.result.water | Select-Object pumpedL, volumeL
    }
  }
```

The [example](tests/scenarios/water-now.jsonl) starts with 150 L, boots the controller and allows 100 ms for the interlocks to settle. It requests 2 L and samples after one and five seconds. At the final sample expect manualBusy to be 0, deliveredMl at least 2000 and pumpedL between 2 and 2.1. Meter quantization and relay timing can produce small differences between measured and physical delivery.

## Protocol version 1

Start one process per independent session. Write one UTF-8 JSON object per line to stdin and read one flushed reply per line from stdout. Each request is limited to 65,536 bytes excluding the line ending. EOF closes the session. No server, real clock synchronization or user settings files are involved. Waiting between requests leaves simulation time unchanged.

```json
{"version":1,"id":"sample","cmd":"advance","args":{"us":100000}}
```

Only `cmd` is required. The optional `version` defaults to 1. The engine echoes a valid `id` (string or integer from 0 to 9007199254740991). Supply arguments in an object. Unknown fields are rejected.

| Command | Arguments and effect |
| --- | --- |
| hello | Return the supported command names in result.commands. |
| reset | Create a fresh runtime at time zero with empty virtual NVM. Optional initialL from 0 to the configured capacity (default 150) and rainLpm from 0 to 100000 (default 0). Optional physics and thresholds configure the bench. Optional utc and zone set the calendar. Use settings and rainMm to seed records or nvm to restore an image. |
| clock | Set utc in Unix seconds (0 disables synchronization, maximum 4102444799). Optional zone is UTC or Europe/Stockholm. |
| nvm | Read committed records. Optional nvm names a copy to retain. Settings keys match Python. |
| stats | Read committed totals. Optional period is day, week, month or year. Optional day is a local integer day since 1970-01-01. See [Stats regression scenarios](#stats-regression-scenarios). |
| power_cycle | Cut board power for offUs microseconds (1 to 3600000000) and return at power restoration. |
| boot | Run through startup and the first firmware loop if needed. |
| status | Read the current snapshot without advancing time. |
| step | Finish one firmware loop, including startup if necessary. |
| advance | Run for us microseconds, an integer from 1 to 3600000000. This can include startup. |
| forecast_fixture | Desktop builds only. Attach the HTTP adapter to a test service at 127.0.0.1. Pass port (1–65535) and optional timeoutMs (50–10000). Advance in small steps to process replies. Reset detaches the service. |
| forecast | Replay optional hours as rows of [offset from next full UTC hour, rain mm, showers mm, probability %]. Use increasing integer offsets 0–500, each depth 0–999 and integer probability 0–100. An empty array means dry. Omit hours to keep the timeline. Optional online, fail, latencyMs (0–600000) and refresh (default true). |
| et0 | Replace the daily timeline with `days`, up to 366 ascending [YYYY-MM-DD, mm] pairs after 1970-01-01. Use unique local dates and 0–655.35 mm per day, rounded to hundredths. Optional `zone` defaults to the controller zone (UTC or Europe/Stockholm). Optional `latencyMs` is 0–600000. Missing dates are unknown. An empty list removes all observations. The source shares the forecast connection and failure switch but has its own timing. |
| rain | Set collected rain in lpm from 0 to 100000. |
| press | After boot, send a left, middle or right key via the key argument. Hold for 30 ms and release for 30 ms. |
| water | Request an integer dose in litres from 1 to 3000 through the local firmware route. The configured run limit, meter requirements and interlocks still apply. |
| stop | Submit a stop request through the firmware route. Advance time to observe shutdown. |
| control | Submit a Test action using the action string listed above. |
| inject | Use the Python keyword names above with optional atUs for the absolute timestamp. |
| clear_faults | Restore the bench defaults described above, optionally at atUs. |
| record | Replace the trace with optional events, samples, periodUs and capacity. Returns a snapshot. |
| trace | Read startUs, endUs, active, dropped and points as ordered [timeUs, signal, value] rows. Optional stop freezes the trace. |
| screenshot | Return width, height, revision, labels and base64 pixels in rgb565le format, row-major from the top left. |
| quit | Return an empty result and exit. |

Every reply includes version, ok and timeUs (elapsed simulated microseconds). On success, result contains a snapshot except for hello, nvm, stats, trace, screenshot and quit. Snapshots include utcUs for the simulated calendar. Check the resulting state for actual operation after a command is accepted.

- **loops** counts completed firmware iterations.
- **firmware** uses the dashboard status format, including integer flags (0 or 1), requestedLitres, deliveredMl and activeAlerts.
- **hardware** exposes pump and valve command, armed, coil and engaged booleans, fieldOk, millivolts and raw inletCounter and outletCounter values.
- **weather** reports state, reason, connected, busy, requests, successes, failures, updatedUtc, nextRefreshUtc, rainUm (−1 when unavailable) and nextForecastMl (deferred by forecast). Enable with `forecast_enabled=True` in reset settings. Optional `forecast_hours` and `forecast_pop` follow Setup limits. [Python examples](tests/python/test_weather.py) use synthetic coordinates and a deterministic clock.
- **weather.et0Source** is manual, fallback or calculated. `et0Total100` is the seven-day total in hundredths of a mm (−1 if unavailable). `et0Target10` is the weekly preview in tenths of a mm (−1 for litres). `et0Capped`, `et0Busy`, `et0Requests` and `et0Revision` describe the calculation and replay. Use `et0_automatic=True` with forecast enabled and depth units. Optional `et0_factor_percent` and `et0_maximum10` follow the [ET₀ validation rules](ET0-PLAN.md#settings-and-storage).
- **water** reports physical volumeL, suppliedL, pumpedL, collectedL, overflowL, inletLpm, outletLpm, rainLpm, dry, lowClosed and highClosed.

Failures include error.code and error.message. A malformed or oversized line produces invalid_json or too_large and the next line remains usable. Other codes include unsupported_version, invalid_request, unknown_command, unknown_nvm, invalid_argument, not_ready, rejected and runtime_error. Restart the session after an unexpected runtime_error. The embedded C++ session also returns closed after quit.

The [process tests](tests/engine_tests.cpp) exercise request framing, error recovery, deterministic replay, physical delivery, button input, settings isolation and shutdown.
