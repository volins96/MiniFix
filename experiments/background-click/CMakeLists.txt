cmake_minimum_required(VERSION 3.20)
project(MiniFixBackgroundClickTrial LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 WINVER=0x0A00)

if(MSVC)
  add_compile_options(/W4 /utf-8 /permissive-)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra -Os -ffunction-sections -fdata-sections)
  add_link_options(-static -s -municode -Wl,--gc-sections)
endif()

add_executable(MiniFix-ArkaPlanDenemesi WIN32 main.cpp trial.rc)
target_link_libraries(MiniFix-ArkaPlanDenemesi PRIVATE user32 dwmapi)
if(MSVC)
  target_link_options(MiniFix-ArkaPlanDenemesi PRIVATE /MANIFEST:NO)
endif()

# Runs the program against two windows of its own.
add_executable(trial_test trial_test.cpp)
target_link_libraries(trial_test PRIVATE user32 gdi32)
