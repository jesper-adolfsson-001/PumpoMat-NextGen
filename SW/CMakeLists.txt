cmake_minimum_required(VERSION 3.20)
project(PumpoMat LANGUAGES C CXX)

find_program(PIO NAMES pio platformio HINTS "$ENV{USERPROFILE}/.platformio/penv/Scripts" REQUIRED)
add_custom_target(esp32_check
  COMMAND "${PIO}" run -e watercontroller -e network_check
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  VERBATIM)

add_library(pumpomat STATIC
  lib/PumpoMat/src/Stats.cpp
  lib/PumpoMat/src/WebAccess.cpp
  lib/PumpoMat/src/Network.cpp
  lib/PumpoMat/src/WifiManager.cpp
  lib/PumpoMat/src/WifiDisplay.cpp
  lib/PumpoMat/src/qr/qrcodegen.c
  lib/PumpoMat/src/Watering.cpp
  lib/PumpoMat/src/Weekly.cpp
  lib/PumpoMat/src/Et0.cpp
  lib/PumpoMat/src/WeeklyPanel.cpp
  lib/PumpoMat/src/CalibrationRun.cpp
  lib/PumpoMat/src/Flow.cpp
  lib/PumpoMat/src/WaterBalance.cpp
  lib/PumpoMat/src/PumpOutRain.cpp
  lib/PumpoMat/src/DatedRainCredit.cpp
  lib/PumpoMat/src/ScheduledDose.cpp
  lib/PumpoMat/src/RainForecast.cpp
  lib/PumpoMat/src/ForecastRefresh.cpp
  lib/PumpoMat/src/ForecastJson.cpp
  lib/PumpoMat/src/WeatherPanel.cpp
  lib/PumpoMat/src/Home.cpp
  lib/PumpoMat/src/Alerts.cpp
  lib/PumpoMat/src/Controls.cpp
  lib/PumpoMat/src/Dashboard.cpp
  lib/PumpoMat/src/StatsPanel.cpp
  lib/PumpoMat/src/PumpoMat.cpp
  lib/PumpoMat/src/sprinkl.cpp)
target_include_directories(pumpomat PUBLIC lib/PumpoMat/src
  PRIVATE "${PROJECT_SOURCE_DIR}/.pio/libdeps/watercontroller/ArduinoJson/src")
target_compile_features(pumpomat PUBLIC cxx_std_11)
target_compile_definitions(pumpomat PUBLIC PUMPOMAT_SIL)
add_dependencies(pumpomat esp32_check)

enable_testing()

# The size reporter is independent of Qt and uses the installed ESP32 tools.
set(sil_python "${PROJECT_SOURCE_DIR}/.venv/Scripts/python.exe")
if(NOT EXISTS "${sil_python}")
  find_package(Python3 3.10 QUIET COMPONENTS Interpreter)
  set(sil_python "${Python3_EXECUTABLE}")
