# PumpoMat milestone downloads

Each ZIP includes `version.json` with the commit, version, Actions run and test counts. Check downloads against `SHA256SUMS.txt` with `Get-FileHash` in PowerShell. Use a short writable path and extract each ZIP into its own directory.

## Windows x64

Run `PumpoMat.exe` from the extracted directory. If the Microsoft Visual C++ runtime is missing, run the bundled `vc_redist.x64.exe` installer. Keep the DLLs, plugin folders and hidden `.venv` together. The Test Runner uses the bundled Python interpreter and scenarios. It writes reports under `build/sil-reports`. The command-line simulator is `pumpomat_sil.exe` and the JSON Lines engine is `pumpomat_engine.exe`.

## ESP32

The firmware ZIP contains the `watercontroller` application, partition table, bootloader and OTA initialization image for the project's `esp32dev` configuration. The separate `network_check` build uses dummy settings and is excluded. No credentials are supplied. Match the target board and partition layout before flashing. Web 10.3 changes the second OTA slot and LittleFS offsets. Follow the [fresh installation procedure](NETWORK.md#fresh-esp32-installation) for an empty board switching layouts. No release job flashes hardware. SIL verification does not replace bench testing.

## Reports

Open `suite.html` offline for the Python scenario results. The reports ZIP also includes CTest logs and JUnit XML.

## Third-party components

PumpoMat uses Apache-2.0. Dependencies retain their own terms. Both builds include ArduinoJson 6.21.5 with its MIT license under `licenses/ArduinoJson.txt`. See the included licenses and source headers. The Windows build dynamically loads unmodified Qt 6.8.3 libraries under LGPL-3.0. The matching Qt Base source archive accompanies the release. You may replace the Qt libraries with compatible builds and reverse engineer for debugging those changes. The embedded CPython distribution includes its license under `.venv/Scripts`. Python package notices are in the adjacent packages directory. The Microsoft installer carries its own terms.

The firmware includes Arduino-ESP32 core and library sources alongside the binaries. To rebuild with modified libraries, check out the commit from `version.json`, install the platform from `SW/platformio.ini`, apply your changes in the framework package and run `pio run -e watercontroller` from SW.
