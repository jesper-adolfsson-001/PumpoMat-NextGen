# PumpoMat

The Sprinkl irrigation controller combines an ESP32, a water tank and an automated watering system.

| Folder | Entry point |
| --- | --- |
| [MECH](MECH/) | FreeCAD models and macros for the mechanical design |
| [HW](HW/) | Open [Test001.kicad_pro](HW/Test001/Test001.kicad_pro) in KiCad 10. The project includes its local symbols and footprints. |
| [SW](SW/) | Open this folder in PlatformIO. See the [SIL build guide](SW/SIL.md), [test guide](SW/TEST-ENGINE.md) and [development plan](SW/SIL-PLAN.md). |

## Downloads

See [GitHub Releases](https://github.com/jesper-adolfsson-001/PumpoMat-NextGen/releases) for published milestones and the [package guide](SW/RELEASES.md) for the Windows simulator, ESP32 firmware and test reports.

## Windows build

With the toolchain and Qt installed as described in the SIL guide, run from the repository root in PowerShell.

~~~powershell
Set-Location SW
uv sync --locked
.\build.ps1 -Release -Test
~~~

## Hardware development

Edit the files under HW/Test001. The assembly notes and scripts under HW document earlier design stages. Run scripts from HW only after checking the input revision. Some depend on local staging directories, and publishing or demo scripts can overwrite design files. They are unnecessary for opening the current project.
