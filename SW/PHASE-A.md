# Operating the Phase A controller

[Development plan](FIRMWARE-PLAN.md) · [Windows SIL](SIL.md) · [Original wiring](BASELINE.md) · [Browser](NETWORK.md)

## Quick start

After the Sprinkl splash, release any held buttons. The left, centre and right buttons keep their original wiring. In Windows use **V**, **R** and **P** or click the matching buttons. Read the action directly above each key. A press or release must last at least 20 ms of controller time.

| Page | Left | Centre | Right |
|---|---|---|---|
| Home | [Water](PHASE-B.md) | Setup | Stats. |
| Stats. · Watering | Home | Options | YTD |
| Stats. · Year to date | Home | Chart | Rain |
| Stats. · Rain collected | Home | Options | Pump-out |
| Stats. · Auto pump-out | Home | Options | Water |
| Chart options | Done | Next | Browse, Change or Go |
| Browse history | Older | Done | Newer |
| Alerts | Back | Previous, Clear or Ack | Next |
| Test before rearm | Back | Rearm | Unassigned |
| Test after rearm | Toggle valve | Exit | Toggle pump |
| Test with a command on | Toggle valve | Home | Toggle pump |
| Home during Test | Unassigned | STOP both | Test |
| Home during manual watering | Manual job (Water) | STOP | Unassigned |
| Test after outlet trip | Back | Ack | Unassigned |
| Setup | Home or Cancel | Next | Open, Change, +1 s, Edit or Save |
| Rain volume | −1 L | Done | +1 L |
| Rain timeout | −1 s | Done | +1 s |
| Rain pump-out | | STOP | |

**Sprinkl Home** shows the local weekday and clock, tank, inlet and outlet rates, rain credit and the last and next weekly events. The round status light on Home and every menu follows the physical LED. Each two-second cycle shows one long green flash for normal operation, two short yellow flashes for a warning or three short red flashes for an error. The light dims between flashes and the Wi-Fi ring stays steady. Open **Setup → Alerts** for the cause. **Stats.** shows delivered water in blue and spent rain credit in green. Open **Options** to choose weekly or monthly bars, litres or mm, and Current, Previous or Both. Select **Browse history** and press **Older** or **Newer** to move the underline one bar per press. Holding a button does not repeat. In Both mode the earlier period is outlined on the left and the main period is solid on the right. Weekly comparisons go back 52 weeks. Monthly comparisons use the same month one year earlier. Amber lines indicate partial periods and crosses mark dates outside retained history. A dash marks a week without recorded activity and a tilde marks estimates. **YTD** shows delivery and savings since 1 January, with the percentage of total demand covered by rain credit. Select **Rain** for estimated collection in cyan and **Pump-out** for automatic discharge in amber. Both charts share the selected scale and show litres and equivalent mm over the collection area. Pump-out may include water already in the tank. A tilde marks totals containing an estimate, including timed discharge. **Setup → Test** shows field power, tank status, pump and valve commands, and pulse counts for enabled meters. Commands and rearm indicators describe firmware outputs. Verify actual operation against the meters and hardware.

