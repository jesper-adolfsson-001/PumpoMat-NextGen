# PumpoMat firmware baseline and build guide

[Architecture and roadmap](SIL-PLAN.md) · [Original PlatformIO project](reference/esp32-original) · [Portable application](lib/PumpoMat/src) · [ESP32 adapter](src/Esp32Hal.cpp)

Commit `5ae89e1` captures the original sources and a standalone copy. The copy includes platformio.ini, .gitignore and the complete original src directory. Source hashes matched before the refactor. Generated .pio files are excluded. Keep this copy frozen. Build it independently with `pio run -d reference/esp32-original -e watercontroller` from SW. The original dependency ranges are unchanged, so later library updates may affect rebuilds.

## Build from SW

- `pio run -e watercontroller` builds the ESP32 firmware alone.
- `.\build.ps1` configures CMake for VS 2022 x64, builds the ESP32 and native Debug tests, then runs CTest. Use `.\build.ps1 -Release` for native Release. PlatformIO retains its own build configuration.
- Open build/PumpoMat.sln after configuring to debug controller_tests in Visual Studio. The pumpomat library depends on esp32_check, which invokes PlatformIO on every CMake build of the library.

Requires PlatformIO, Visual Studio 2022 Desktop development with C++, Windows SDK and CMake 3.20+ (standalone or VS CMake tools). No upload occurs. The phase 1 test adapter supplies inputs, time and counters and records output edges and text. See the [Phase 2 runtime guide](SIL.md) for the headless SIL.

## Build results

ESP32 Dev Module, Arduino, espressif32 6.12.0, Arduino package 3.20017.241212+sha.dcc1105b, Xtensa 8.4.0+2021r2-patch5, Adafruit ST7735/ST7789 1.12.0 and GFX 1.13.0. Native MSVC 19.44.35211.0.

| PlatformIO release build | Static RAM (bytes) | Flash (bytes) |
|---|---:|---:|
| Original, clean | 22,032 | 309,173 |
| Phase 1 | 22,040 | 311,765 |
| Difference | +8 | +2,592 |

## Pin map retained from the working firmware

| Signal | GPIO | Behaviour |
|---|---|---|
| LED | 16 | Active high, toggles every second |
| Backlight | 5 | Active low, LEDC channel 0, 5 kHz, 12 bits, 50% |
| TFT CS / DC / reset | 21 / 22 / 27 | ST7735 black tab, rotation 3 |
| SPI SCK / MOSI | 18 / 23 | Write only, 16 MHz, reclaim GPIO19 low after SPI.begin |
| Valve / re-arm / pump buttons | 32 / 33 / 39 | Active low, external pull-ups |
| Low / high float | 34 / 35 | High when closed |
| Field supply OK | 36 | High when healthy |
| Pump / valve command | 17 / 19 | Initially low |
| Pump / valve re-arm | 13 / 14 | Initially low, 2 ms pulses |
| Inlet / outlet meter | 26 / 25 | PCNT units 0 / 1, rising edges, reset at 30,000 |

GPIO5 follows the working firmware despite the GPIO4 annotation in the revision H notes. The firmware has no latch readback. A recorded pulse only means the application issued it.

## Verification boundary

[Native checks](tests/controller_tests.cpp) exercise the buffered intro and direct drawing fallback, startup-held re-arm, 20 ms debounce, 50 ms qualification, command gating, pulse order and duration, float trips, field loss, 200 ms meter sampling, rollover and LED timing. Each fixture constructs a fresh controller. Drawing primitives are stubs. Frame counts assume zero rendering time.

Bench checks remain for actual pixels and partial transfers, pin levels at startup, SPI pin reclamation, PWM, pulse widths, electrical float and counter inputs, latch response and actuator behaviour. No hardware was flashed or measured during this refactor.
