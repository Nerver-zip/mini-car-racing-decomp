# Cross-compile for Windows x86-64 with the MinGW-w64 POSIX-thread GCC.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(MCR_MINGW_PREFIX x86_64-w64-mingw32)
set(CMAKE_C_COMPILER ${MCR_MINGW_PREFIX}-gcc-posix)
set(CMAKE_CXX_COMPILER ${MCR_MINGW_PREFIX}-g++-posix)
set(CMAKE_RC_COMPILER ${MCR_MINGW_PREFIX}-windres)
set(CMAKE_FIND_ROOT_PATH /usr/${MCR_MINGW_PREFIX})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
# Ship one executable plus SDL3.dll: link the GCC, C++ and winpthread
# runtimes statically. Windows system DLLs remain dynamic imports.
# Leave the PE header time stamp at zero so that a rebuild of the same
# commit produces the same bytes.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -Wl,--no-insert-timestamp")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-Wl,--no-insert-timestamp")
