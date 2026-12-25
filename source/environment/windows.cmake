# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      windows.cmake
#       Purpose :   Build the PC version for Windows, on Linux ("make windows").
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It needs Ubuntu's gcc-mingw-w64-x86-64. SDL3's own build for it is downloaded into build/, once.
#
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc-posix)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
#
#       One program and SDL3.dll, with nothing else needed.
#
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")

set(SDL_VERSION 3.4.22)
set(SDL_SHA256 ae41d22d9ce52214e9d691415caaa1205d9e3eedd0a903a87b0202dba73975c0)
get_filename_component(BUILD_TOP "${CMAKE_CURRENT_LIST_DIR}/../../build" ABSOLUTE)
set(SDL_WINDOWS "${BUILD_TOP}/SDL3-${SDL_VERSION}/x86_64-w64-mingw32")
if (NOT EXISTS "${SDL_WINDOWS}")
    set(archive "${BUILD_TOP}/SDL3-devel-${SDL_VERSION}-mingw.tar.gz")
    file(DOWNLOAD https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL3-devel-${SDL_VERSION}-mingw.tar.gz
         "${archive}" EXPECTED_HASH SHA256=${SDL_SHA256})
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${BUILD_TOP}")
endif()
set(CMAKE_FIND_ROOT_PATH "${SDL_WINDOWS}" /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
