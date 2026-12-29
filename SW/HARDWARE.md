# PumpoMat SIL hardware model

The [Windows controller and CLI](SIL.md) share [Board](simulation/hardware/Board.h). All transitions use simulated time, including transitions during startup, blocking firmware delays and frozen execution. The model follows the December 6, 2026 KiCad export (`tmp/order-final-dec06/net.xml` in the original workspace), the [baseline GPIO map](BASELINE.md) and the functional interlock requirements. The netlist is not required at runtime.

| Path | Pump | Valve |
|---|---|---|
| Series contact | Low float J2.1–2 | High float J2.3–4 |
| U7 conditioned input | GPIO34 | GPIO35 |
| Command / re-arm | GPIO17 / 13 | GPIO19 / 14 |
| U15 Q | Pin 5 | Pin 9 |
| Coil supply / switched return | J4.1–2 | J4.3–4 |
| Final state | Finder relay contacts closed | Normally closed valve open |

The GPIO36 field monitor and both conditioned floats are available to firmware. Latch, driver, coil and actuator state are visible to the test harness only. The existing HAL supplies active-low keys, LED, GPIO5 backlight PWM and TFT. Inlet GPIO26 and outlet GPIO25 count conditioned rising edges modulo 30,000. The field supply powers both flow sensors. Pending pulses are discarded on supply loss or MCU reset.

## Timing and interpretation

Configure a `sil::Timing` in microseconds as the third Runtime constructor argument. These values are functional test assumptions. Verify timing, coil decay, supply thresholds, contact bounce and interlock performance on the actual board before relying on them.

| Parameter | Default | Effect |
|---|---:|---|
| floatFilter | 250 µs | Require a continuous input change before U7 changes |
| settle | 50 ms | Require stable healthy inputs before accepting a re-arm edge |
| buttonFilter / flowDelay | 0 / 0 | Optional switch filtering and pulse transport delay |
| relayPickup / relayRelease | 10 / 5 ms | Delay from coil change to pump relay movement |
| valveOpen / valveClose | 200 / 200 ms | Delay from coil change to valve movement |

An open contact immediately interrupts its series coil circuit. An opening shorter than the filter interval can leave permission intact, allowing the coil to re-energize on closure. A qualified trip clears the latch. An interrupted movement cancels the pending actuator transition. The model uses discrete positions. The [physical tank simulator](WATER.md) uses these states to calculate water flow and volume.

U15 samples inverted command on a fresh rising re-arm edge. A high command prevents arming and clocks an existing permission low. Clear dominates. A held signal cannot re-arm on recovery. The 50 ms guard represents the specified operating sequence. It is configurable because the netlist alone does not establish an independent hardware timer. Set settle to zero to examine edge behaviour without that guard. Pulse widths are visible in the trace. The latch model responds to edges and does not enforce analog minimum widths.

A field monitor trip immediately removes both permissions. The meter supply has its own threshold. Opening the field link also disables flow sensing. USB-powered firmware continues. Logic loss resets the MCU and removes permissions. An MCU-only reset leaves external latch power intact. Freezing the MCU holds pins and suspends firmware while timers and PCNT continue. A complete trip and recovery during a freeze can leave stale commands on screen. A new valid re-arm edge and subsequent command are needed to run again.

## Reproduce a frozen pump command

From SW after a Debug build, run

```powershell
.\build\Debug\pumpomat_sil.exe --us 4850000 `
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
  --at 4550000 freeze 1 --at 4650000 low-ok 0 --at 4750000 low-ok 1
```

The pump coil goes off at 4,650,000 µs, permission clears at 4,650,250 µs and the relay opens at 4,655,000 µs. The GPIO remains high after recovery. Use `--at 4800000 logic-ok 0` to add logic loss.

[Hardware tests](tests/hardware_tests.cpp) drive individual board pins and exercise the integrated firmware. The [GUI tests](tests/gui_tests.cpp) also verify the frozen command, relay release, rail controls and reset.

## Voltage model

The common source feeds the converter and a separately disconnectable field branch. The converter supplies an ideal 5 V when active. Simulated USB can independently supply the 5 V rail. The model treats USB as the selected source when present and does not model source sharing or wiring. A powered 5 V rail produces 3.3 V unless the independent logic interruption is active. Below converter cutoff with USB absent the MCU resets, the display goes dark, and both latches clear. Timer events, including voltage recovery, continue.

| Device | Minimum to stay on | Restart / pickup |
|---|---:|---:|
| DC/DC converter | 9.0 V | 9.5 V |
| Field monitor | 21.2 V | 21.5 V |
| Float sensing | 12 V | 12 V |
| Flow meters | 9 V | 9 V |
| Pump relay | 12 V | 18 V |
| Valve coil | 12 V | 18 V |

The requested 9 V converter minimum and nominal 21.2 V monitor estimate from the 75 kOhm / 10 kOhm divider are the starting points. All remaining values are provisional assumptions. Each device drops below its minimum and recovers at or above its restart threshold. Equal values disable hysteresis. A running converter stays on at exactly 9 V. After dropout it needs 9.5 V by default. The initial runtime starts at 24 V.

The model uses digital thresholds with ideal regulated outputs. No converter hold-up time, load sag, analog supervisor waveform, USB switchover transient or regulator dropout curve is included. Even a very short simulated crossing can reset logic. Verify actual cutoffs and timing on the bench. Relay and valve thresholds approximate hold and pickup. With the defaults, the field interlock trips first. Configuring a lower field cutoff than a coil threshold can allow coil dropout and pickup while permission remains set.

Use `Runtime::configurePower` with `sil::Thresholds` in integer millivolts. Minimum must be positive, restart must be at least minimum and at most 30000. A ramp schedules one sample at a time, with intervals from 1 microsecond to 1 millisecond. Samples round to the nearest mV. Threshold transitions occur on the first qualifying sample. Dips use exact scheduled edges. The trace records input changes, rail transitions and firmware boot events.

### CLI examples

A running pump experiences 19 V for half a second, then the input recovers. Firmware stays powered and the relay stays disarmed.

```powershell
.\build\Release\pumpomat_sil.exe --us 5200000 --threshold converter 9000 9500 `
  --at 4030000 rearm-key 0 --at 4051000 rearm-key 1 `
  --at 4072000 rearm-key 0 --at 4093000 rearm-key 1 `
  --at 4114000 rearm-key 0 --at 4135000 rearm-key 1 `
  --at 4156000 rearm-key 0 --at 4177000 rearm-key 1 `
  --at 4198000 rearm-key 0 --at 4219000 rearm-key 1 `
  --at 4240000 rearm-key 0 --at 4261000 rearm-key 1 `
  --at 4282000 rearm-key 0 --at 4303000 rearm-key 1 `
  --at 4324000 rearm-key 0 --at 4345000 rearm-key 1 `
  --at 4366000 pump-key 0 --at 4387000 pump-key 1 --at 4408000 rearm-key 0 --at 4429000 rearm-key 1 `
  --at 4450000 pump-key 0 --at 4500000 pump-key 1 --dip 4650000 19000 500000
```

Ramp through converter cutoff and back. Repeat with `--at 0 usb 1` to keep the controller powered.

```powershell
.\build\Release\pumpomat_sil.exe --us 6500000 --ramp 4200000 8000 1000000 --ramp 5300000 24000 1000000
```