**Tank level** uses **Setup → Usable tank**, the volume between the low and high floats. Enter it manually or use [adaptive calibration](PHASE-B.md#adaptive-calibration). Changing the volume invalidates the previous percentage until a float provides a reference. The two dots turn green when water reaches their respective floats. Hollow dots indicate dry floats and amber rings indicate unavailable signals. The low and high contacts set the endpoints at 0% and 100%. In between, the firmware adds inlet volume and subtracts outlet volume. Each channel independently uses meter pulses or elapsed command time. The tap shows inlet flow and the pump shows outlet flow. A falling drop and spinning impeller indicate flow from the selected source. Timed flow is an estimate. Unmetered rain, leaks and overflow can make the displayed level inaccurate between float events.

The display shows **--%** until a float provides a reference and the usable capacity is known. A restart between floats, a supply failure, conflicting float signals or unreliable flow invalidate the estimate. The controller never reads the simulator's water volume directly.

Under **Setup**, edit **Backlight** from 1% to 100% (default 50%). Brightness previews while adjusting. **Screen timeout** cycles through 1–10 minutes and Never. The default is 5 minutes. Select **Save settings** to keep the changes after a restart.

After the last key is released, the timeout turns off the backlight. The controller continues running, including watering, alerts and network controls. Press and release any key to wake the screen. This first press does nothing else, even when held. To stop an active job from a dark screen, wake it first and then press the key labelled STOP. The browser STOP remains available independently.

**Lst** shows the last scheduled outcome and **Nxt** previews the next rain-adjusted dose. Completed and upcoming volumes show litres and the equivalent depth in millimetres. Completed jobs retain the area used when the job started.

A diagonal blue triangle and **--%** mean the floats place the level between low and full, but the controller has no numeric estimate. The triangle disappears if the field supply or float readings are invalid.

For a fixed weekly target, open [Weekly watering](FIRMWARE-PLAN.md#weekly-timer-and-clock) in Setup. The program is disabled by default.

To reset the Home rain credit once, select **Setup → Clear rain meter → Open**. Review the current balance and press **Clear** to save zero immediately or **Cancel** to keep it. This leaves rain collection enabled, preserves the cap and does not save other pending edits. The separate full-to-full estimate and flow counters are unchanged.

**Rain credit** represents water that rain has already supplied to the lawn. The rain cloud on Home shows the equivalent litres and rain depth in mm, each rounded to the nearest whole unit. Edit the following under **Setup**, then select **Save settings**.

| Setting | Default | Meaning |
|---|---:|---|
| Collect area | 30 m² | Roof area draining to the tank |
| Water area | 140 m² | Area covered by irrigation |
| Rain efficiency | 100% | Combined correction applied to newly detected rain, adjustable from 0 to 200% |
| Rain decay | 0.5 mm/day | Daily reduction. Set to zero to suspend decay |
| Rain cap | 10.0 mm | Maximum stored depth. Set to zero to clear and disable credit |

Both areas are displayed and edited in whole square metres from 1 to 1,000 m². Previously saved fractional areas keep their exact values until edited. Depth settings use 0.1 mm steps. Hold a button for larger steps. The TFT uses m2 for square metres.

**Effective rain (mm) = missing litres ÷ collection area (m²) × efficiency (%) ÷ 100.** Multiply the remaining mm by the watering area in m² to obtain equivalent litres. The controller keeps the balance as a depth. Editing the watering area changes the litre equivalent immediately. Collection area and efficiency edits apply to future rain. The first upgrade converts the old litre balance using the default lawn area and replaces the old factor and litre-based limits with the new defaults.

For example, when a 240 L working tank reaches full from an estimated 75%, 60 L are unaccounted for. At the defaults that adds 2 mm of credit, equivalent to 280 L on the lawn. After one day without more rain, 1.5 mm (210 L) remain. The 10 mm cap corresponds to 1,400 L. Credit can exceed the tank capacity because it represents water on the lawn. The estimate only counts one confirmed high event after a stable below-full interval. It excludes booting full, unknown levels, inlet activity, valve filling and two seconds of settling. Manual doses and rain pump-out do not spend credit. The Last and Next rows are placeholders until scheduling is implemented.

The firmware saves credit on changes and checkpoints decay hourly while idle. It uses elapsed controller time while running. When UTC is available at save and restart, it also accounts for downtime. Without UTC it restores the last checkpoint and resumes decay from there.

### Continuous fill and drain limits

In **Setup → Timeout factor**, adjust the shared margin from 110% to 200% in 5 percentage point steps. The default is 150%. **Max fill time** and **Max drain time** are read-only previews. Choose **Done** and **Save settings** to apply the edits.

The controller multiplies usable litres by the relevant seconds per litre and the factor divided by 100. For 240 L at 2.000 s/L in and 1.200 s/L out, 150% allows 12 min to fill and 7 min 12 s to drain. The calculation uses the precise stored volume and rounds up to the next millisecond. Setup displays the limits rounded up to whole seconds. If **Usable tank** is **Not set**, the calculated time and volume limits are unavailable. Existing interlocks, meter checks, job limits and Test timeouts still apply.

With a meter enabled, **Timeout factor** also previews the measured volume limit. The same 240 L and 150% allow 360 L per continuous fill or drain. The controller counts that channel’s accumulated pulses from the start of the command. It trips at the first pulse reaching the threshold or at the time limit, whichever occurs first. A simultaneous detection reports the timeout. A disabled meter uses only the time limit. These checks supplement the normal target, float, no-flow and refill protections. They cannot guarantee against overflow or dry running if sensors fail.

Each valve opening or pump start begins a separate timer and pulse count during manual watering, weekly watering and hardware Test, including browser commands. Returning Home or repeating an ON command keeps the current timer running. The limit applies with or without meter pulses. Calibration retains its separate 30-minute stage limits. Rain pump-out retains its full-float and flow logic.

A **Fill volume limit**, **Drain volume limit**, **Fill timeout** or **Drain timeout** error stops both channels, aborts the job and signals an error with three LED flashes. Inspect the installation and check the volume and timings. Acknowledge the error in **Setup → Alerts** or **Test** before restarting. Acknowledgement leaves the outputs off. Timed operation still cannot detect a blocked pump from flow.

### Hardware test

**Hardware Test** is for supervised checks. From Home, press R for Setup and R five more times to select Test. With healthy inputs, press P, R, P to start the pump. While a command is on, press R for **Home**. The outputs stay on and Home shows their command states. Press P for **Test** to toggle them individually, or press R on Home for **STOP** to turn both off and exit Test. Switching views does not extend the timeout. Starting requires 50 ms of healthy inputs and a fresh rearm pulse. After a trip, exit and re-enter Test if the other channel is still armed. Test expires after five minutes of local inactivity or 45 seconds since the last remote test command. Times use the simulated clock. At 100×, five minutes pass in three real seconds. Timeouts do not replace the float interlocks.

**Setup** opens on **Alerts**. Press **Next** once and **Open** to edit **Weekly watering**. Settings are edited as a draft. As you scroll, the selection stays on the sixth row so you can see the next option below it. At the last option, Next returns to Alerts. Select an option with Next, then Change. Select Save settings and press Save to apply. The left key shows **Home** until the draft differs from the saved settings. It then shows **Cancel** and discards unsaved edits when pressed. Reverting all changes restores **Home**. The controller stores a versioned word in ESP32 NVS or the simulator's per-user `firmware.ini`. This is independent of the simulated tank JSON. Both meters start enabled with a shared five-second no-flow delay, adjustable from 1 to 10 seconds. **+1 s** wraps from 10 to 1. Older delays above 10 are limited to 10. Existing meter selections are preserved.

### Setup order

Seven rows are visible. Thin lines separate the groups without adding extra key presses.

| Rows | Settings in order |
|---|---|
| 1–6 | Alerts, Weekly watering, Clear rain meter, Calib. FlowMet./Timing, [Wi-Fi](NETWORK.md#wi-fi-on-the-controller), Test |
| 7–8 | Backlight, Screen timeout |
| 9–11 | Rain efficiency, Rain decay, Rain cap |
| 12–13 | Collect area, Water area |
| 14–18 | Usable tank, Max/run, No flow delay, Rain pump-out (Rain timeout with outlet meter off), Rain pump limit |
| 19–24 | Inlet meter, Outlet meter, Inlet pulses/L, Outlet pulses/L, Fill s/L, Drain s/L |
| 25–27 | Timeout factor, Max fill time and Max drain time (both times read-only) |
| 28 | Off flow alert |
| 29–31 | Save settings, Clear Statistics, Factory Reset |

### Clear Statistics

Select **Setup → Clear Statistics → Open**. Press **Cancel** to return without changes, or press the centre **Clear** button to permanently erase the full 104-week history, including YTD totals. Press **Back** after confirmation. Current rain credit, settings, Wi-Fi and the last scheduled watering record remain in place. If clearing fails or power is interrupted, some weeks may remain. Repeat the clear to finish.

### Factory Reset

Select **Setup → Factory Reset → Open**. Press **Cancel** to keep the draft, or press the centre **Reset** button to restore the controller defaults immediately. Pressing Open again has no effect. If the save fails the previous settings remain in use and you can retry.

Reset clears calibration, usable volume, rain credit, weekly programming and the last schedule claim. Committed statistics are retained. Both meters return to their default calibrations. Weekly watering and rain pump-out start disabled. Set the usable tank volume or calibrate again before relying on volume-based protection. Reset preserves alerts and latched trips, the running clock, and the simulator's tank, faults and virtual routers. It clears the controller's saved virtual Wi-Fi selection.

## Timed weekly watering

With the outlet meter off, set **Usable tank** to the litres between the floats. Check **Fill s/L** and **Drain s/L** against the installation. Enable **Weekly watering** and save. The same warning appears if you turn off the outlet meter while weekly watering is enabled.

**Timed watering cannot detect a blocked pump or verify delivery.** Check the values on the warning screen. Press the centre **Enable** key to accept unattended operation or **Cancel** to return to the draft. Approval is saved with the schedule and survives a restart. Disabling the schedule or re-enabling the outlet meter clears approval. A missing approval or invalid timing record prevents automatic timed starts.

The largest run before rain deductions must fit both **Max/run** and 30 minutes of estimated pump time. At 2 s/L that allows up to 900 L. Refilling pauses the pump clock. Float interlocks, continuous fill and drain limits, the overall job timeout and the once-per-day guard still apply. An enabled outlet meter that stops reporting flow trips the pump. The firmware never switches to timing automatically on a meter fault.

Setup shows **TIMED** for an enabled timed schedule. The Home screen marks the last completed timed dose with **Est** because litres and depth are estimates.

## Automatic rain pump-out

**Setup → Outlet meter** selects which rain setting you edit. The two values are stored independently. In either editor hold an adjustment key to repeat, then choose **Done**, then **Next** until Save settings appears and press **Save**. Zero disables automatic pumping in the selected mode. Existing volume settings carry over. The new timeout starts at Off.

- **Outlet meter on** — set **Rain pump-out** from 1 to 300 L. The volume is a minimum based on the configured outlet calibration. If the full float is still active at the target, the controller warns and keeps pumping while outlet pulses continue. It stops when the target is met and the level is below full. Missing pulses for the configured no-flow delay stop the pump and latch an error.
- **Outlet meter off** — set **Rain timeout** from 1 to 300 seconds. The timer starts at the pump command. The controller stops as soon as the high float clears. If the tank still indicates full when time expires, it stops and latches **Full float timeout**. There is no volume measurement or outlet no-flow protection in this mode.

**Setup → Rain pump limit** caps each continuous rain pump-out at 30 minutes by default. Adjust from 1 to 120 minutes, then select **Forever** to disable this cap. The clock starts with the pump command even if the tank never drops below full. Reaching the cap stops the pump and latches **Rain pump time limit**. Inspect the cause and acknowledge under Alerts. The separate full-float timeout in seconds still applies with the outlet meter off. The first applicable limit wins. This setting does not change weekly or manual watering limits.

**Enabling pump-out with a full tank can start the pump.** When you save a change from OFF to a positive volume or timeout with both floats indicating water, the controller waits for you to release the save button. If the tank stays full and all start conditions remain satisfied for 500 ms after release, it starts one cycle. A failed save, a change between positive values or a reboot cannot trigger this exception. Losing eligibility cancels the request. This start does not itself earn rain credit.

For normal operation from Home, Stats. or Alerts, the controller requires a stable below-full reading for 500 ms followed by a stable full reading for 500 ms with healthy field power and low float. It excludes valve operation and the two seconds following a valve command or enabled inlet meter pulses. The high float cannot identify the water source or confirm an empty tank. Test and settings screens suppress automatic starts. No automatic start occurs on boot with the tank already full.

Either trigger starts one pump-only cycle. Press the centre key or use **STOP** in the browser to cancel. Low float and supply loss still stop the pump. No top-up or automatic retry is requested. Another cycle requires a fresh stable below-full to full transition. Heavy rain can still overflow the tank if inflow exceeds pump capacity.

## Unexpected flow

**Setup → Off flow alert** sets a common threshold from 1 to 20 L, default 5 L. Each enabled meter counts its own pulses while the corresponding output is commanded off. The first 500 ms after switch-off allow normal run-on. A slow or intermittent leak accumulates across quiet periods. Estimated flow never counts.

At the threshold, **Flow with valve off** or **Flow with pump off** appears once in Alerts and the LED gives the warning pattern. This warning does not inhibit operation. After a warning, continuous flow produces no further entries, even across command cycles. **Clear** on the selected warning starts a new count immediately. Otherwise, 60 seconds without a pulse while the output is off clears the warning and resets the count. Each new warning requires another full threshold volume. Before the first warning, quiet periods preserve small amounts. Commanded flow resets a partial count. Disabling or recalibrating a meter or restarting the controller resets its monitoring state. A cleared entry remains in the 16-event history until overwritten. The existing stricter flow-after-stop trips during watering and calibration still apply.

## Warning and error history

**Setup → Alerts** shows the latest 16 events, newest first. Each event has a permanent ID, a description, status and the local date and time at occurrence. **Boot +** gives uptime for events without a valid clock. An active condition creates one event until it clears. On startup the controller restores saved entries as history and checks current conditions again.

**Clear** dismisses the selected active warning and keeps its history entry. It does not bypass any protection. A continuing condition stays dismissed until it resolves and occurs again, with the separate volume and quiet-time rules above for W05 and W06.

**Ack** clears only the displayed trip. Other trips remain latched. **Next** moves toward older entries and wraps from the oldest to the newest. **Previous** moves toward newer entries and wraps in the opposite direction. **Clear** or **Ack** replaces **Previous** when available. You can browse the entire list with **Next** without clearing anything. **Test** shows the ID of the trip it can acknowledge even if the original entry has rolled out of history. Acknowledging never rearms or starts an output.

| Warning | Meaning | Error | Meaning |
|---|---|---|---|
| W01 | No inlet flow | E01 | 24 V low or off |
| W02 | Full past target | E02 | Float conflict |
| W03 | Low float stopped pump | E03 | No outlet flow |
| W04 | Test timed out | E04 | Full float timeout |
| W05 | Flow with valve off | E05 | Settings or history save failed |
| W06 | Flow with pump off | E06 | Rain start failed |
| W07 | Clock unavailable | E07 | Watering time limit |
| W08 | Weekly watering skipped | E08 | Calibration failed |
| W09 | Possible overflow | E09 | Flow after stop |
| | | E10 | Refill limit reached |
| | | E11 | Fill timeout |
| | | E12 | Drain timeout |
| | | E13 | Fill volume limit |
| | | E14 | Drain volume limit |
| | | E15 | Rain pump time limit |

- **W07** applies when weekly watering is enabled and the clock is unavailable or has stopped advancing for two minutes. The controller uses clock validity, so losing Wi-Fi while time continues to advance does not raise this warning.
- **W08** indicates a blocked or missed scheduled start, including a forward clock jump over a due minute. The indication clears after a minute. Full rain-credit deductions are intentional skips and do not raise W08. The controller cannot reconstruct missed events during a power outage.
- **W09** indicates a continuously full tank after 60 seconds of automatic rain pumping. A stuck float or reduced pump capacity can also cause it. It clears when the full signal clears or rain pumping stops. The existing rain pump limit remains in force.

### Alert storage

The controller batches events in RAM. After five seconds it saves a 200-byte snapshot when the actuators, watering job and calibration are idle. It limits subsequent attempts, including retries, to one per 15 minutes of continuous operation. No writes are needed for browsing or clearing an alert. An unsuccessful write raises E05 and leaves the batch pending. The ESP32 uses the **alerts1** NVS key independently of the settings. Windows uses **alerts/history1** in **firmware.ini** and saves pending events on normal application exit. A reset or sudden power loss can lose events since the last successful save. A checkpoint restores event history only, never output commands or trip permissions.

## Monitoring and indication

| Status | LED pattern | Behaviour |
|---|---|---|
| Operational | One second on, one second off | Normal monitoring |
| Warning | Two short flashes per two seconds | Active flow, rain, clock or schedule warning |
| Error | Three short flashes per two seconds | Active trip, supply loss, conflicting floats or storage error. Errors take priority |

The delay covers both initial startup and flow loss during operation. An outlet or rain timeout trip drops both commands and latches until **Test → Ack** or **Setup → Alerts → Ack**. Outputs remain off. Inspect the installation before rearming. Missing pulses can also mean a dry pump, a disconnected sensor or failed wiring. Pulse detection alone cannot establish the cause or detect every restriction.

Disabling a meter suspends pulse accumulation and its no-flow check. The volume total then uses [elapsed command time](PHASE-B.md#timing-settings). The physical counter and other interlocks continue. Disabling the outlet meter removes the no-flow protection. The inlet defaults to 660 pulses/L and the outlet to 450 pulses/L. [Phase B](PHASE-B.md) adds independent calibration. Changing the laboratory calibration does not change firmware calibration. Calibrate before relying on absolute consumption.

The controller internally estimates unmetered inflow for the last completed full-to-full interval. After a stable below-full reading, the next stable full transition establishes the reference. The following qualified cycle yields outlet litres minus inlet litres. A full tank at startup does not count. Each state must persist for 500 ms. A meter disabled, detected flow failure, field loss or conflicting contacts invalidate the reference. Negative results are unavailable. Overflow, leakage, meter error and float variation affect the estimate. This cannot measure all rain, garden moisture or rainfall depth. The Home rain credit uses the shortfall at a confirmed full transition.

The simulator records no LED edges by default. Enable **Log LED** above the event log or use `pumpomat_sil --log-led`. The visible indicator continues to blink whether or not it is logged.

## Module boundaries

- [Application](lib/PumpoMat/src/PumpoMat.cpp) coordinates startup, navigation, test lifetime, local and remote command priority and status publication.
- [Controls and Keys](lib/PumpoMat/src/Controls.cpp) handle input qualification, debounce, command GPIOs and timed rearm pulses. Pins remain in the target HAL.
- [Flow](lib/PumpoMat/src/Flow.cpp) handles rollover, supervision, water balance and LED cadence. Pulse sampling runs independently of display updates.
- [Dashboard](lib/PumpoMat/src/Dashboard.cpp) draws the TFT and supplies soft-key captions. Counter updates and LED changes transfer only the affected area.
- [Network](lib/PumpoMat/src/Network.cpp) translates authenticated transport requests to pending commands. Outside Test, a raw actuator request returns HTTP 409. STOP supersedes queued commands.
- The adapters provide storage, clock and I/O. The portable application has no Qt, Arduino or simulator-only sensor dependencies.

Run `.\build.ps1 -Test` and `.\build.ps1 -Release -Test` from SW. Check physical button response, LED timing, flow latency, output drop and real meter calibration on the bench before field use.
