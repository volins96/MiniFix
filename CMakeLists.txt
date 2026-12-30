cmake_minimum_required(VERSION 3.20)
project(MiniFix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# One file without extra DLLs.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  add_compile_options(/W4 /utf-8 /permissive- /GL)
  add_link_options(/LTCG /OPT:REF /OPT:ICF)
else()
  add_compile_options(-Wall -Wextra -Os -ffunction-sections -fdata-sections)
  add_link_options(-Wl,--gc-sections)
endif()

enable_testing()

# Settings, texts and calculations. Builds on every system.
add_library(minifix_core STATIC src/core/field.cpp src/core/i18n.cpp src/core/json.cpp src/core/model.cpp)
add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE minifix_core)
add_test(NAME core COMMAND core_tests)

if(WIN32)
  enable_language(RC)
  add_compile_definitions(UNICODE _UNICODE _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A00000C)
  if(MINGW)
    add_link_options(-static -s)
  endif()

  # Shortcuts, tools and Windows access, without the interface.
  add_library(minifix_engine STATIC
    src/engine.cpp
    src/platform/clipboard.cpp src/platform/devices.cpp src/platform/input_listener.cpp src/platform/keys.cpp src/platform/output.cpp
    src/platform/sound.cpp src/platform/system.cpp src/platform/win.cpp src/platform/window_input.cpp src/platform/windows_list.cpp
    src/tools/anti_afk.cpp src/tools/background_macro.cpp src/tools/keyboard_macro.cpp src/tools/mouse_macro.cpp src/tools/runner.cpp)
  target_link_libraries(minifix_engine PUBLIC minifix_core
    user32 gdi32 advapi32 shell32 ole32 dwmapi winhttp cfgmgr32 hid winmm mfuuid)

  add_executable(MiniFix WIN32 src/main.cpp src/ui/app.cpp src/ui/gfx.cpp src/ui/pages.cpp src/ui/ui.cpp src/minifix.rc)
  target_link_libraries(MiniFix PRIVATE minifix_engine d2d1 dwrite comdlg32)
  if(MINGW)
    target_link_options(MiniFix PRIVATE -municode)
  else()
    target_link_options(MiniFix PRIVATE /MANIFEST:NO)
  endif()

  # input_tests sends real input to windows of its own, ui_tour to MiniFix.exe.
  foreach(name input_tests sound_tests ui_tour)
    add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE minifix_engine)
    if(MINGW)
      target_link_options(${name} PRIVATE -municode)
    endif()
  endforeach()
endif()
