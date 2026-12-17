# MCR-18: the shared simulation must not call C library functions whose
# results differ between runtimes (glibc versions, MinGW-w64, bionic).
# Exact operations (fmod, remainder, nearbyint, floor, ...) are allowed.
# combat_cues.cpp.o only converts DirectSound attenuation to audio gain
# (original_volume.hpp: log2, pow); it never feeds simulation state.
# ALLOWED lists names a target may import (AArch64: sqrtl, see Tests.cmake).
# Usage: cmake -DNM=<nm> -DLIBRARY=<archive> [-DALLOWED=a;b] -P CheckSimulationImports.cmake
# Script mode sets no policies: without this, CMake 3.x reads IN_LIST
# below as an unknown argument (CMake 4 defaults it to NEW).
cmake_policy(VERSION 3.21)
set(exempt_objects combat_cues.cpp.o combat_cues.cpp.obj)
execute_process(COMMAND "${NM}" -A -u "${LIBRARY}" OUTPUT_VARIABLE symbols
                RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "nm failed on ${LIBRARY}")
endif()
set(denied sin cos tan asin acos atan atan2 sinh cosh tanh exp exp2 expm1 log
    log2 log10 log1p pow hypot sqrt cbrt erf erfc lgamma tgamma sincos)
set(found "")
string(REPLACE "\n" ";" lines "${symbols}")
foreach(line IN LISTS lines)
  set(skip FALSE)
  foreach(object IN LISTS exempt_objects)
    if(line MATCHES ":${object}:")
      set(skip TRUE)
    endif()
  endforeach()
  if(skip)
    continue()
  endif()
  string(REGEX REPLACE "^.*[ \t]U[ \t]+" "" name "${line}")
  string(REGEX REPLACE "^_+" "" name "${name}")
  string(REGEX REPLACE "@.*$" "" name "${name}")
  foreach(base IN LISTS denied)
    if(name MATCHES "^(__imp_)?_?${base}[fl]?$" AND NOT name IN_LIST ALLOWED)
      list(APPEND found "${name}")
    endif()
  endforeach()
endforeach()
list(REMOVE_DUPLICATES found)
if(found)
  message(FATAL_ERROR "simulation calls runtime math functions: ${found}")
endif()
message(STATUS "no runtime math imports in ${LIBRARY}")
