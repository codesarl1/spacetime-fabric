# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Has the application, driven through a pipe, save its picture and its window as files, and
# holds the files against what it was asked for and what it answered.
#
#   cmake -DPROGRAM=<spacetime_fabric> -DRENDERER=<name> -DDIRECTORY=<where to write> -P serve_pictures.cmake
#
# Prints "as expected" if all of it holds, and stops with what did not otherwise.
file(MAKE_DIRECTORY "${DIRECTORY}")
set(_scene "${DIRECTORY}/served_${RENDERER}_scene.png")
set(_shown "${DIRECTORY}/served_${RENDERER}_as_shown.png")
set(_window "${DIRECTORY}/served_${RENDERER}_window.png")
file(REMOVE "${_shown}" "${_window}")
file(WRITE "${_scene}" "in the way") # a file that is there: left alone until told otherwise
set(_input "${DIRECTORY}/served_${RENDERER}_pictures.jsonl")
file(WRITE "${_input}"
"{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"picture_save\",\"params\":{\"file\":\"${_scene}\",\"width\":640,\"height\":360}}
{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"picture_save\",\"params\":{\"file\":\"${_scene}\",\"width\":640,\"height\":360,\"replace\":true}}
{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"panel_show\",\"params\":{\"panel\":\"what-if\"}}
{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"picture_save\",\"params\":{\"file\":\"${_window}\",\"of\":\"window\"}}
{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"picture_save\",\"params\":{\"file\":\"${_shown}\"}}
{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"picture_describe\"}
")
execute_process(
    COMMAND "${PROGRAM}" --renderer "${RENDERER}" --serve --paused --no-vsync --frames 100000 --scenario sun-earth-moon
    INPUT_FILE "${_input}"
    RESULT_VARIABLE _status
    OUTPUT_VARIABLE _output
    ERROR_VARIABLE _errors)

set(_wrong "")
if(NOT _status STREQUAL "0")
    string(APPEND _wrong "  ended with status ${_status}\n")
endif()
if(NOT _errors MATCHES "Drew [0-9]+ frames[^\n]*, 0 GPU error")
    string(APPEND _wrong "  did not end saying it drew without a GPU error\n")
endif()

# A PNG file starts with its signature and a header that says how large the picture is.
function(_picture file width height at_least)
    if(NOT EXISTS "${file}")
        string(APPEND _wrong "  there is no ${file}\n")
        set(_wrong "${_wrong}" PARENT_SCOPE)
        return()
    endif()
    file(READ "${file}" _head LIMIT 24 HEX)
    math(EXPR _wide "${width}" OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _high "${height}" OUTPUT_FORMAT HEXADECIMAL)
    foreach(_number IN ITEMS _wide _high)
        string(SUBSTRING "${${_number}}" 2 -1 ${_number}) # without the 0x
        string(LENGTH "${${_number}}" _digits)
        math(EXPR _missing "8 - ${_digits}")
        string(REPEAT "0" ${_missing} _zeros)
        set(${_number} "${_zeros}${${_number}}")
    endforeach()
    if(NOT _head STREQUAL "89504e470d0a1a0a0000000d49484452${_wide}${_high}")
        string(APPEND _wrong "  ${file} is no PNG picture of ${width} x ${height}: it starts ${_head}\n")
    endif()
    # A picture of one colour is a small file as a PNG; the sheet with its grid, or the window
    # with its panels, takes hundreds of thousands of bytes.
    file(SIZE "${file}" _size)
    if(_size LESS at_least)
        string(APPEND _wrong "  ${file} is ${_size} bytes: too few for a picture with anything in it\n")
    endif()
    set(_wrong "${_wrong}" PARENT_SCOPE)
endfunction()

# (Line by line, as a list: a ';' in an answer would separate two items of it.)
string(REPLACE ";" "," _answers "${_output}")
string(REGEX MATCHALL "[^\n]*\n" _lines "${_answers}")
list(LENGTH _lines _count)
if(NOT _count EQUAL 6)
    string(APPEND _wrong "  printed ${_count} lines, not 6\n")
else()
    list(GET _lines 0 _refused)
    list(GET _lines 1 _saved)
    list(GET _lines 2 _panel)
    list(GET _lines 3 _saved_window)
    list(GET _lines 4 _saved_shown)
    list(GET _lines 5 _described)
    if(NOT _refused MATCHES "^{\"jsonrpc\":\"2.0\",\"id\":1,\"error\":{\"code\":1,\"message\":\"there is a file '[^\n]*served_${RENDERER}_scene.png' already, say [^\n]*replace[^\n]*true to write over it\"}}\n$")
        string(APPEND _wrong "  wrote over a file unasked, or did not say why not: ${_refused}")
    endif()
    if(NOT _saved MATCHES "^{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"file\":\"[^\n]*served_${RENDERER}_scene.png\",\"of\":\"scene\",\"width\":640,\"height\":360}}\n$")
        string(APPEND _wrong "  did not answer that the scene was saved: ${_saved}")
    else()
        _picture("${_scene}" 640 360 100000)
    endif()
    if(NOT _panel MATCHES "^{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"panel\":\"what-if\"}}\n$")
        string(APPEND _wrong "  did not answer that the panel was shown: ${_panel}")
    endif()
    # The window and the picture as it is shown have the sizes they have: the answer says
    # which, and the files are of those sizes.
    if(NOT _saved_window MATCHES "^{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{\"file\":\"[^\n]*served_${RENDERER}_window.png\",\"of\":\"window\",\"width\":([0-9]+),\"height\":([0-9]+)}}\n$")
        string(APPEND _wrong "  did not answer that the window was saved: ${_saved_window}")
    else()
        set(_window_width "${CMAKE_MATCH_1}")
        set(_window_height "${CMAKE_MATCH_2}")
        _picture("${_window}" ${_window_width} ${_window_height} 300000)
    endif()
    if(NOT _saved_shown MATCHES "^{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":{\"file\":\"[^\n]*served_${RENDERER}_as_shown.png\",\"of\":\"scene\",\"width\":([0-9]+),\"height\":([0-9]+)}}\n$")
        string(APPEND _wrong "  did not answer that the picture as shown was saved: ${_saved_shown}")
    else()
        set(_shown_width "${CMAKE_MATCH_1}")
        set(_shown_height "${CMAKE_MATCH_2}")
        _picture("${_shown}" ${_shown_width} ${_shown_height} 200000)
        # The picture is a panel of the window: smaller than it, and described at the same size.
        if(DEFINED _window_width AND (NOT _shown_width LESS _window_width OR NOT _shown_height LESS _window_height))
            string(APPEND _wrong "  the picture as shown (${_shown_width} x ${_shown_height}) is no part of the window (${_window_width} x ${_window_height})\n")
        endif()
        if(NOT _described MATCHES "^{\"jsonrpc\":\"2.0\",\"id\":6,\"result\":{\"width\":${_shown_width},\"height\":${_shown_height},")
            string(APPEND _wrong "  did not describe the picture at the size it is shown at: ${_described}")
        endif()
    endif()
endif()

if(_wrong)
    message(FATAL_ERROR "${PROGRAM} --renderer ${RENDERER} --serve\n${_wrong}--- printed:\n${_output}--- said:\n${_errors}")
endif()
message(STATUS "as expected")
