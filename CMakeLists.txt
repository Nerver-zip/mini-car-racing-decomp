cmake_minimum_required(VERSION 3.21)

project(MiniCarRacingDecomp VERSION 0.1.0 LANGUAGES CXX)

option(MCR_BUILD_TESTS "Build verification tests" ON)
option(MCR_ENABLE_SDL3 "Enable SDL3 platform adapter (future milestone)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mcr_core STATIC src/core/version.cpp)
target_include_directories(mcr_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(mcr_core PUBLIC cxx_std_20)

if(MSVC)
  target_compile_options(mcr_core PRIVATE /W4)
else()
  target_compile_options(mcr_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(mini-car-racing src/app/main.cpp)
target_link_libraries(mini-car-racing PRIVATE mcr_core)

if(MCR_ENABLE_SDL3)
  message(FATAL_ERROR "SDL3 adapter is intentionally not implemented yet; complete the graphics/API audit first")
endif()

if(MCR_BUILD_TESTS)
  include(CTest)
  if(BUILD_TESTING)
    add_executable(mcr_core_tests tests/version_test.cpp)
    target_link_libraries(mcr_core_tests PRIVATE mcr_core)
    add_test(NAME core-version COMMAND mcr_core_tests)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
      add_test(NAME inventory-tool
        COMMAND "${Python3_EXECUTABLE}" -m unittest discover
                -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p "test_inventory.py")
    endif()
  endif()
endif()

