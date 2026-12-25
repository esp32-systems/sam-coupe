# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Top level makefile : builds or cleans every application and test
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#		make / make build 	compile every app for the board
#		make clean 			remove every app's build directory
#		make list 			show the apps that will be processed
#		make emulators		build every app for the PC (SDL3), into build/<app>
#
# *******************************************************************************************

APPS := $(patsubst %/Makefile,%,$(wildcard source/sam/Makefile) $(wildcard source/tests/*/Makefile))

.PHONY: build compile clean list emulators

build compile clean:
	@for app in $(APPS); do \
		echo "==== $$app : $@ ====" ; \
		$(MAKE) -C $$app $(if $(filter build,$@),compile,$@) || exit 1; \
	done

emulators:
	@for app in $(APPS); do \
		echo "==== $$app : emulator ====" ; \
		$(MAKE) -C $$app emulator || exit 1; \
	done

list:
	@for app in $(APPS); do echo $$app; done
