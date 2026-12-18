# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Starts the application with Dawn twice, told where to keep the shaders it compiles: the
# first start leaves them there, and the second draws with what it finds, without an error.
# Then --clear-shader-cache deletes them.
#
#   cmake -DPROGRAM=<spacetime_fabric> -DDIRECTORY=<a folder for this alone> -P shader_cache.cmake
#
# Prints "as expected" if all of it holds, and stops with what did not otherwise.
file(REMOVE_RECURSE "${DIRECTORY}")
foreach(_start first second)
    execute_process(COMMAND "${PROGRAM}" --renderer dawn --frames 3 --shader-cache "${DIRECTORY}"
        RESULT_VARIABLE _status OUTPUT_VARIABLE _said ERROR_VARIABLE _said)
    if(NOT _status EQUAL 0 OR NOT _said MATCHES "Drew 3 frames[^\n]*, 0 GPU error" OR _said MATCHES "GPU error:")
        message(FATAL_ERROR "the ${_start} start ended with status ${_status}:\n${_said}")
    endif()
    file(GLOB _kept "${DIRECTORY}/*.shader")
    list(LENGTH _kept _count)
    if(_count EQUAL 0)
        message(FATAL_ERROR "the ${_start} start kept no compiled shaders in ${DIRECTORY}:\n${_said}")
    endif()
    file(GLOB _partial "${DIRECTORY}/*.partial")
    if(_partial)
        message(FATAL_ERROR "the ${_start} start left files half written: ${_partial}")
    endif()
    message(STATUS "after the ${_start} start: ${_count} compiled shaders kept")
endforeach()
execute_process(COMMAND "${PROGRAM}" --clear-shader-cache --shader-cache "${DIRECTORY}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _said ERROR_VARIABLE _said)
file(GLOB _kept "${DIRECTORY}/*.shader")
if(NOT _status EQUAL 0 OR NOT _said MATCHES "^Deleted ${_count} compiled shaders, [0-9.]+ [KM]B from " OR _kept)
    message(FATAL_ERROR "--clear-shader-cache ended with status ${_status}, left ${_kept}:\n${_said}")
endif()
file(REMOVE_RECURSE "${DIRECTORY}")
message(STATUS "as expected")
