# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Run as a script: fails unless the dynamic symbols that LIBRARY defines are exactly the
# functions that HEADER declares with STF_API (and the standard library's type information,
# which is not ours to hide).
#
#   cmake -DLIBRARY=<file> -DNM=<nm> -DHEADER=<stf.h> -P check_exports.cmake
if(APPLE OR CMAKE_HOST_APPLE)
    set(_arguments -gU)                      # external, defined
else()
    set(_arguments -D --defined-only)        # dynamic, defined
endif()
execute_process(COMMAND "${NM}" ${_arguments} "${LIBRARY}"
    OUTPUT_VARIABLE _output ERROR_VARIABLE _error RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
    message(FATAL_ERROR "${NM} failed on ${LIBRARY}: ${_error}")
endif()

# The last word of each line is the symbol; Mach-O puts an underscore before C names.
string(REGEX MATCHALL "[^\n]+" _lines "${_output}")
set(_exported "")
foreach(_line IN LISTS _lines)
    string(REGEX MATCH "[^ \t]+$" _symbol "${_line}")
    string(REGEX REPLACE "^_" "" _symbol "${_symbol}")
    string(REGEX REPLACE "@.*$" "" _symbol "${_symbol}") # a version, with GNU ld
    # The type information of a standard-library class (typeinfo, its name, its vtable), which
    # some standard libraries leave to each library that uses the class. It must stay visible
    # for exceptions of that type to be recognised across libraries, and is not part of ours.
    if(_symbol MATCHES "^_?ZT[ISV](NSt[0-9]*__[0-9a-z]+|St)[0-9]")
        continue()
    endif()
    if(_symbol)
        list(APPEND _exported "${_symbol}")
    endif()
endforeach()
list(REMOVE_DUPLICATES _exported)
list(SORT _exported)

file(READ "${HEADER}" _header)
# The name may follow a space, a star or a line break (a declaration wrapped by the formatter).
string(REGEX MATCHALL "STF_API [^;]*[ *\n](stf_[a-z0-9_]+)\\(" _declarations "${_header}")
set(_declared "")
foreach(_declaration IN LISTS _declarations)
    string(REGEX MATCH "stf_[a-z0-9_]+\\($" _name "${_declaration}")
    string(REPLACE "(" "" _name "${_name}")
    list(APPEND _declared "${_name}")
endforeach()
list(SORT _declared)

list(LENGTH _declared _count)
if(_count LESS 40)
    message(FATAL_ERROR "only ${_count} functions were found in ${HEADER}: this check reads it wrongly")
endif()
set(_missing "${_declared}")
list(REMOVE_ITEM _missing ${_exported})
set(_extra "${_exported}")
list(REMOVE_ITEM _extra ${_declared})
if(_missing OR _extra)
    message(FATAL_ERROR "declared in the header and not in the library: [${_missing}]; in the library and not in the header: [${_extra}]")
endif()
message(STATUS "${LIBRARY} shows ${_count} symbols: every function of the header, and nothing else")
