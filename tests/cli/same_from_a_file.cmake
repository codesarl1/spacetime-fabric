# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# A built-in scenario written as text, kept in a file and run from there, moves as the
# built-in one does: to the last digit printed.
#
#   cmake -DPROGRAM=<path> -DKEY=<scenario> -DDIRECTORY=<where to keep the file> -P same_from_a_file.cmake
execute_process(COMMAND "${PROGRAM}" scenario "${KEY}" RESULT_VARIABLE _status OUTPUT_VARIABLE _text)
if(NOT _status EQUAL 0 OR NOT _text MATCHES "\\[body\\]")
    message(FATAL_ERROR "stf scenario ${KEY} ended with status ${_status} and printed:\n${_text}")
endif()
set(_file "${DIRECTORY}/cli_${KEY}.stf")
file(WRITE "${_file}" "${_text}")

execute_process(COMMAND "${PROGRAM}" run "${KEY}" --for 3d --every 1d RESULT_VARIABLE _status OUTPUT_VARIABLE _built_in)
if(NOT _status EQUAL 0)
    message(FATAL_ERROR "stf run ${KEY} ended with status ${_status}")
endif()
execute_process(COMMAND "${PROGRAM}" run --file "${_file}" --for 3d --every 1d RESULT_VARIABLE _status OUTPUT_VARIABLE _from_file)
if(NOT _status EQUAL 0)
    message(FATAL_ERROR "stf run --file ${_file} ended with status ${_status}")
endif()
file(REMOVE "${_file}")

string(REGEX MATCHALL "\n" _ends "${_built_in}")
list(LENGTH _ends _lines)
if(_lines LESS 9)
    message(FATAL_ERROR "stf run ${KEY} printed ${_lines} lines:\n${_built_in}")
endif()
if(NOT _built_in STREQUAL _from_file)
    message(FATAL_ERROR "Not the same.\n--- built in:\n${_built_in}--- from the file:\n${_from_file}")
endif()
message(STATUS "the same ${_lines} lines")
