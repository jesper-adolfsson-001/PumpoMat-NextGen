set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_library(controller_ui STATIC Window.cpp ForecastDialog.cpp TestRunner.cpp Faults.cpp Power.cpp Tank.cpp OtaApi.cpp NetworkHost.cpp WifiPanel.cpp WifiPortal.cpp PhoneSetup.cpp WifiFiles.cpp)
# Bundle the offline web client in the simulator, including packaged releases.
set(web_root "${PROJECT_SOURCE_DIR}/web")
qt_add_resources(controller_ui sprinkl_web
  PREFIX "/app" BASE "${web_root}"
  FILES "${web_root}/index.html" "${web_root}/app.css" "${web_root}/app.js" "${web_root}/garden.svg")
target_link_libraries(controller_ui PUBLIC sil_weather Qt6::Widgets Qt6::Network PRIVATE crypt32)
target_compile_definitions(controller_ui PRIVATE _CRT_SECURE_NO_WARNINGS)
if(MSVC)
  target_compile_options(controller_ui PRIVATE /utf-8)
endif()

# Keep both executables runnable directly from the Visual Studio output folder.
add_custom_command(TARGET controller_ui POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:controller_ui>/platforms" "$<TARGET_FILE_DIR:controller_ui>/tls"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:Qt6::Core>" "$<TARGET_FILE:Qt6::Gui>" "$<TARGET_FILE:Qt6::Widgets>"
    "$<TARGET_FILE:Qt6::Network>" "$<TARGET_FILE:Qt6::Test>" "$<TARGET_FILE_DIR:controller_ui>"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:Qt6::QSchannelBackendPlugin>" "$<TARGET_FILE_DIR:controller_ui>/tls/"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>" "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
    "$<TARGET_FILE_DIR:controller_ui>/platforms" VERBATIM)
set_target_properties(controller_ui PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
qt_add_executable(PumpoMatGui main.cpp)
set_target_properties(PumpoMatGui PROPERTIES WIN32_EXECUTABLE TRUE OUTPUT_NAME PumpoMat)
target_link_libraries(PumpoMatGui PRIVATE controller_ui)

if(sil_python)
  add_custom_command(TARGET PumpoMatGui POST_BUILD
    COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/prepare_ota_sim.py" "$<TARGET_FILE_DIR:PumpoMatGui>/ota-sil" VERBATIM)
  add_executable(ota_api_tests ../tests/ota_api_tests.cpp)
  target_link_libraries(ota_api_tests PRIVATE controller_ui Qt6::Test)
  add_test(NAME ota_loopback COMMAND "${sil_python}" "${PROJECT_SOURCE_DIR}/tools/test_ota_storage.py" "$<TARGET_FILE:ota_api_tests>")
  set_tests_properties(ota_loopback PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
endif()

add_executable(gui_tests ../tests/gui_tests.cpp)
target_link_libraries(gui_tests PRIVATE controller_ui Qt6::Test)
add_test(NAME virtual_controller COMMAND gui_tests -platform offscreen)
set_tests_properties(virtual_controller PROPERTIES TIMEOUT 30)

add_executable(wifi_file_tests ../tests/wifi_file_tests.cpp)
target_link_libraries(wifi_file_tests PRIVATE controller_ui Qt6::Test)
add_test(NAME wifi_recovery COMMAND wifi_file_tests -platform offscreen)
set_tests_properties(wifi_recovery PROPERTIES TIMEOUT 30)

add_executable(portal_tests ../tests/portal_tests.cpp)
target_link_libraries(portal_tests PRIVATE controller_ui Qt6::Test)
add_test(NAME wifi_portal COMMAND portal_tests)
set_tests_properties(wifi_portal PROPERTIES TIMEOUT 30)

add_executable(wifi_sil_tests ../tests/wifi_sil_tests.cpp)
target_link_libraries(wifi_sil_tests PRIVATE controller_ui sil_engine Qt6::Test)
add_test(NAME wifi_sil COMMAND wifi_sil_tests -platform offscreen)
set_tests_properties(wifi_sil PROPERTIES TIMEOUT 30)

add_executable(network_tests ../tests/network_tests.cpp)
target_link_libraries(network_tests PRIVATE controller_ui Qt6::Test)
add_test(NAME network_loopback COMMAND network_tests -platform offscreen)
set_tests_properties(network_loopback PROPERTIES TIMEOUT 30)

# Run the ESP32 asset store against the exact bundle built by PlatformIO.
set(web_output "${PROJECT_SOURCE_DIR}/.pio/build/network_check/web")
add_executable(web_assets_tests ../tests/web_assets_tests.cpp ../src/WebAssets.cpp)
# MSBuild excludes the hidden .pio directory from incremental header tracking.
# Mirror the generated pin after PlatformIO so a changed web page also rebuilds the test.
set(web_test_dir "${CMAKE_CURRENT_BINARY_DIR}/web-pin")
add_custom_target(web_test_pin
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${web_test_dir}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${web_output}/WebPin.h" "${web_test_dir}/WebPin.h"
  VERBATIM)
add_dependencies(web_test_pin esp32_check)
add_dependencies(web_assets_tests web_test_pin)
target_link_libraries(web_assets_tests PRIVATE Qt6::Core)
target_include_directories(web_assets_tests PRIVATE ../src "${web_test_dir}")
target_compile_definitions(web_assets_tests PRIVATE PUMPOMAT_SIL _CRT_SECURE_NO_WARNINGS)
add_test(NAME web_asset_storage COMMAND web_assets_tests "${web_output}/sprinkl.pmw")
