# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Has the application, driven through a pipe and told where its preferences are kept, change
# how it runs by command, and holds it to leaving the file of preferences as it was: what a
# program asks for is for that run, and only what a person chooses is remembered.
#
#   cmake -DPROGRAM=<spacetime_fabric> -DRENDERER=<name> -DDIRECTORY=<where to write> -P serve_preferences.cmake
#
# Prints "as expected" if all of it holds, and stops with what did not otherwise.
file(MAKE_DIRECTORY "${DIRECTORY}")
set(_input "${DIRECTORY}/served_${RENDERER}_preferences.jsonl")
file(WRITE "${_input}"
"{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"preferences_set\",\"params\":{\"shader_arithmetic\":\"fast\"}}
{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"picture_describe\"}
{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"preferences_get\"}
")

# Once with no file there (none is made), and once with a file a person's choices are in
# (it stays as it is, to the byte).
set(_absent "${DIRECTORY}/served_${RENDERER}_no_preferences.ini")
set(_kept "${DIRECTORY}/served_${RENDERER}_preferences.ini")
set(_chosen "# Chosen by a person.\nshader-arithmetic = geometry\n")
file(REMOVE "${_absent}")
file(WRITE "${_kept}" "${_chosen}")

set(_wrong "")
foreach(_file IN ITEMS "${_absent}" "${_kept}")
    execute_process(
        COMMAND "${PROGRAM}" --renderer "${RENDERER}" --serve --paused --no-vsync --frames 100000 --preferences "${_file}"
        INPUT_FILE "${_input}"
        RESULT_VARIABLE _status
        OUTPUT_VARIABLE _output
        ERROR_VARIABLE _errors)
    if(NOT _status STREQUAL "0")
        string(APPEND _wrong "  with ${_file}: ended with status ${_status}\n")
    endif()
    if(NOT _errors MATCHES "Drew [0-9]+ frames[^\n]*, 0 GPU error")
        string(APPEND _wrong "  with ${_file}: did not end saying it drew without a GPU error\n")
    endif()
    # What was asked for is in use by the time the program is asked again ...
    if(NOT _output MATCHES "\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"in_use\":{[^\n]*\"shader_arithmetic\":\"fast\",")
        string(APPEND _wrong "  with ${_file}: what was asked for is not in use\n--- printed:\n${_output}--- said:\n${_errors}")
    endif()
    if(NOT _errors MATCHES "GPU: [^\n]*\\(${RENDERER}, (fast shader arithmetic|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n")
        string(APPEND _wrong "  with ${_file}: did not say that it draws with fast shader arithmetic\n")
    endif()
endforeach()

# ... and the files are as they were.
if(EXISTS "${_absent}")
    file(READ "${_absent}" _made)
    string(APPEND _wrong "  a file of preferences was written for what a program asked for: ${_made}\n")
endif()
file(READ "${_kept}" _after)
if(NOT _after STREQUAL _chosen)
    string(APPEND _wrong "  the file of preferences was changed by what a program asked for: ${_after}\n")
endif()

if(_wrong)
    message(FATAL_ERROR "spacetime_fabric --serve --preferences (${RENDERER}):\n${_wrong}")
endif()
message(STATUS "as expected")
