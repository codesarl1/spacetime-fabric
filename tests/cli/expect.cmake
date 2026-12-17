# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Runs a program and holds what comes of it against what is expected.
#
#   cmake -DPROGRAM=<path> "-DARGUMENTS=<a|b|c>" [-DSTATUS=<n>] [-DOUTPUT=<regex>] [-DERRORS=<regex>]
#         [-DNOT_OUTPUT=<regex>] [-DLINES=<n>] [-DINPUT=<file>] -P expect.cmake
#
# STATUS is 0 unless given. OUTPUT is looked for in what the program prints, ERRORS in what it
# says on the error output; NOT_OUTPUT must not be in what it prints; LINES is how many lines
# it prints. INPUT is a file the program reads as its standard input. Prints "as expected"
# if all of it holds, and stops with what did not otherwise.
if(NOT DEFINED STATUS)
    set(STATUS 0)
endif()
string(REPLACE "|" ";" _arguments "${ARGUMENTS}")
set(_input "")
if(DEFINED INPUT)
    set(_input INPUT_FILE "${INPUT}")
endif()
execute_process(
    COMMAND "${PROGRAM}" ${_arguments}
    ${_input}
    RESULT_VARIABLE _status
    OUTPUT_VARIABLE _output
    ERROR_VARIABLE _errors)

set(_wrong "")
if(NOT _status STREQUAL STATUS)
    string(APPEND _wrong "  ended with status ${_status}, not ${STATUS}\n")
endif()
if(DEFINED OUTPUT AND NOT _output MATCHES "${OUTPUT}")
    string(APPEND _wrong "  did not print: ${OUTPUT}\n")
endif()
if(DEFINED NOT_OUTPUT AND _output MATCHES "${NOT_OUTPUT}")
    string(APPEND _wrong "  printed what it should not: ${NOT_OUTPUT}\n")
endif()
if(DEFINED ERRORS AND NOT _errors MATCHES "${ERRORS}")
    string(APPEND _wrong "  did not say: ${ERRORS}\n")
endif()
if(DEFINED LINES)
    string(REGEX MATCHALL "\n" _ends "${_output}")
    list(LENGTH _ends _lines)
    if(NOT _lines EQUAL LINES)
        string(APPEND _wrong "  printed ${_lines} lines, not ${LINES}\n")
    endif()
endif()

if(_wrong)
    message(FATAL_ERROR "${PROGRAM} ${ARGUMENTS}\n${_wrong}--- printed:\n${_output}--- said:\n${_errors}")
endif()
message(STATUS "as expected")
