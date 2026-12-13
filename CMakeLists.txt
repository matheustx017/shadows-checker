cmake_minimum_required(VERSION 3.23)
project(ShadowsChecker VERSION 1.0.0 LANGUAGES CXX RC)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Build for 64-bit Windows with an MSVC-compatible compiler.")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)

# Dear ImGui v1.92.9b (f1cc2ae15e53a861a874c3034aae6798fde194ab), MIT.
set(IMGUI third_party/imgui)
add_library(imgui STATIC
  ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
  ${IMGUI}/backends/imgui_impl_win32.cpp ${IMGUI}/backends/imgui_impl_dx11.cpp)
target_include_directories(imgui PUBLIC ${IMGUI} ${IMGUI}/backends)
target_link_libraries(imgui PUBLIC d3d11 dxgi d3dcompiler dwmapi)

add_library(checker STATIC src/checks.hpp src/scan.cpp src/scan.hpp src/model.hpp
  src/runtimes.cpp src/runtimes.hpp
  src/device.cpp src/apps.cpp src/protection.cpp src/wmi.cpp src/wmi.hpp src/system_library.hpp)
target_include_directories(checker PUBLIC src)
target_compile_features(checker PUBLIC cxx_std_20)
target_compile_options(checker PRIVATE /W4 /permissive-)
target_link_libraries(checker PUBLIC advapi32 ole32 oleaut32 wbemuuid)

add_library(dashboard STATIC src/ui.cpp src/ui.hpp src/art.cpp src/art.hpp src/guide.hpp)
target_link_libraries(dashboard PUBLIC imgui checker shell32)
target_compile_options(dashboard PRIVATE /W4 /permissive-)
option(SHADOWS_CHECKS_ONLY "Build just the security checker without runtime download links" OFF)
if(SHADOWS_CHECKS_ONLY)
  target_compile_definitions(dashboard PUBLIC SHADOWS_CHECKS_ONLY)
endif()

add_executable(ShadowsChecker WIN32 src/main.cpp src/app.rc src/app.manifest)
target_link_libraries(ShadowsChecker PRIVATE dashboard)
target_compile_options(ShadowsChecker PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
set_target_properties(ShadowsChecker PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:ShadowsChecker>")
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ShadowsChecker)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_preview EXCLUDE_FROM_ALL tests/preview.cpp)
  target_link_libraries(test_preview PRIVATE dashboard)
  add_executable(checker_tests tests/checker_tests.cpp)
  target_link_libraries(checker_tests PRIVATE dashboard)
  add_test(NAME checker_tests COMMAND checker_tests)
  add_executable(dashboard_tests tests/dashboard_tests.cpp)
  target_link_libraries(dashboard_tests PRIVATE dashboard)
  add_test(NAME dashboard_controls COMMAND dashboard_tests)
  add_executable(ui_interaction tests/ui_interaction.cpp)
  target_link_libraries(ui_interaction PRIVATE dashboard)
  add_test(NAME ui_interaction COMMAND ui_interaction)
  add_test(NAME local_providers COMMAND checker_tests --local)
  set_tests_properties(local_providers PROPERTIES TIMEOUT 35)
endif()
install(TARGETS ShadowsChecker RUNTIME DESTINATION .)
install(FILES LICENSE DESTINATION .)
install(FILES ${IMGUI}/LICENSE.txt DESTINATION . RENAME Dear-ImGui-LICENSE.txt)
