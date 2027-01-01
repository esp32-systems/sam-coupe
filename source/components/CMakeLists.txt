# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   The library, as one ESP-IDF component ("components", its directory)
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Every part in LIBRARY_PARTS has an include directory (its interface) and a src
#       directory, every .c, .s or .S file of which (at any depth) is built. An application
#       requires the component ("REQUIRES components") and includes samcoupe.h.
#
# *******************************************************************************************

#
#       The parts that all the emulators share are a submodule, source/shared. It is fetched if the
#       clone was made without it. Its systems directory has the display, USB and so on, and parts the
#       chips. One that is in components here as well is used from here.
#
set(SHARED_DIR ${CMAKE_CURRENT_LIST_DIR}/../shared/systems)
set(PARTS_DIR ${SHARED_DIR}/../parts)
if (NOT EXISTS ${SHARED_DIR}/common)
    execute_process(COMMAND git submodule update --init source/shared WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/../..)
    if (NOT EXISTS ${SHARED_DIR}/common)
        message(FATAL_ERROR "source/shared is empty : git submodule update --init")
    endif()
endif()

set(LIBRARY_PARTS common display usb keyboard hid sound storage roms network z80 wd1793 sam control)

set(LIBRARY_SOURCES "")
set(LIBRARY_INCLUDES include)
foreach(part ${LIBRARY_PARTS})
    set(part_dir ${CMAKE_CURRENT_LIST_DIR}/${part})
    if (NOT EXISTS ${part_dir}/src)
        set(part_dir ${SHARED_DIR}/${part})
    endif()
    if (NOT EXISTS ${part_dir})
        set(part_dir ${PARTS_DIR}/${part})
    endif()
    file(GLOB_RECURSE part_sources ${part_dir}/src/*.c ${part_dir}/src/*.[sS])
    list(APPEND LIBRARY_SOURCES ${part_sources})
    list(APPEND LIBRARY_INCLUDES ${part_dir}/include)
endforeach()

#
#       The CPU debugger (Scroll Lock), only in applications that ask for it : CPU_DEBUGGER = 1 in the
#       application's Makefile, which board.make passes in the environment.
#
set(CPU_DEBUGGER "$ENV{CPU_DEBUGGER}")
if (CPU_DEBUGGER STREQUAL "ON")
    file(GLOB debugger_sources ${CMAKE_CURRENT_LIST_DIR}/z80/debugger/*.c)
    list(APPEND LIBRARY_SOURCES ${debugger_sources})
endif()
list(APPEND LIBRARY_INCLUDES z80/debugger)

#
#       TinyUSB (the USB host : ESP-IDF's own cannot reach low speed devices through the
#       board's hub) is downloaded once, into <repository>/build/tinyusb-<version>, and its
#       host sources are built as part of the library. usb/include/tusb_config.h sets it up.
#
set(TINYUSB_VERSION 32aa284d645c0ec6645e3f3f4d79d47fbe5e1e45)
include(${CMAKE_CURRENT_LIST_DIR}/../environment/download.cmake)
sam_download(TINYUSB_DIR tinyusb https://github.com/hathach/tinyusb.git ${TINYUSB_VERSION})
set(TINYUSB_SRC ${TINYUSB_DIR}/src)
list(APPEND LIBRARY_SOURCES
    ${TINYUSB_SRC}/tusb.c
    ${TINYUSB_SRC}/common/tusb_fifo.c
    ${TINYUSB_SRC}/host/usbh.c
    ${TINYUSB_SRC}/host/hub.c
    ${TINYUSB_SRC}/class/hid/hid_host.c
    ${TINYUSB_SRC}/class/msc/msc_host.c
    ${TINYUSB_SRC}/portable/synopsys/dwc2/hcd_dwc2.c
    ${TINYUSB_SRC}/portable/synopsys/dwc2/dwc2_common.c
)
list(APPEND LIBRARY_INCLUDES ${TINYUSB_SRC})

idf_component_register(
    SRCS ${LIBRARY_SOURCES}
    INCLUDE_DIRS ${LIBRARY_INCLUDES}
    LDFRAGMENTS linker.lf                                                           # (See there : the CPU clock switch.)
    REQUIRES pthread lwip esp_eth esp_netif esp_event esp_http_client mbedtls esp_timer esp_driver_usb_serial_jtag esp_driver_i2c esp_driver_gpio esp_lcd esp_hw_support esp_mm heap usb esp_driver_i2s esp_driver_gptimer esp_codec_dev fatfs sdmmc esp_driver_sdmmc esp_driver_ppa
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC DEBUG)
if (CPU_DEBUGGER STREQUAL "ON")
    target_compile_definitions(${COMPONENT_LIB} PUBLIC CPU_DEBUGGER)
endif()
#
#       commit.h (BUILD_COMMIT, the git commit), written at every build : see commit.cmake.
#
set(COMMIT_HEADER ${CMAKE_BINARY_DIR}/generated/commit.h)
set(COMMIT_COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_LIST_DIR}/../..
                   -DOUTPUT=${COMMIT_HEADER} -P ${CMAKE_CURRENT_LIST_DIR}/../environment/commit.cmake)
execute_process(COMMAND ${COMMIT_COMMAND})
add_custom_target(build_commit ALL COMMAND ${COMMIT_COMMAND} BYPRODUCTS ${COMMIT_HEADER})
add_dependencies(${COMPONENT_LIB} build_commit)
target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_BINARY_DIR}/generated)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wno-unused-variable -Wno-unused-function -Wno-char-subscripts)
#
#       Display lines in each waiting row : fewer than the usual 8 take less internal RAM.
#
target_compile_definitions(${COMPONENT_LIB} PRIVATE ROW_LINES=3)
