# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   The runtime : an application, with the library, on the PC using SDL 3.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       The runtime replaces the library's low level parts (the hardware : common, display,
#       usb, sound output and storage) with its own, in source/, and uses the rest of the
#       library as it is. To add a part that is the same on both, add its include directory
#       and its sources below.
#
cmake_minimum_required(VERSION 3.13)
project(runtime C)

if (NOT CMAKE_BUILD_TYPE)                                                           # Optimised, unless asked otherwise
    set(CMAKE_BUILD_TYPE Release)                                                   # (-DCMAKE_BUILD_TYPE=Debug).
endif()

add_compile_definitions(RUNTIME)
add_compile_definitions(DEBUG)
#
#       The CPU debugger, as on the board, only if the application asks for it
#       (CPU_DEBUGGER = 1 in its Makefile). -debug starts it stopped.
#
option(CPU_DEBUGGER "Include the CPU debugger" OFF)
if (CPU_DEBUGGER)
    add_compile_definitions(CPU_DEBUGGER)
endif()
#
#       BACKSLASH=1 makes file names use \ instead of / (Windows). The makefiles pass it;
#       if not given, it is set from the platform.
#
if (NOT DEFINED BACKSLASH)
    if (WIN32)
        set(BACKSLASH 1)
    else()
        set(BACKSLASH 0)
    endif()
endif()
add_compile_definitions(BACKSLASH=${BACKSLASH})

add_compile_options(-Wall -Wno-unused-variable -Wno-unused-function -Werror -Wno-char-subscripts)
#
#       Include directories : the runtime's, and each part's.
#
include_directories(include)
set(LIBDIR ${ROOTDIR}/components)
#
#       The parts that all the emulators share are a submodule, source/shared. It is fetched if the
#       clone was made without it. Its systems directory has the display, USB and so on, and parts the
#       chips. One that is in components here as well is used from here.
#
set(SHARED_DIR ${ROOTDIR}/shared/systems)
set(PARTS_DIR ${SHARED_DIR}/../parts)
if (NOT EXISTS ${SHARED_DIR}/common)
    execute_process(COMMAND git submodule update --init source/shared WORKING_DIRECTORY ${ROOTDIR}/..)
    if (NOT EXISTS ${SHARED_DIR}/common)
        message(FATAL_ERROR "source/shared is empty : git submodule update --init")
    endif()
endif()

include_directories(${LIBDIR}/include)
foreach(part common display usb keyboard hid sound storage roms network z80 wd1793 sam control)
    if (EXISTS ${LIBDIR}/${part}/src)
        include_directories(${LIBDIR}/${part}/include)
    elseif (EXISTS ${SHARED_DIR}/${part})
        include_directories(${SHARED_DIR}/${part}/include)
    else()
        include_directories(${PARTS_DIR}/${part}/include)
    endif()
endforeach()

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)
#
#       The runtime, the application, and the parts of the library that are the same on both.
#
file(GLOB_RECURSE RUNTIME_SOURCES "source/*.c")
#
#       The command line is the shared one. An application has a start.h if it starts files in its own way.
#
set(ARGUMENTS_SOURCE ${ROOTDIR}/shared/systems/common/runtime/arguments.c)
list(APPEND RUNTIME_SOURCES ${ARGUMENTS_SOURCE})
if (EXISTS ${APPDIR}/start.h)
    set_source_files_properties(${ARGUMENTS_SOURCE} PROPERTIES COMPILE_DEFINITIONS "START_FILE=\"${APPDIR}/start.h\"")
endif()
file(GLOB APP_TOP_SOURCES "${APPDIR}/*.[csS]")
file(GLOB_RECURSE APP_SOURCES "${APPDIR}/app/*.[csS]")
include_directories(${APPDIR}/include)
include_directories(${LIBDIR}/z80/debugger)
#
#       An application that needs more than its own directory (as its CMakeLists.txt does on
#       the board) has a runtime.cmake, which adds them to APP_SOURCES and include_directories.
#       LIBDIR is the library.
#
if (EXISTS ${APPDIR}/runtime.cmake)
    include(${APPDIR}/runtime.cmake)
