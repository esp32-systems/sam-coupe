# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      commit.cmake
#       Purpose :   Writes commit.h : the git commit the build is from
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Run at every build (cmake -DSOURCE=<repository> -DOUTPUT=<commit.h> -P commit.cmake)
#       by the board's and the PC's builds. commit.h is only rewritten when the commit
#       changes, so only what includes it is compiled again. It defines BUILD_COMMIT : the
#       commit's 7 character id, or "unknown" if git can't say.
#
# *******************************************************************************************

execute_process(COMMAND git rev-parse --short=7 HEAD
                WORKING_DIRECTORY ${SOURCE} OUTPUT_VARIABLE COMMIT
                RESULT_VARIABLE RESULT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if (NOT RESULT EQUAL 0 OR COMMIT STREQUAL "")
    set(COMMIT "unknown")
endif()

file(WRITE ${OUTPUT}.new "#define BUILD_COMMIT \"${COMMIT}\"\n")
configure_file(${OUTPUT}.new ${OUTPUT} COPYONLY)
file(REMOVE ${OUTPUT}.new)
