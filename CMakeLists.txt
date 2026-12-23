cmake_minimum_required(VERSION 3.21)

project(MiniCarRacingDecomp VERSION 0.4.0 LANGUAGES C CXX)

option(MCR_BUILD_TESTS "Build verification tests" ON)
option(MCR_BUILD_VIEWER "Build the SDL3/OpenGL native vehicle viewer" ON)
option(MCR_BUILD_LAUNCHER "Build the desktop launcher (needs the viewer's SDL3, and libcurl)" ON)
option(MCR_ENABLE_GAMEPAD_DIAG "Compile opt-in gamepad diagnostic JSONL tracing (off in releases)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The shared simulation must round every operation separately on every
# target: Clang (Android NDK) contracts a*b+c into FMA by default.
# -fno-math-errno lets square roots compile to the exact instruction
# instead of a library call (see deterministic_math.hpp).
if(NOT MSVC)
  add_compile_options(-ffp-contract=off -fno-math-errno)
endif()

# Keep targets and test working directories at the build root. CLI tools,
# local captures and CI all use build/<preset>/<executable>.
function(mcr_enable_warnings)
  foreach(target IN LISTS ARGN)
    if(MSVC)
      target_compile_options(${target} PRIVATE /W4)
    else()
      target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
  endforeach()
endfunction()

include(cmake/Portable.cmake)
include(cmake/Tools.cmake)

add_executable(mini-car-racing src/app/main.cpp)
target_link_libraries(mini-car-racing PRIVATE mcr_core mcr_original_resources mcr_vehicle_simulation)
if(WIN32)
  # Player build: no console window. main() reattaches to a parent console.
  set_target_properties(mini-car-racing PROPERTIES WIN32_EXECUTABLE ON)
  target_link_libraries(mini-car-racing PRIVATE shell32)
endif()
if(MCR_BUILD_VIEWER)
  include(cmake/Native.cmake)
else()
  target_compile_definitions(mini-car-racing PRIVATE MCR_HAS_NATIVE_FRONTEND=0)
endif()

include(cmake/Launcher.cmake)

if(MCR_BUILD_TESTS)
  include(CTest)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    # Test programs check with assert(). Keep it active in optimized builds
    # so a Release (shipping) configuration is tested, not compiled away.
    # Libraries defined above keep the configuration's NDEBUG.
    if(NOT MSVC)
      add_compile_options("$<$<NOT:$<CONFIG:Debug>>:-UNDEBUG>")
    endif()
    include(cmake/Tests.cmake)
    # Python harness checks are host tools; a cross build registers only
    # tests that execute its own binaries (through the emulator).
    if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
      include(cmake/AssetTests.cmake)
      include(cmake/PythonTests.cmake)
    endif()
  endif()
endif()

# MinGW's libstdc++ decodes narrow strings as UTF-8, but Windows passes
# argv and narrow file names in the ANSI code page, so a non-ASCII path
# argument fails to convert. This manifest switches the process code page
# to UTF-8 (Windows 10 1903 and later) in every executable.
if(MINGW)
  enable_language(RC)
  file(WRITE "${CMAKE_BINARY_DIR}/mcr_utf8_manifest.rc"
       "1 24 \"${CMAKE_SOURCE_DIR}/packaging/windows/utf8.manifest\"\n")
  # What players open also carries the icon.
  file(WRITE "${CMAKE_BINARY_DIR}/mcr_icon.rc"
       "1 ICON \"${CMAKE_SOURCE_DIR}/packaging/icon/mini-car-racing.ico\"\n")
  foreach(mcr_target mini-car-racing mini-car-racing-launcher mini-car-racing-start)
    if(TARGET ${mcr_target})
      target_sources(${mcr_target} PRIVATE "${CMAKE_BINARY_DIR}/mcr_icon.rc")
    endif()
  endforeach()
  get_property(mcr_targets DIRECTORY "${CMAKE_SOURCE_DIR}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(mcr_target IN LISTS mcr_targets)
    get_target_property(mcr_type ${mcr_target} TYPE)
    if(mcr_type STREQUAL "EXECUTABLE")
      target_sources(${mcr_target} PRIVATE "${CMAKE_BINARY_DIR}/mcr_utf8_manifest.rc")
    endif()
  endforeach()
endif()
