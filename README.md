# PumpoMat

**PumpoMat is an ESP32 irrigation system with a Windows simulator.** Its Sprinkl controller waters from a storage tank, refills as needed and adjusts the weekly schedule for rain. Try the same C++ controller on a virtual tank, follow a storm in the local web app and see how much water reached the lawn.

[Download a release](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/releases/latest) · [Run the simulator](#try-the-simulator) · [Explore the design](#inside-the-controller) · [View test runs](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/actions/workflows/build.yml)

![Supply water passes through the valve and inlet meter into the tank. Rain enters separately. Pump discharge splits between the outlet meter and its bypass, then rejoins before the garden.](docs/figures/water-path.svg)

## How a dose reaches the garden

Choose a volume on the [three-button panel](SW/PHASE-B.md), start a job from the [local dashboard](SW/NETWORK.md), or set a weekly schedule. For a **10 L metered dose**, the controller counts outlet pulses until it reaches the calibrated target. If the tank runs low after 6 L, it pauses, refills and delivers the remaining 4 L.

The two meters see different parts of the water circuit.

| Path | What the controller knows |
| --- | --- |
| **Supply → tank** | All supply water passes through the inlet meter. There is no inlet bypass. Collected rain enters the tank separately. |
| **Tank → garden** | Pump discharge splits between the outlet meter and a parallel bypass. Both branches feed the garden. The controller converts branch pulses into **total delivered litres** using a calibrated factor. |

For example, 21,600 outlet pulses during a measured 240 L discharge give **90 pulses per litre**. A 10 L target then corresponds to 900 pulses. Changing the bypass setting, hose or nozzle can change that relationship. See [meter and timing calibration](SW/PHASE-B.md#bypassed-yf-b10-and-timing-procedure).

## How rain changes the next dose

Suppose the lawn is due **5 mm**. An automatic pump-out has already earned **2 mm** of rain credit. If Open-Meteo predicts another **3 mm** of qualifying rain, Sprinkl can skip this run. It records **2 mm saved** and carries **3 mm forward**. If the storm misses, that 3 mm remains due. If the tank fills and pumps out, new credit can settle it.

```mermaid
flowchart LR
    Tank["Automatic pump-out"] --> Credit["Rain credit"]
    Credit --> Dose["Next scheduled dose"]
    Plan["Weekly target + carried demand"] --> Dose
    Weather["Optional Open-Meteo forecast"] -->|Can defer watering| Dose
    Dose -->|Deliver| Pump["Pump to lawn"]
    Dose -->|Defer| Later["Carry to next run"]
    Tank --> Lawn["Lawn Water · mm"]
    Pump --> Lawn
    Manual["Water now"] --> Lawn
```

**Did the lawn get enough water this week?** Open **Stats → Lawn Water** and choose the weekly view. It combines estimated rain falling directly on the lawn with water delivered by rain pump-out, scheduled runs and manual watering. The [forecast](SW/OPEN-METEO-PLAN.md) is shown separately. Only rain credit actually used by a scheduled dose counts towards savings.

## Inside the controller

PumpoMat is an AI-assisted engineering project spanning the printed enclosure parts, control electronics, firmware and test bench. Each directory contains the editable design for one part of the system.

| Design | Start here | Interface to the rest of the system |
| --- | --- | --- |
| [**MECH**](MECH/) | [Panel geometry and FreeCAD workflow](MECH/Controller%20Holder/README.md) | Locates the display PCB, viewing window, LED and three keys in the enclosure lid. |
| [**HW**](HW/) | [KiCad design and connector map](HW/README.md) | Connects the ESP32 to the panel, flow meters, float switches and two 24 V control channels. |
| [**SW**](SW/) | [Firmware architecture and simulator](SW/README.md) | Reads contacts and pulses, draws the display and issues separate commands and re-arm pulses for the valve and pump. |

### Mechanical fit

<table>
  <tr>
    <td width="32%"><img src="MECH/Controller%20Holder/Controller%20Holder%20-%20screen%20offset.png" alt="FreeCAD front view of the faceplate with its display window, LED opening and three button holes"></td>
    <td>
      <strong>Six clips secure the faceplate to the lid.</strong> The design fits a 72 × 72 mm cutout with 4 mm corner radii in a 2.5 mm lid. The display PCB stays on its mounting points while the window and seal groove shift 2.5 mm to the right to align with the visible screen.
      <br><br>
      <a href="MECH/Controller%20Holder/Controller%20Holder%20-%20screen%20offset.FCStd">Editable model</a> · <a href="MECH/Controller%20Holder/Controller%20Holder%20-%20screen%20offset.stl">Print mesh</a> · <a href="MECH/Controller%20Holder/Make%20Screwless%20Holder.FCMacro">FreeCAD macro</a>
    </td>
  </tr>
</table>

### Electronics and interlocks

![Three keys, a display and an LED connect to the ESP32. Meter pulses, float states and field supply status are inputs. Each output has its own command, re-arm signal, latch, driver and float in the coil circuit.](docs/figures/control.svg)

When the tank fills, the **high float** cuts power to the inlet valve coil. The normally closed valve then shuts. When the tank runs low, the **low float** cuts power to the external pump relay coil. Each contact can interrupt coil power independently of the ESP32 command.

After a latched trip, the controller must turn the command off, wait for healthy inputs, issue a fresh re-arm pulse and then request operation. The ESP32 cannot read back the latch. A command, coil power and measured water flow are three distinct observations.

[Revision N circuit](HW/Test001/TANK-CONTROL.md) · [Interlock requirements](HW/TANK-INTERLOCK-REQUIREMENTS.md) · [Firmware pin map](SW/BASELINE.md#pin-map-retained-from-the-working-firmware)

### One application, two targets

The [hardware abstraction layer](SW/lib/PumpoMat/src/Hal.h) gives the controller the same clock, input, output, storage and display operations on both targets. On Windows, software-in-the-loop (SIL) testing closes the loop by turning simulated actuator commands back into float transitions and meter pulses.

| Interface | ESP32 · Arduino | Windows · MSVC and Qt |
| --- | --- | --- |
| Operator | Three keys, status LED and 160 × 128 ST7735 TFT over SPI | Clickable keys, keyboard shortcuts and the same display pixels |
| Local web app | [Home, status and password management](SW/NETWORK.md#esp32-sprinkl-assets) on the LAN | [Home, Schedule, Stats, Forecast and Setup](SW/README.md#explore-sprinkl-in-a-browser) on the same PC |
| Weather and time | Optional live Open-Meteo forecasts over Wi-Fi | Replay simulated rain forecasts or opt in to live requests. Both targets support Manual and Location time zones. |
| Sensors | GPIO levels and hardware pulse counters | [Board model](SW/simulation/hardware/Board.cpp) driven by the [tank and flow model](SW/simulation/physics/Water.cpp) |
| Outputs | Independent valve and pump drivers | Inspect commands, latch permissions, coils and actuator states separately |
| Time and testing | [ESP32 adapter](SW/src/Esp32Hal.cpp) and physical hardware | [Virtual clock](SW/targets/sil/Runtime.cpp), fault injection and [Python scenarios](SW/tests/python/) over JSON Lines |

## Try the simulator

For the latest web features, [build from source](#build-and-verify). For a packaged milestone, extract the [Windows x64 ZIP](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/releases/latest) into a writable folder and open `PumpoMat.exe`. Features depend on the [release](SW/RELEASES.md).

**Try Sprinkl in your browser.** In the simulator toolbar, choose **Network → Pair this PC**. On **Home**, the H and L indicators show the two floats. A blue triangle means the water is somewhere between them. Open **Schedule** to preview a dose or **Forecast** to inspect the next six-hour rain intervals. The simulator bundles the web app and serves it locally.

**Can a tank overflow while the pump is running?** Enable the simulated tank and open **Setup → System → Dev.Mode** on the controller display. Re-arm the outputs and start the pump. Select **Heavy rain** and run at **100×** until the tank fills.

[![Windows simulator showing a full 300 L tank, the valve blocked, the pump delivering 50 L/min and overflow of 30 L/min.](docs/figures/simulator.png)](docs/figures/simulator.png)

In this simulation, rain adds **80 L/min** and the pump removes **50 L/min**. The high float blocks the supply valve, but rain keeps entering. The remaining **30 L/min** spills over. [Explore the water model](SW/WATER.md)

## Build and verify

Open [SW](SW/) in PlatformIO for the ESP32. For Windows, install the [MSVC toolchain](SW/BASELINE.md) and [Qt](SW/SIL.md#qt-setup-on-a-new-machine), then run from the repository root in PowerShell.

```powershell
Set-Location SW
uv sync --locked
.\build.ps1 -Release -Test
```

The build checks both ESP32 profiles and runs the Windows tests without flashing hardware. Use `.\build.ps1 -Release -Gui` to launch the simulator after testing.

See the [latest verification runs](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/actions/workflows/build.yml) for test results and firmware size. Manual hardware checks covered the valve coil, pump relay, floats, LED, display and flow meters. On-device Wi-Fi, weather and web checks remain open.

> **Upgrading an ESP32 from the old flash layout?** Read the [fresh USB installation guide](SW/NETWORK.md#fresh-esp32-installation) first. The new application slots overlap the old filesystem. A clean installation erases saved settings, credentials, statistics and web files.

> **Editing the electronics** · Work in [HW/Test001](HW/Test001/), which includes the local KiCad symbols and footprints. Some older scripts in HW target earlier revisions or overwrite design files. Opening the project requires no scripts.

[Simulator guide](SW/SIL.md) · [Test engine](SW/TEST-ENGINE.md) · [Development plan](SW/SIL-PLAN.md) · [Apache-2.0](LICENSE)