endif()
#
#       --help : the runtime's options, then the application's, from help.txt in its directory
#       (if it has one), made into apphelp.h. Changing help.txt runs CMake again.
#
get_filename_component(APP_NAME ${APPDIR} NAME)
set(APP_HELP "")
if (EXISTS ${APPDIR}/help.txt)
    file(READ ${APPDIR}/help.txt APP_HELP)
    string(REPLACE "\\" "\\\\" APP_HELP "${APP_HELP}")
    string(REPLACE "\"" "\\\"" APP_HELP "${APP_HELP}")
    string(REPLACE "\n" "\\n\"\n    \"" APP_HELP "${APP_HELP}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${APPDIR}/help.txt)
endif()
file(WRITE ${CMAKE_BINARY_DIR}/apphelp.h.new "static const char APP_NAME[] = \"${APP_NAME}\";\nstatic const char APP_HELP[] =\n    \"${APP_HELP}\";\n")
configure_file(${CMAKE_BINARY_DIR}/apphelp.h.new ${CMAKE_BINARY_DIR}/generated/apphelp.h COPYONLY)
include_directories(${CMAKE_BINARY_DIR}/generated)

file(GLOB_RECURSE SHARED_LIB
    "${SHARED_DIR}/common/src/font.c"
    "${SHARED_DIR}/keyboard/src/*.c"
    "${SHARED_DIR}/hid/src/*.c"
    "${SHARED_DIR}/roms/src/*.c"
    "${PARTS_DIR}/wd1793/src/*.c"
    "${LIBDIR}/sam/src/*.c"
    "${LIBDIR}/control/src/*.c"
    "${PARTS_DIR}/z80/src/*.c"
    "${SHARED_DIR}/network/src/network.c")
if (CPU_DEBUGGER)
    file(GLOB debugger_sources "${LIBDIR}/z80/debugger/*.c")
    list(APPEND SHARED_LIB ${debugger_sources})
endif()
list(APPEND SHARED_LIB
    ${SHARED_DIR}/display/src/draw.c
    ${SHARED_DIR}/sound/src/beep.c
    ${SHARED_DIR}/sound/src/sample.c
    ${SHARED_DIR}/storage/src/fileio/changedir.c)

#
#       The library parts are a static library, as they are on the board : an application
#       gets only the parts it uses (the tests have no machine).
#
add_library(shared STATIC ${SHARED_LIB})
#
#       commit.h (BUILD_COMMIT, the git commit), written at every build : see commit.cmake.
#
set(COMMIT_HEADER ${CMAKE_BINARY_DIR}/generated/commit.h)
set(COMMIT_COMMAND ${CMAKE_COMMAND} -DSOURCE=${ROOTDIR}/.. -DOUTPUT=${COMMIT_HEADER}
                   -P ${ROOTDIR}/environment/commit.cmake)
execute_process(COMMAND ${COMMIT_COMMAND})
add_custom_target(build_commit ALL COMMAND ${COMMIT_COMMAND} BYPRODUCTS ${COMMIT_HEADER})
add_dependencies(shared build_commit)
target_link_libraries(shared PRIVATE SDL3::SDL3)
add_executable(runtime ${APP_TOP_SOURCES} ${APP_SOURCES} ${RUNTIME_SOURCES})
target_link_libraries(runtime PRIVATE shared SDL3::SDL3 m)
#
#       http:// and https:// need libcurl. Without it the rest still works.
#
find_package(CURL)
if (CURL_FOUND)
    target_compile_definitions(runtime PRIVATE HAVE_CURL)
    target_link_libraries(runtime PRIVATE CURL::libcurl)
else()
    message(STATUS "libcurl isn't here, so http:// and https:// won't work")
endif()
if (WIN32)
    target_link_libraries(runtime PRIVATE ws2_32)                                   # -control's TCP port
endif()
