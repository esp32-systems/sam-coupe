# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      download.cmake
#       Purpose :   Download a git repository once, into <repository>/build, for sharing.
#
# *******************************************************************************************
# *******************************************************************************************

include_guard(GLOBAL)

get_filename_component(SAM_DOWNLOAD_DIR "${CMAKE_CURRENT_LIST_DIR}/../../build" ABSOLUTE)

#
#       sam_download(<variable> <name> <url> <ref> [SUBMODULES <path>...])
#
#       Downloads <url> at <ref> (a tag, branch or commit) into
#       <repository>/build/<name>-<ref>, unless it is already there, and sets <variable>
#       to that directory. Only the listed submodules are fetched.
#
#       It downloads into a temporary directory, renamed when complete, so an interrupted
#       download is never mistaken for a finished one.
#
function(sam_download variable name url ref)
    cmake_parse_arguments(ARG "" "" "SUBMODULES" ${ARGN})
    set(dir "${SAM_DOWNLOAD_DIR}/${name}-${ref}")

    if (NOT EXISTS "${dir}/.download-complete")
        find_package(Git REQUIRED)
        message(STATUS "Downloading ${name} ${ref} to ${dir}")
        set(tmp "${dir}.download")
        file(REMOVE_RECURSE "${tmp}" "${dir}")
        file(MAKE_DIRECTORY "${tmp}")
        #
        #       init + fetch works for commits as well as tags and branches.
        #
        set(steps
            "init -q"
            "remote add origin ${url}"
            "fetch -q --depth 1 origin ${ref}"
            "-c advice.detachedHead=false checkout -q FETCH_HEAD")
        if (ARG_SUBMODULES)
            list(JOIN ARG_SUBMODULES " " submodules)
            list(APPEND steps "submodule update -q --init --depth 1 ${submodules}")
        endif()
        foreach(step ${steps})
            separate_arguments(args UNIX_COMMAND "${step}")
            execute_process(COMMAND ${GIT_EXECUTABLE} ${args}
                            WORKING_DIRECTORY "${tmp}" RESULT_VARIABLE result)
            if (NOT result EQUAL 0)
                message(FATAL_ERROR "Downloading ${name} ${ref} failed at: git ${step}")
            endif()
        endforeach()
        file(TOUCH "${tmp}/.download-complete")
        file(RENAME "${tmp}" "${dir}")
    endif()

    set(${variable} "${dir}" PARENT_SCOPE)
endfunction()
