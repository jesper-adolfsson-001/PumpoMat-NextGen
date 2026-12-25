set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_library(controller_ui STATIC Window.cpp TestRunner.cpp Faults.cpp Power.cpp Tank.cpp NetworkHost.cpp)
target_link_libraries(controller_ui PUBLIC sil_panel Qt6::Widgets Qt6::Network)
target_compile_definitions(controller_ui PRIVATE _CRT_SECURE_NO_WARNINGS)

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

add_executable(gui_tests ../tests/gui_tests.cpp)
target_link_libraries(gui_tests PRIVATE controller_ui Qt6::Test)
add_test(NAME virtual_controller COMMAND gui_tests -platform offscreen)
set_tests_properties(virtual_controller PROPERTIES TIMEOUT 30)

add_executable(network_tests ../tests/network_tests.cpp)
target_link_libraries(network_tests PRIVATE controller_ui Qt6::Test)
add_test(NAME network_loopback COMMAND network_tests -platform offscreen)
set_tests_properties(network_loopback PROPERTIES TIMEOUT 30)