endif()
if(sil_python)
  add_custom_target(firmware_size ALL
    COMMAND "${sil_python}" tools/firmware_size.py --pio "${PIO}"
            --out "${CMAKE_BINARY_DIR}/firmware-size"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    VERBATIM)
  add_dependencies(firmware_size esp32_check)
  if(WIN32)
    add_executable(ota_verify tools/ota_verify.cpp src/OtaPackage.cpp)
    target_include_directories(ota_verify PRIVATE src lib/PumpoMat/src)
    target_compile_features(ota_verify PRIVATE cxx_std_11)
    target_link_libraries(ota_verify PRIVATE bcrypt)
    add_dependencies(ota_verify esp32_check)
    add_test(NAME ota_package
      COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_ota_package.py" "$<TARGET_FILE:ota_verify>")
  endif()
  add_test(NAME web_bundle_tests
    COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_web_bundle.py")
  add_test(NAME esp32_partition_layout
    COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_partition_layout.py")
  add_test(NAME firmware_size_tests
    COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_firmware_size.py")
else()
  message(STATUS "Firmware size reporting requires Python 3.10 or newer")
endif()

add_executable(controller_tests tests/controller_tests.cpp)
target_link_libraries(controller_tests PRIVATE pumpomat)
add_test(NAME controller COMMAND controller_tests)
add_executable(et0_tests tests/et0_tests.cpp)
target_link_libraries(et0_tests PRIVATE pumpomat)
add_test(NAME et0_target COMMAND et0_tests)
add_executable(web_access_tests tests/web_access_tests.cpp)
target_link_libraries(web_access_tests PRIVATE pumpomat)
add_test(NAME web_access COMMAND web_access_tests)

add_executable(wifi_tests tests/wifi_tests.cpp)
target_link_libraries(wifi_tests PRIVATE pumpomat)
add_test(NAME wifi_manager COMMAND wifi_tests)

add_library(sil_runtime STATIC targets/sil/VirtualOta.cpp src/OtaPackage.cpp targets/sil/Runtime.cpp targets/sil/VirtualForecast.cpp simulation/hardware/Board.cpp simulation/hardware/VirtualWifi.cpp simulation/physics/Water.cpp)
target_include_directories(sil_runtime PUBLIC targets/sil src simulation/hardware simulation/physics)
target_compile_features(sil_runtime PUBLIC cxx_std_17)
target_link_libraries(sil_runtime PUBLIC pumpomat bcrypt)

add_executable(cloud_exchange_tests tests/cloud_exchange_tests.cpp)
target_include_directories(cloud_exchange_tests PRIVATE tests/fake_idf src)
target_link_libraries(cloud_exchange_tests PRIVATE sil_runtime)
add_test(NAME cloud_exchange COMMAND cloud_exchange_tests)

add_executable(virtual_wifi_tests tests/virtual_wifi_tests.cpp)
target_link_libraries(virtual_wifi_tests PRIVATE sil_runtime)
add_test(NAME virtual_wifi COMMAND virtual_wifi_tests)

add_executable(pumpomat_sil targets/sil/main.cpp)
target_link_libraries(pumpomat_sil PRIVATE sil_runtime)
# Open Setup, move six rows to System and open Dev.Mode before Rearm.
set(dev_mode_keys)
foreach(i RANGE 0 6)
  math(EXPR down "4030000 + 50000 * ${i}")
  math(EXPR up "${down} + 25000")
  list(APPEND dev_mode_keys --at ${down} rearm-key 0 --at ${up} rearm-key 1)
endforeach()
add_test(NAME sil_cli COMMAND pumpomat_sil --us 4550000 ${dev_mode_keys}
  --at 4380000 pump-key 0 --at 4405000 pump-key 1
  --at 4430000 pump-key 0 --at 4455000 pump-key 1 --at 4490000 rearm-key 0)
set_tests_properties(sil_cli PROPERTIES PASS_REGULAR_EXPRESSION "4510000.pump-rearm.1")
add_executable(sil_tests tests/sil_tests.cpp)
target_link_libraries(sil_tests PRIVATE sil_runtime)
add_test(NAME sil_runtime COMMAND sil_tests)
set_tests_properties(sil_cli sil_runtime PROPERTIES TIMEOUT 15)
add_executable(hardware_tests tests/hardware_tests.cpp)
target_link_libraries(hardware_tests PRIVATE sil_runtime)
add_test(NAME board_hardware COMMAND hardware_tests)
set_tests_properties(board_hardware PROPERTIES TIMEOUT 15)

add_executable(power_tests tests/power_tests.cpp)
target_link_libraries(power_tests PRIVATE sil_runtime)
add_test(NAME supply_voltage COMMAND power_tests)
add_test(NAME voltage_cli COMMAND pumpomat_sil --us 4500000 --threshold monitor 21000 21500
  --at 4100000 mv 21100 --dip 4200000 19000 100000 --ramp 4350000 24000 50000)
set_tests_properties(voltage_cli PROPERTIES PASS_REGULAR_EXPRESSION "4200000.field-ok.0")
set_tests_properties(supply_voltage voltage_cli PROPERTIES TIMEOUT 15)

add_executable(calibration_tests tests/calibration_tests.cpp)
target_link_libraries(calibration_tests PRIVATE sil_runtime)
add_test(NAME bypass_calibration COMMAND calibration_tests)

if(sil_python)
  add_executable(ota_adapter_tests tests/ota_adapter_tests.cpp src/OtaAdapter.cpp src/OtaTrust.cpp)
  target_compile_definitions(ota_adapter_tests PRIVATE PM_NETWORK_CHECK)
  target_link_libraries(ota_adapter_tests PRIVATE sil_runtime)
  add_test(NAME ota_adapter COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_ota_storage.py" "$<TARGET_FILE:ota_adapter_tests>")
  add_executable(ota_storage_tests tests/ota_storage_tests.cpp)
  target_link_libraries(ota_storage_tests PRIVATE sil_runtime)
  add_test(NAME ota_storage COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_ota_storage.py" "$<TARGET_FILE:ota_storage_tests>")
endif()

add_executable(ota_maintenance_tests tests/ota_maintenance_tests.cpp)
target_link_libraries(ota_maintenance_tests PRIVATE sil_runtime)
add_test(NAME ota_maintenance COMMAND ota_maintenance_tests)

add_executable(weekly_tests tests/weekly_tests.cpp)
target_link_libraries(weekly_tests PRIVATE sil_runtime)
add_test(NAME weekly_watering COMMAND weekly_tests)
set_tests_properties(weekly_watering PROPERTIES TIMEOUT 60)

add_executable(balance_tests tests/balance_tests.cpp)
target_link_libraries(balance_tests PRIVATE sil_runtime)
add_test(NAME rain_credit COMMAND balance_tests)

add_executable(forecast_tests tests/forecast_tests.cpp)
target_link_libraries(forecast_tests PRIVATE pumpomat)
add_test(NAME rain_forecast COMMAND forecast_tests)

add_executable(manual_tests tests/manual_tests.cpp)
target_link_libraries(manual_tests PRIVATE sil_runtime)
add_test(NAME manual_watering COMMAND manual_tests)
set_tests_properties(manual_watering PROPERTIES TIMEOUT 30)

add_executable(water_tests tests/water_tests.cpp)
target_link_libraries(water_tests PRIVATE sil_runtime)
add_test(NAME water_balance COMMAND water_tests)
add_test(NAME rain_cli COMMAND pumpomat_sil --initial 299 --rain 0 heavy --rain 1500000 off --us 2000000)
set_tests_properties(rain_cli PROPERTIES PASS_REGULAR_EXPRESSION "2000000.overflow-L.1.000000")
set_tests_properties(water_balance rain_cli PROPERTIES TIMEOUT 30)

list(APPEND CMAKE_PREFIX_PATH "${PROJECT_SOURCE_DIR}/build/Qt/6.8.3/msvc2022_64")
option(REQUIRE_GUI "Fail configuration if Qt is unavailable" OFF)
if(REQUIRE_GUI)
  find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Test Network)
else()
  find_package(Qt6 6.5 QUIET COMPONENTS Widgets Test Network)
endif()
set(have_desktop ${Qt6_FOUND})
find_package(Qt6 6.5 QUIET COMPONENTS Core)
if(TARGET Qt6::Core)
  # Both display adapters use the GFX implementation installed by PlatformIO.
  add_library(sil_panel STATIC desktop/Panel.cpp desktop/Canvas.cpp)
  add_dependencies(sil_panel esp32_check)
  target_link_libraries(sil_panel PUBLIC sil_runtime Qt6::Core)
  target_include_directories(sil_panel PUBLIC desktop desktop/compat
    "${PROJECT_SOURCE_DIR}/.pio/libdeps/watercontroller/Adafruit GFX Library")
  target_compile_definitions(sil_panel PUBLIC ARDUINO=10800 PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(have_desktop)
  add_library(sil_weather STATIC desktop/OpenMeteo.cpp)
  target_link_libraries(sil_weather PUBLIC sil_panel Qt6::Network)
  add_subdirectory(desktop)
else()
  message(STATUS "Qt unavailable. Building headless SIL only. See SIL.md")
endif()

# The core-only script interface gains a loopback fixture with desktop Qt.
if(TARGET sil_panel)
  add_library(sil_engine STATIC simulation/engine/Session.cpp simulation/engine/Preconditions.cpp simulation/engine/Lab.cpp simulation/engine/Recorder.cpp)
  target_include_directories(sil_engine PUBLIC simulation/engine)
  target_link_libraries(sil_engine PUBLIC sil_panel)
  if(have_desktop)
    target_link_libraries(sil_engine PUBLIC sil_weather)
    target_compile_definitions(sil_engine PUBLIC SIL_WEATHER_FIXTURE)
  endif()
  add_executable(pumpomat_engine targets/sil/engine_main.cpp)
  if(have_desktop)
    add_custom_command(TARGET pumpomat_engine POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::Network>" "$<TARGET_FILE_DIR:pumpomat_engine>"
      VERBATIM)
  endif()
  target_link_libraries(pumpomat_engine PRIVATE sil_engine)
  add_custom_command(TARGET pumpomat_engine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::Core>" "$<TARGET_FILE_DIR:pumpomat_engine>"
    VERBATIM)
  add_executable(engine_tests tests/engine_tests.cpp)
  target_link_libraries(engine_tests PRIVATE sil_engine)
  add_dependencies(engine_tests pumpomat_engine)
  add_test(NAME script_engine COMMAND engine_tests "$<TARGET_FILE:pumpomat_engine>")
  set_tests_properties(script_engine PROPERTIES TIMEOUT 30)

  # Use the host ArduinoJson configuration without the panel's Arduino shim.
  add_executable(portal_json_tests tests/portal_json_tests.cpp)
  target_include_directories(portal_json_tests PRIVATE "${PROJECT_SOURCE_DIR}/.pio/libdeps/watercontroller/ArduinoJson/src")
  target_link_libraries(portal_json_tests PRIVATE pumpomat Qt6::Core)
  add_dependencies(portal_json_tests pumpomat_engine)
  add_test(NAME wifi_portal_json COMMAND portal_json_tests)

  add_executable(stats_tests tests/stats_tests.cpp)
  target_include_directories(stats_tests PRIVATE desktop)
  target_link_libraries(stats_tests PRIVATE sil_runtime Qt6::Core)
  add_dependencies(stats_tests pumpomat_engine)
  add_test(NAME statistics_storage COMMAND stats_tests)
  add_executable(stats_verification tests/stats_verification.cpp)
  target_include_directories(stats_verification PRIVATE desktop)
  target_link_libraries(stats_verification PRIVATE sil_runtime Qt6::Core)
  add_dependencies(stats_verification pumpomat_engine)
  add_test(NAME statistics_recovery COMMAND stats_verification)
  set_tests_properties(statistics_storage statistics_recovery PROPERTIES TIMEOUT 30)

  execute_process(COMMAND "${sil_python}" -c "import pytest"
    RESULT_VARIABLE pytest_check ERROR_QUIET)
  if(TARGET controller_ui)
    target_compile_definitions(controller_ui PRIVATE
      SIL_PROJECT_ROOT="${PROJECT_SOURCE_DIR}" SIL_PYTHON="${sil_python}")
    add_dependencies(PumpoMatGui pumpomat_engine)
  endif()
  if(pytest_check STREQUAL "0")
    add_test(NAME python_scenarios
      COMMAND "${sil_python}" -m pytest -q tests/python --engine "$<TARGET_FILE:pumpomat_engine>"
        --sil-report "${CMAKE_BINARY_DIR}/sil-reports/$<CONFIG>/suite.html"
      WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    set_tests_properties(python_scenarios PROPERTIES TIMEOUT 120)
    if(TARGET controller_ui)
      add_executable(runner_tests tests/runner_tests.cpp)
      target_link_libraries(runner_tests PRIVATE controller_ui Qt6::Test)
      target_compile_definitions(runner_tests PRIVATE SIL_PROJECT_ROOT="${PROJECT_SOURCE_DIR}")
      add_dependencies(runner_tests pumpomat_engine)
      add_test(NAME gui_test_runner COMMAND runner_tests -platform offscreen)
      set_tests_properties(gui_test_runner PROPERTIES TIMEOUT 90)
    endif()
  else()
    message(STATUS "Python scenarios disabled. Run uv sync in software to enable pytest.")
  endif()
endif()
