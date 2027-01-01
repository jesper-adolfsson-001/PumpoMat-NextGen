# Tank and rain simulation

Build and launch with `.\build.ps1 -Gui` from SW. The simulator starts with manual sensors so earlier hardware tests still work.

## Try the two rain scenarios

1. In **Water simulation** (the **Water** tab on small windows), click **Enable tank**. The 300 L tank starts with 150 L. The physical model takes control of the two floats and meters. Keep the field link connected.
2. Wait for startup, then select **Setup → System → Dev.Mode** with seven separate **R** presses and **P** to open System. Press and release **P** (Open), **R** (Rearm) and **P** (Pump) in sequence. Wait for the Pump reading to reach 50 L/min. The firmware still controls whether the pump runs.
3. Select **Light rain**. The collector supplies 5 L/min, so a running pump drains 45 L/min. The low float eventually trips and removes pump power. A fresh re-arm and pump command are needed after the float recovers.
4. Select **Heavy rain** while pumping. The 80 L/min collector exceeds the pump by 30 L/min. At 300 L the level stops rising and the excess spills. The high float interrupts the valve. Rain can still enter. Select **Dry** to stop rain or enter any collected flow in L/min.
5. Use 10x or 100x for longer runs. Pause and inspect **Hardware** to see actual contacts, latch states, coil power and actuator states. **Reset ESP32** preserves water and rain. A master power cycle starts a fresh tank. In **Power**, select 0 V to simulate an electrical outage while rain continues.

## Remember settings and save scenarios

The Windows GUI creates `%LOCALAPPDATA%\PumpoMat\default.json` on first launch. Debug and Release builds share this per-user file. Hover over the message in **Parameters** to see the full path.

- **OK** saves all 14 tank parameters and the collected rain rate, then starts a fresh tank. Firmware and hardware pulse counters continue. Rain changes made on the main panel also update the default file immediately.
- **Save JSON** exports the values in the dialog to a separate file such as `storm.json`. Choose **Cancel** afterwards to keep the current tank and defaults unchanged.
- **Load JSON** previews a scenario. Choose **OK** to apply it and remember it on subsequent launches. Later changes leave the named file alone. Older files without `rainRate` start dry.
- To restore factory settings, load [tank-300L.json](config/tank-300L.json) and click **OK**.

Each launch starts in manual mode. **Enable tank** uses the saved initial volume and rain rate. Running totals, current water level and actuator state are transient. Switching off tank mode leaves the final contact positions available for manual editing. The CLI remains independent of GUI settings.

If the default file cannot be read or fails validation, the event log reports the problem. The GUI uses factory settings and preserves the original file until you click **OK** in **Parameters**. Save errors also appear in the log.

## Plumbing and assumptions

```text
Supply -> valve -> inlet meter -> tank -> pump -> outlet meter
                                   ^
Rain collector --------------------+
                                   +----> leakage and overflow
```

Rain is the water reaching the tank after collection losses. It bypasses the inlet meter. To estimate the collected rate in L/min, multiply rainfall in mm/hour by catchment area in square metres and collection efficiency, then divide by 60. The two presets are illustrative. Valve and pump rates are constant while active. The model assumes a constant tank cross section, no pressure dependence, and no external motor power fault.

The tank uses actual valve and relay positions from the [board model](HARDWARE.md). The default relay pickup takes 10 ms and the pump then needs 500 ms of continuous relay closure before pumping. The valve uses its existing 200 ms opening and closing delays. Water continues to move during release delays. A short interruption that leaves the relay closed does not restart pump startup.

The low contact opens at 30 L and closes again at 35 L. The high contact opens at 270 L and closes at 265 L. Each threshold must persist through a 20 ms mechanical delay before the board sees the change. The existing electrical filter and interlocks follow. Initial contact states are determined directly by the starting volume.

The model integrates every virtual millisecond during normal execution, blocking delays, firmware freezes and loss of supply. Each tick samples actuator and rain states immediately before events scheduled at the tick boundary. Changes between samples have up to 1 ms timing uncertainty. Volumes and rates use 0.001 L and 0.001 L/min configuration resolution. Integer accumulation conserves water and retains fractional meter pulses across ticks.

Stored water = initial + valve supply + collected rain − pumped water − leakage − overflow.

Storage stays within zero and capacity. At empty, available water goes to the pump before leakage. Insufficient water produces a dry-run indication and only actual delivered water generates pulses. At full, Net is the change in stored volume after overflow. Overflow shows both the current spill rate and the accumulated loss. Flow meter pulses pass through board power gating, conditioning and PCNT rollover. The GUI omits individual automatic counter events from the log for performance. The firmware still samples PCNT at its normal interval.

## Reproducible command-line runs

Use `--water` for a dry tank scenario with default starting volume. `--initial litres` and `--rain time_us off|light|heavy|litres_per_minute` also enable the model. Repeat rain events to change the weather. Manual float and pulse injection cannot be combined with automatic tank operation. [Sensor and actuator faults](SIL.md#sensor-faults) work in both modes. For example, use `--at 0 high-fault 2 --at 0 in-percent 50 --at 12000000 high-fault 0` to force the high float closed for 12 seconds and report half the inlet pulses. Use `--at 5000000 pump-fault 2 --at 5000000 out-percent 200 --at 15000000 pump-fault 0` to simulate a welded relay for ten seconds with double outlet pulse reporting. The last output lines report stored, collected, metered, leaked and spilled litres.

Starting at 290 L, schedule rain when the pump reaches full flow at 4.73 seconds. Run for one more minute.

```powershell
.\build\Release\pumpomat_sil.exe --initial 290 --us 64980000 `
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
  --rain 4980000 heavy | Select-Object -Last 7
```

Expected totals are 80 L of rain, 50 L pumped, 300 L stored and 20 L spilled. Replace `heavy` with `light` and `290` with `150` to finish at 105 L with zero overflow.

The [water tests](tests/water_tests.cpp) cover both scenarios, automatic filling and draining, reclosure hysteresis, dry running, leakage and supply loss. The [GUI tests](tests/gui_tests.cpp) also exercise the rain presets, automatic sensor ownership and overflow with the pump running.
