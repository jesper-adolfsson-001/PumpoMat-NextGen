# Operating the Phase A controller

[Development plan](FIRMWARE-PLAN.md) · [Windows SIL](SIL.md) · [Original wiring](BASELINE.md) · [Browser](NETWORK.md)

## Quick start

After the Sprinkl splash, release any held buttons. The left, centre and right buttons keep their original wiring. In Windows use **V**, **R** and **P** or click the matching buttons. Read the action directly above each key. A press or release must last at least 20 ms of controller time.

| Page | Left | Centre | Right |
|---|---|---|---|
| Home | [Water](PHASE-B.md) | Setup | Stats. |
| Stats. · Rain Forecast (when enabled) | Home | Browse | Lawn |
| Stats. · Forecast Browse | Prev | Done | Next |
| Stats. · Lawn Water | Home | Options | Rain |
| Stats. · Estimated rain | Home | Options | Water |
| Stats. · Watering | Home | Options | Tap fill |
| Stats. · Tap fill | Home | Options | Pump-out |
| Stats. · Rain pump-out | Home | Options | YTD |
| Stats. · Year to date | Home | Chart | Forecast or Lawn |
| Chart options | Done | Next | Browse, Change or Go |
| Browse history | Older | Done | Newer |
| Alerts | Back | Previous, Clear or Ack | Next |
| Dev.Mode before rearm | Back | Rearm | Unassigned |
| Dev.Mode after rearm | Toggle valve | Exit | Toggle pump |
| Dev.Mode with a command on | Toggle valve | Home | Toggle pump |
| Home during Dev.Mode | Unassigned | STOP both | Dev.Mode |
| Home during manual watering | Manual job (Water) | STOP | Unassigned |
| Dev.Mode after outlet trip | Back | Ack | Unassigned |
| Setup | Home | Next | Open |
| Setup category | Back | Next | Open, Change, adjust, Edit or Save |
| Unsaved changes | Stay | Discard | Save |
| Rain volume | −1 L | Done | +1 L |
| Rain timeout | −1 s | Done | +1 s |
| Rain pump-out | | STOP | |

**Sprinkl Home** shows the local weekday and clock, tank, inlet and outlet rates, rain credit and the last and next weekly events. The round status light on Home and every menu follows the physical LED. Each two-second cycle shows one long green flash for normal operation, two short yellow flashes for a warning or three short red flashes for an error. The light dims between flashes and the Wi-Fi ring stays steady. Open **Setup → Alerts** for the cause.

With Open-Meteo enabled, **Stats.** opens **Rain Forecast**. The forecast clock and labels use local time at the saved coordinates once a live forecast arrives. Simulated replays use the controller clock. Changing the location leaves the watering schedule and history clock unchanged. Each bar covers six hours, starting with the next six hours. Bright cyan counts toward Home's forecast and dark cyan falls below the POP threshold. The yellow line shows the highest hourly precipitation probability in each block on the right-hand scale. The labels below the bars show local start hours and vertical lines mark a new day. **Browse** shows the exact interval, total and qualifying amounts, and peak POP. **Done** returns to the graph. **Lawn** opens the history charts.

With forecasting off, **Stats.** opens **Lawn Water**. The right key cycles through **Estimated Rain**, **Watering**, **Tap Fill**, **Rain Pump-Out** and **YTD**, then returns to the first screen. The rain chart uses the collection area at the time of discharge. A 300 L automatic pump-out from a 30 m² collector represents 10 mm of estimated rain. The extra 2.14 mm applied over a 140 m² lawn also appears on Lawn Water.

