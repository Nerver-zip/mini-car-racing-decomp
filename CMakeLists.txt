cmake_minimum_required(VERSION 3.21)

project(MiniCarRacingDecomp VERSION 0.1.0 LANGUAGES CXX)

option(MCR_BUILD_TESTS "Build verification tests" ON)
option(MCR_BUILD_VIEWER "Build the SDL3/OpenGL native vehicle viewer" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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
target_link_libraries(mini-car-racing PRIVATE mcr_core)
if(MCR_BUILD_VIEWER)
  include(cmake/Native.cmake)
else()
  target_compile_definitions(mini-car-racing PRIVATE MCR_HAS_NATIVE_FRONTEND=0)
endif()

if(MCR_BUILD_TESTS)
  include(CTest)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    include(cmake/Tests.cmake)
    if(Python3_Interpreter_FOUND)
      include(cmake/AssetTests.cmake)
      include(cmake/PythonTests.cmake)
    endif()
  endif()
endif()
