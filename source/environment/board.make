# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      board.make
#       Purpose :   Build, upload and monitor an application on the ESP32-P4-PC (PlatformIO)
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Every application is built by the one PlatformIO project in environment/board,
#       which takes the application's directory as its source (its CMakeLists.txt is the
#       ESP-IDF main component) and the library as an extra component. The build goes in
#       the application's build/board directory.
#
#       make compile        compile the application for the board
#       make upload         compile it and write it to the board (over the USB-C port)
#       make serial         show the board's log
#       make all            compile, upload and show the log
#       make clean          remove the build directory
#
#       (the board's hardware settings are in board/sdkconfig.defaults)
#
#       PlatformIO only reconfigures (reruns CMake) when the project's or the application's
#       CMakeLists.txt changes. "prepare" makes it reconfigure as well when the library's
#       list of files, CMakeLists.txt or idf_component.yml are not as they were (a change
#       to a source file doesn't need it), or the application's CPU_DEBUGGER setting has changed, by removing the CMake
#       cache ; and it makes ESP-IDF read sdkconfig.defaults
#       again, when that has changed, by removing the sdkconfig made from it (sdkconfig.p4).
#
BOARDBUILD = $(CURDIR)/build/board
SDKCONFIG = $(BUILDENVDIR)board/sdkconfig.p4
#       An application with CPU_DEBUGGER = 1 in its Makefile has the CPU debugger : the
#       library's CMakeLists.txt reads it from the environment.
#
DEBUGGERSETTING = $(if $(filter 1,$(CPU_DEBUGGER)),ON,OFF)
LIBRARYSTATE = $(DEBUGGERSETTING) $(shell cd $(ROOTDIR)components ; (find . -name '*.[csS]' -o -name CMakeLists.txt -o -name idf_component.yml | sort ; cat CMakeLists.txt idf_component.yml) | md5sum)

PIOENV = APPNAME=$(APPNAME) CPU_DEBUGGER=$(DEBUGGERSETTING) PLATFORMIO_SRC_DIR=$(CURDIR) PLATFORMIO_BUILD_DIR=$(BOARDBUILD)
PIOPROJECT = -d $(BUILDENVDIR)board

prepare:
	mkdir -p $(BOARDBUILD)
	if [ "$$(cat $(BOARDBUILD)/library.state 2>/dev/null)" != "$(LIBRARYSTATE)" ]; then rm -f $(BOARDBUILD)/p4/CMakeCache.txt ; fi
	echo "$(LIBRARYSTATE)" >$(BOARDBUILD)/library.state
	if [ $(BUILDENVDIR)board/sdkconfig.defaults -nt $(SDKCONFIG) ]; then rm -f $(SDKCONFIG) ; fi

compile: prepare
	$(PIOENV) $(PIO) run $(PIOPROJECT)

upload: prepare
	$(PIOENV) $(PIO) run $(PIOPROJECT) -t upload --upload-port $(SERIAL_PORT)

serial:
	picocom -b $(SERIAL_BAUD_RATE) $(SERIAL_PORT)

clean:
	rm -rf build

all: upload serial

.PHONY: prepare compile upload serial clean all

include $(BUILDENVDIR)emulator.make
