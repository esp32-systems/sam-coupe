# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      board.make
#       Purpose :   Build an application for the board, or the PC : source/shared/environment/board.make
#
# *******************************************************************************************
# *******************************************************************************************
#
#       (It is worked out from the last makefile read, so before the shared ones are.)
#
ROOTDIR := $(ROOTDIR)
#
#       (If source/shared is empty, it is fetched.)
#
ifeq ($(wildcard $(ROOTDIR)shared/environment/board.make),)
$(info $(shell git -C $(ROOTDIR).. submodule update --init source/shared 2>&1))
endif
include $(ROOTDIR)shared/environment/board.make
