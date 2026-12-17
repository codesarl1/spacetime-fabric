# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Holds the list of commands a program offers against the document that describes them.
#
#   cmake -DPROGRAM=<stf> -DINPUT=<a file with the request "commands"> -DDOCUMENT=<AUTOMATION.md>
#         -P documented.cmake
#
# Every command stf serve offers has to be in the document, as `its_name` at the start of a
# row of a table. Prints "as expected" if so, and stops with those that are missing otherwise.
execute_process(
    COMMAND "${PROGRAM}" serve earth-moon
    INPUT_FILE "${INPUT}"
    RESULT_VARIABLE _status
    OUTPUT_VARIABLE _output
    ERROR_VARIABLE _errors)
if(NOT _status EQUAL 0)
    message(FATAL_ERROR "${PROGRAM} serve ended with status ${_status}\n${_errors}")
endif()

# A command is listed as {"name":"...","title":"...": the names of what a command takes are
# followed by other things.
string(REGEX MATCHALL "{\"name\":\"[a-z_]+\",\"title\":" _listed "${_output}")
list(LENGTH _listed _count)
if(_count LESS 10)
    message(FATAL_ERROR "only ${_count} commands were listed:\n${_output}")
endif()
file(READ "${DOCUMENT}" _document)
set(_missing "")
foreach(_one IN LISTS _listed)
    string(REGEX REPLACE "^{\"name\":\"([a-z_]+)\".*$" "\\1" _name "${_one}")
    if(NOT _document MATCHES "\n\\| `${_name}` \\|")
        string(APPEND _missing "  ${_name}\n")
    endif()
endforeach()
if(_missing)
    message(FATAL_ERROR "${DOCUMENT} does not describe:\n${_missing}")
endif()
message(STATUS "as expected: ${_count} commands, each described")