**Lawn Water** stacks estimated rain (blue), pump-out irrigation (green), scheduled delivery (orange) and manual watering (purple). The total is always in mm. The compact legend shows the four sources in one line. Choose **Options → Browse history** to see each source amount for the selected period and the four-week average in Weekly view. The amber left marker shows the fixed reference. The green right marker shows lawn-factor adjusted ET₀. A star marks partial target coverage. **Year to date** shows days included beside each reference total. See [ET₀ comparisons](ET0-PLAN.md). The four-week average uses completed weeks. A dash indicates insufficient history or a gap. See the [worked example](WATERING-PLAN.md#watering-9--lawn-water).

- **Options → Period** cycles between the last seven days, 52 weeks and 12 months, including the current period. Changing rain memory leaves these windows unchanged. **Browse history** moves one period per press. **Jump to latest** selects the current period.
- The underline selects the exact reading. **Max** is the highest visible value. Amber lines mark incomplete periods. A dash marks a gap in activity and a tilde identifies an estimate. **Gaps** warns of incomplete coverage.
- **Watering** shows scheduled delivery in blue, manual watering in violet and spent rain credit in green. **Options → Water units** switches these rows between litres and mm, including on YTD.
- **Options → Year to date** shows all six quantities since 1 January. The savings bar compares saved water with scheduled delivery. A dash means neither amount has been recorded. For example, 200 L saved and 300 L scheduled means 40% saved regardless of manual watering. **Chart** returns to the selected chart.

**Setup → System → Dev.Mode** shows field power, tank status, pump and valve commands, and pulse counts for enabled meters. Commands and rearm indicators describe firmware outputs. Verify actual operation against the meters and hardware.

**Tank level** uses **Setup → Tank & flow meters → Usable tank**, the volume between the low and high floats. Enter it manually or use [adaptive calibration](PHASE-B.md#adaptive-calibration). Changing the volume invalidates the previous percentage until a float provides a reference. The two dots turn green when water reaches their respective floats. Hollow dots indicate dry floats and amber rings indicate unavailable signals. The low and high contacts set the endpoints at 0% and 100%. In between, the firmware adds inlet volume and subtracts outlet volume. Each channel independently uses meter pulses or elapsed command time. The tap shows inlet flow and the pump shows outlet flow. A falling drop and spinning impeller indicate flow from the selected source. Timed flow is an estimate. Unmetered rain, leaks and overflow can make the displayed level inaccurate between float events.

The display shows **--%** until a float provides a reference and the usable capacity is known. A restart between floats, a supply failure, conflicting float signals or unreliable flow invalidate the estimate. The controller never reads the simulator's water volume directly.

Under **Setup → Display & time**, edit **Backlight** from 1% to 100% (default 50%). Brightness previews while adjusting. **Screen timeout** cycles through 1–10 minutes and Never. The default is 5 minutes. Select **Save settings** to keep the changes after a restart.

After the last key is released, the timeout turns off the backlight. The controller continues running, including watering, alerts and network controls. Press and release any key to wake the screen. This first press does nothing else, even when held. To stop an active job from a dark screen, wake it first and then press the key labelled STOP. The browser STOP remains available independently.

**Lst** shows the last scheduled outcome and **Nxt** previews the next rain-adjusted dose. Completed and upcoming volumes show litres and the equivalent depth in millimetres. Completed jobs retain the area used when the job started.

Open **Setup → Watering → Next watering** for the calculation behind **Nxt**. The screen shows litres and millimetres side by side. **Target** is the next scheduled dose. Add **Debt** from earlier doses and subtract **Rain**, the amount of credit expected to be spent at the scheduled time. Credit ages up to that date. New rain or a change to the schedule can change the forecast.

With **Use forecast** enabled, Home shows **credit / prediction** in mm. Lime is local credit. Cyan is qualifying rain from now through the selected lookahead. **0.0** means dry, **<0.1** means a trace and **--** means no usable forecast. Predictions above the display range show **>999**. The controller uses the unrounded depth.

On **Next watering**, **Credit** is real credit used. **Fcst** is the amount postponed by the forecast, starting at the scheduled time. The footer shows the forecast state and last successful update in UTC. **Offline** can still use fresh cached data. **Stale** or **No coverage** means the controller uses local credit alone. A distant watering can show **--** even while Home shows rain.

- **Deliver** shows the expected pump request. **Covered** means rain covers the full demand.
- **Deferred** means the forecast postpones the whole remaining dose or the balance falls below the minimum. **Limited** means a run limit applies. Home abbreviates this as **Max**.
- **Carry** shows what will remain for the following scheduled run. With forecasts enabled, **Min** or **Limit** shows the portion of that total due to the minimum dose or run limit. For a 700 L target with 560 L postponed and a 280 L minimum, the remaining 140 L is too small to deliver. Carry is 700 L, including 140 L marked **Min**.
- With only local rain credit, the same calculation applies without forecast deferral. For example, a 700 L target plus 140 L of debt minus 280 L of rain gives 560 L to deliver and zero carry.

The preview uses saved settings. **Back** returns to Setup. With no pending edits, **Home** returns directly to the dashboard and leaving the preview open allows scheduled watering. With unsaved edits the screen says **Saved plan** or **Saved** and the normal Setup interlock still applies. Return to Setup and save or cancel before a scheduled start.

A diagonal blue triangle and **--%** mean the floats place the level between low and full, but the controller has no numeric estimate. The triangle disappears if the field supply or float readings are invalid.

For a fixed weekly target, open [Weekly watering](FIRMWARE-PLAN.md#weekly-timer-and-clock) in **Setup → Watering**. The program is disabled by default.

To reset the Home rain credit once, select **Setup → Rain management → Clear rain meter → Open**. Review the same millimetre value shown on Home and press **Clear** to save zero immediately or **Cancel** to keep it. This leaves rain collection enabled, preserves the cap and does not save other pending edits. The separate full-to-full estimate and flow counters are unchanged.

**Rain credit** represents water that rain has already supplied to the lawn. The rain cloud on Home shows rain credit in millimetres to one decimal place. Edit **Water area** and **Minimum dose** in **Watering**. The other four settings are under **Rain management**. Save each category separately.

| Setting | Default | Meaning |
|---|---:|---|
| Collect area | 30 m² | Roof area draining to the tank |
| Water area | 140 m² | Area covered by irrigation |
| Rain retention | 85% | Fraction of unused credit kept each local midnight |
| Rain memory | 7 days | Keep 1 to 14 local dates, including today |
| Rain cap | 30.0 mm | Maximum unused depth in 0.1 mm steps. Zero disables credit |
| Minimum dose | 2.0 mm | Defer smaller scheduled doses, adjustable from 0 to 4 mm in 0.2 mm steps |

Edit areas in whole square metres from 1 to 1,000 m². Previously saved fractional areas keep their exact values until edited. The TFT uses m2 for square metres.

**Effective rain (mm) = automatic pump-out litres / collection area + automatic pump-out litres / watering area.** The first term estimates direct rainfall. The second measures water applied from the tank. With the default areas, pumping 30 L adds about 1.21 mm of credit. Adjust the collection area to calibrate the estimate. Overflow, tap water and previously stored water can affect its accuracy.

The controller records automatic discharge when pumping stops, including partial and timed runs and the first discharge after enabling with a full tank. Timed volumes are estimates. A full float alone earns nothing. Without a valid local date, the controller skips credit and logs the missing date. Manual watering never earns or spends credit.

The next scheduled run adds any deferred amount to its normal dose, then spends available rain credit if enabled. At 140 m² the default minimum is 280 L. A remaining 279 L carries forward and 280 L runs. Excess above the run limit also carries forward. Saving a changed or disabled weekly schedule clears the debt. Stopping a run creates no catch-up demand.

Credit ages across shutdowns. The first upgrade starts with empty credit, debt and statistics, preserving the schedule, last occurrence, areas and calibration. The existing charts show only events recorded after the upgrade.

### Continuous fill and drain limits

In **Setup → Tank & flow meters → Protection → Timeout factor**, adjust the shared margin from 110% to 200% in 5 percentage point steps. The default is 150%. **Max fill time** and **Max drain time** are read-only previews. Choose **Done** and **Save settings** to apply the edits.

The controller multiplies usable litres by the relevant seconds per litre and the factor divided by 100. For 240 L at 2.000 s/L in and 1.200 s/L out, 150% allows 12 min to fill and 7 min 12 s to drain. The calculation uses the precise stored volume and rounds up to the next millisecond. Setup displays the limits rounded up to whole seconds. If **Usable tank** is **Not set**, the calculated time and volume limits are unavailable. Existing interlocks, meter checks, job limits and Dev.Mode timeouts still apply.

With a meter enabled, **Timeout factor** also previews the measured volume limit. The same 240 L and 150% allow 360 L per continuous fill or drain. The controller counts that channel’s accumulated pulses from the start of the command. It trips at the first pulse reaching the threshold or at the time limit, whichever occurs first. A simultaneous detection reports the timeout. A disabled meter uses only the time limit. These checks supplement the normal target, float, no-flow and refill protections. They cannot guarantee against overflow or dry running if sensors fail.

Each valve opening or pump start begins a separate timer and pulse count during manual watering, weekly watering and hardware Dev.Mode, including browser commands. Returning Home or repeating an ON command keeps the current timer running. The limit applies with or without meter pulses. Calibration retains its separate 30-minute stage limits. Rain pump-out retains its full-float and flow logic.

A **Fill volume limit**, **Drain volume limit**, **Fill timeout** or **Drain timeout** error stops both channels, aborts the job and signals an error with three LED flashes. Inspect the installation and check the volume and timings. Acknowledge the error in **Setup → Alerts** or **Dev.Mode** before restarting. Acknowledgement leaves the outputs off. Timed operation still cannot detect a blocked pump from flow.

### Hardware test

**Dev.Mode** is for supervised checks. From Home, open **Setup → System**. Dev.Mode is the first entry. With healthy inputs, press P, R, P to start the pump. While a command is on, press R for **Home**. The outputs stay on and Home shows their command states. Press P for **Dev.Mode** to toggle them individually, or press R on Home for **STOP** to turn both off and exit Dev.Mode. Switching views does not extend the timeout. Starting requires 50 ms of healthy inputs and a fresh rearm pulse. After a trip, exit and re-enter Dev.Mode if the other channel is still armed. Dev.Mode expires after five minutes of local inactivity or 45 seconds since the last remote test command. Times use the simulated clock. At 100×, five minutes pass in three real seconds. Timeouts do not replace the float interlocks.

**Setup** opens on **Alerts**. Tap **Next** to advance one row or hold it to scroll. The last row wraps to the first. **Open** enters a category. **Back** returns to its highlighted entry. For the weekly schedule, choose **Watering → Weekly watering**.

**Save settings** applies the current category. Weekly watering and Open-Meteo share the Watering draft. Leaving an editor with **Done** or **Back** retains those edits in its category. When leaving a changed category, **Stay** resumes editing, **Discard** restores saved values and **Save** validates and writes the changes. A failed write leaves the draft available for retry. Protection can be saved independently while tank changes remain pending. Firmware approval has its own prompt.

The controller stores a versioned word in ESP32 NVS or the simulator's per-user `firmware.ini`. This is independent of the simulated tank JSON. Both meters start enabled with a shared five-second no-flow delay, adjustable from 1 to 10 seconds. **+1 s** wraps from 10 to 1. Older delays above 10 are limited to 10. Existing meter selections are preserved.

### Setup order

All seven categories fit on the controller screen. The two longer lists scroll as you move the selection.

| Setup | Contents in display order |
|---|---|
| Alerts | Alert history and acknowledgement |
| Watering | Weekly watering, Next watering, Water area, Minimum dose, Max/run, [Open-Meteo](#open-meteo), Save settings |
| Rain management | Rain retention, Rain memory, Rain cap, Collect area, Rain pump-out (Rain timeout with the outlet meter off), Rain pump limit, Clear rain meter, Save settings |
| Tank & flow meters | Usable tank, Calib. FlowMet./Timing, Inlet meter, Outlet meter, Inlet pulses/L, Outlet pulses/L, Fill s/L, Drain s/L, Protection, Save settings |
| Connectivity | [Wi-Fi](NETWORK.md#wi-fi-on-the-controller), Web access, Firmware update |
| Display & time | Backlight, Screen timeout, Time zone, Save settings |
| System | Dev.Mode, Clear Statistics, Factory Reset |

**Tank & flow meters → Protection** contains No flow delay, Timeout factor, Max fill time, Max drain time, Off flow alert and Save settings. Both calculated times are read-only.

### Open-Meteo

Open **Setup → Watering → Open-Meteo**. Use **Next** to select a row.

| Setting | Right key |
| --- | --- |
| Use forecast | Toggle on or off. Saving an enabled forecast requires a location. |
| Location | Edit latitude and longitude in signed decimal degrees. The menu hides the numbers until you open the editor. |
| Lookahead | Add 6 hours, wrapping from 96 to 6. Default 48 hours. |
| Min PoP | Add 5 percentage points, wrapping from 100% to 0%. Default 30%. |
| Forget location | Remove both coordinates from the draft and turn forecasting off. |
| Save watering | Commit pending Watering edits together. A failed save leaves the previous settings active. |
| Refresh now | Request an update from the active provider with the last saved settings. |

In **Location**, the underline marks the editable sign or digit. Press **P** to change it and **R** to move on. Enter latitude first (±90°), then longitude (±180°). Use **Done** on the last digit to update the draft or **Cancel** to abandon the coordinate edit. **Back** returns to Watering with your draft. Press **Back** again and select **Discard** to abandon it.

The simulator shows **No scenario** until you apply a forecast. Choosing and applying [Live](SIL.md#live-forecasts) in Windows sends the saved coordinates to Open-Meteo when enabled and online. On ESP32, enabling and saving **Use forecast** sends the saved coordinates to Open-Meteo over HTTPS when Wi-Fi and time are available. See [ESP32 weather](NETWORK.md#esp32-weather). Existing installations start with forecasting off. Changing these settings alone preserves debt, credit and statistics. Factory Reset removes the saved location and restores defaults.

### Clear Statistics

Select **Setup → System → Clear Statistics → Open**. Press **Cancel** to return without changes, or press the centre **Clear** button to permanently erase all history, including YTD totals. Press **Back** after confirmation. Current rain credit, deferred watering, settings, Wi-Fi and the last scheduled watering record remain in place. If clearing fails or power is interrupted, some weeks may remain. Repeat the clear to finish.

### Factory Reset

Select **Setup → System → Factory Reset → Open**. Press **Cancel** to keep the draft, or press the centre **Reset** button to restore the controller defaults immediately. Pressing Open again has no effect. If the save fails the previous settings remain in use and you can retry.

Reset clears calibration, usable volume, rain credit, debt, weekly programming and the last schedule claim. Committed statistics are retained. Both meters return to their default calibrations. Weekly watering and rain pump-out start disabled. Set the usable tank volume or calibrate again before relying on volume-based protection. Reset preserves alerts and latched trips, the running clock, and the simulator's tank, faults and virtual routers. It clears the controller's saved virtual Wi-Fi selection.

### When the forecast changes

For a 100 L target on a 20 m² lawn, a qualifying 2 mm forecast can postpone 40 L. **Next watering** then shows 60 L to deliver and 40 L to carry. The accepted request stays fixed even if a new forecast arrives during watering.

- **Rain arrives.** A later automatic pump-out can add measured credit. If 40 L of credit remains at the next start, it settles the 40 L debt and leaves the new 100 L target. With only 34 L remaining after ageing, the request is 106 L. These examples assume a dry next forecast and enough capacity for the request.
- **Rain misses.** With no new credit or expected rain the next request is 140 L. Repeated forecasts can postpone new demand while older debt remains payable.
- **Power loss.** The saved date prevents a duplicate start. Deliberately postponed water remains due. An interrupted delivery can have incomplete meter coverage and does not automatically create extra debt.
- **Spring restart.** Check **Next watering** before the first scheduled start. Saved debt can survive winter. Forecasts need a fresh update and old local credit expires according to its memory setting.

Use **Stats. → YTD** to check savings from spent credit. **Lawn water** combines estimated rain, applied pump-out and metered or estimated watering. Neither total includes forecast rainfall.

## Timed weekly watering

With the outlet meter off, set **Usable tank** to the litres between the floats. Check **Fill s/L** and **Drain s/L** against the installation. Enable **Weekly watering** and save. The same warning appears if you turn off the outlet meter while weekly watering is enabled.

**Timed watering cannot detect a blocked pump or verify delivery.** Check the values on the warning screen. Press the centre **Enable** key to accept unattended operation or **Cancel** to return to the draft. Approval is saved with the schedule and survives a restart. Disabling the schedule or re-enabling the outlet meter clears approval. A missing approval or invalid timing record prevents automatic timed starts.

The largest run before rain deductions must fit both **Max/run** and 30 minutes of estimated pump time. At 2 s/L that allows up to 900 L. Refilling pauses the pump clock. Float interlocks, continuous fill and drain limits, the overall job timeout and the once-per-day guard still apply. An enabled outlet meter that stops reporting flow trips the pump. The firmware never switches to timing automatically on a meter fault.

Setup shows **TIMED** for an enabled timed schedule. The Home screen marks the last completed timed dose with **Est** because litres and depth are estimates.

## Automatic rain pump-out

**Setup → Tank & flow meters → Outlet meter** selects which rain setting you edit. The two values are stored independently. In either editor hold an adjustment key to repeat, then choose **Done**, then **Next** until Save settings appears and press **Save**. Zero disables automatic pumping in the selected mode. Existing volume settings carry over. The new timeout starts at Off.

- **Outlet meter on** — set **Rain pump-out** from 1 to 300 L. The volume is a minimum based on the configured outlet calibration. If the full float is still active at the target, the controller warns and keeps pumping while outlet pulses continue. It stops when the target is met and the level is below full. Missing pulses for the configured no-flow delay stop the pump and latch an error.
- **Outlet meter off** — set **Rain timeout** from 1 to 300 seconds. The timer starts at the pump command. The controller stops as soon as the high float clears. If the tank still indicates full when time expires, it stops and latches **Full float timeout**. There is no volume measurement or outlet no-flow protection in this mode.

**Setup → Rain management → Rain pump limit** caps each continuous rain pump-out at 30 minutes by default. Adjust from 1 to 120 minutes, then select **Forever** to disable this cap. The clock starts with the pump command even if the tank never drops below full. Reaching the cap stops the pump and latches **Rain pump time limit**. Inspect the cause and acknowledge under Alerts. The separate full-float timeout in seconds still applies with the outlet meter off. The first applicable limit wins. This setting does not change weekly or manual watering limits.

**Enabling pump-out with a full tank can start the pump.** When you save a change from OFF to a positive volume or timeout with both floats indicating water, the controller waits for you to release the save button. If the tank stays full and all start conditions remain satisfied for 500 ms after release, it starts one cycle. A failed save, a change between positive values or a reboot cannot trigger this exception. Losing eligibility cancels the request. This start does not itself earn rain credit.

For normal operation from Home, Stats. or Alerts, the controller requires a stable below-full reading for 500 ms followed by a stable full reading for 500 ms with healthy field power and low float. It excludes valve operation and the two seconds following a valve command or enabled inlet meter pulses. The high float cannot identify the water source or confirm an empty tank. Dev.Mode and settings screens suppress automatic starts. No automatic start occurs on boot with the tank already full.

Either trigger starts one pump-only cycle. Press the centre key or use **STOP** in the browser to cancel. Low float and supply loss still stop the pump. No top-up or automatic retry is requested. Another cycle requires a fresh stable below-full to full transition. Heavy rain can still overflow the tank if inflow exceeds pump capacity.

## Unexpected flow

**Setup → Tank & flow meters → Protection → Off flow alert** sets a common threshold from 1 to 20 L, default 5 L. Each enabled meter counts its own pulses while the corresponding output is commanded off. The first 500 ms after switch-off allow normal run-on. A slow or intermittent leak accumulates across quiet periods. Estimated flow never counts.

At the threshold, **Flow with valve off** or **Flow with pump off** appears once in Alerts and the LED gives the warning pattern. This warning does not inhibit operation. After a warning, continuous flow produces no further entries, even across command cycles. **Clear** on the selected warning starts a new count immediately. Otherwise, 60 seconds without a pulse while the output is off clears the warning and resets the count. Each new warning requires another full threshold volume. Before the first warning, quiet periods preserve small amounts. Commanded flow resets a partial count. Disabling or recalibrating a meter or restarting the controller resets its monitoring state. A cleared entry remains in the 16-event history until overwritten. The existing stricter flow-after-stop trips during watering and calibration still apply.

## Warning and error history

**Setup → Alerts** shows the latest 16 events, newest first. Each event has a permanent ID, a description, status and the local date and time at occurrence. **Boot +** gives uptime for events without a valid clock. An active condition creates one event until it clears. On startup the controller restores saved entries as history and checks current conditions again.

**Clear** dismisses the selected active warning and keeps its history entry. It does not bypass any protection. A continuing condition stays dismissed until it resolves and occurs again, with the separate volume and quiet-time rules above for W05 and W06.

**Ack** clears only the displayed trip. Other trips remain latched. **Next** moves toward older entries and wraps from the oldest to the newest. **Previous** moves toward newer entries and wraps in the opposite direction. **Clear** or **Ack** replaces **Previous** when available. You can browse the entire list with **Next** without clearing anything. **Dev.Mode** shows the ID of the trip it can acknowledge even if the original entry has rolled out of history. Acknowledging never rearms or starts an output.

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

The delay covers both initial startup and flow loss during operation. An outlet or rain timeout trip drops both commands and latches until **Dev.Mode → Ack** or **Setup → Alerts → Ack**. Outputs remain off. Inspect the installation before rearming. Missing pulses can also mean a dry pump, a disconnected sensor or failed wiring. Pulse detection alone cannot establish the cause or detect every restriction.

Disabling a meter suspends pulse accumulation and its no-flow check. The volume total then uses [elapsed command time](PHASE-B.md#timing-settings). The physical counter and other interlocks continue. Disabling the outlet meter removes the no-flow protection. The inlet defaults to 660 pulses/L and the outlet to 450 pulses/L. [Phase B](PHASE-B.md) adds independent calibration. Changing the laboratory calibration does not change firmware calibration. Calibrate before relying on absolute consumption.

The controller internally estimates unmetered inflow for the last completed full-to-full interval. After a stable below-full reading, the next stable full transition establishes the reference. The following qualified cycle yields outlet litres minus inlet litres. A full tank at startup does not count. Each state must persist for 500 ms. A meter disabled, detected flow failure, field loss or conflicting contacts invalidate the reference. Negative results are unavailable. Overflow, leakage, meter error and float variation affect the estimate. This cannot measure all rain, garden moisture or rainfall depth. The Home rain credit uses automatic discharge independently of this diagnostic.

The simulator records no LED edges by default. Enable **Log LED** above the event log or use `pumpomat_sil --log-led`. The visible indicator continues to blink whether or not it is logged.

## Module boundaries

- [Application](lib/PumpoMat/src/PumpoMat.cpp) coordinates startup, navigation, test lifetime, local and remote command priority and status publication.
- [Controls and Keys](lib/PumpoMat/src/Controls.cpp) handle input qualification, debounce, command GPIOs and timed rearm pulses. Pins remain in the target HAL.
- [Flow](lib/PumpoMat/src/Flow.cpp) handles rollover, supervision, water balance and LED cadence. Pulse sampling runs independently of display updates.
- [Dashboard](lib/PumpoMat/src/Dashboard.cpp) draws the TFT and supplies soft-key captions. Counter updates and LED changes transfer only the affected area.
- [Network](lib/PumpoMat/src/Network.cpp) translates authenticated transport requests to pending commands. Outside Dev.Mode, a raw actuator request returns HTTP 409. STOP supersedes queued commands.
- The adapters provide storage, clock and I/O. The portable application has no Qt, Arduino or simulator-only sensor dependencies.

Run `.\build.ps1 -Test` and `.\build.ps1 -Release -Test` from SW. Check physical button response, LED timing, flow latency, output drop and real meter calibration on the bench before field use.
