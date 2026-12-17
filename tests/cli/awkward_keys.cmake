# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# A body's key is any text on one line. In a table of values with commas between them, and
# in JSON, some of what it may have in it means something: stf has to write it so that it
# reads back as the key it is.
#
#   cmake -DPROGRAM=<stf> -DWORK=<a directory to write in> -P awkward_keys.cmake
#
# Prints "as expected" if it does.
cmake_minimum_required(VERSION 3.30)

string(ASCII 9 _tab)
string(ASCII 7 _bell)
set(_plain "plain")
set(_comma "one, two")
set(_quotes [==[say "hi"]==])
set(_backslash [==[back\slash]==])
set(_tabbed "tab${_tab}bed")
set(_rung "bell${_bell}rung")

set(_file "name = Awkward keys\n")
set(_place 1)
foreach(_key IN ITEMS _plain _comma _quotes _backslash _tabbed _rung)
    string(APPEND _file "\n[body]\nkey = ${${_key}}\ngm = 1e13\nradius = 1e5\nposition = ${_place}e8 0 0\nvelocity = 0 0 0\n")
    math(EXPR _place "${_place} + 1")
endforeach()
file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/awkward_keys.stf" "${_file}")

function(expect format expected)
    execute_process(
        COMMAND "${PROGRAM}" run --file "${WORK}/awkward_keys.stf" --for 0 --format ${format}
        RESULT_VARIABLE _status
        OUTPUT_VARIABLE _output
        ERROR_VARIABLE _errors)
    if(NOT _status EQUAL 0)
        message(FATAL_ERROR "As ${format}: ended with status ${_status}\n--- said:\n${_errors}")
    endif()
    if(NOT "${_output}" STREQUAL "${expected}")
        message(FATAL_ERROR "As ${format}, printed:\n${_output}--- and not:\n${expected}")
    endif()
endfunction()

# A table: a field with a comma or a quotation mark in it is put in quotation marks, and
# those inside it are doubled. Nothing else needs it.
set(_table "time_s,julian_date_tdb,body,x_m,y_m,z_m,vx_m_per_s,vy_m_per_s,vz_m_per_s\n")
string(APPEND _table "0,2451545,plain,1e+08,0,0,0,0,0\n")
string(APPEND _table [==[0,2451545,"one, two",2e+08,0,0,0,0,0]==] "\n")
string(APPEND _table [==[0,2451545,"say ""hi""",3e+08,0,0,0,0,0]==] "\n")
string(APPEND _table [==[0,2451545,back\slash,4e+08,0,0,0,0,0]==] "\n")
string(APPEND _table "0,2451545,tab${_tab}bed,5e+08,0,0,0,0,0\n")
string(APPEND _table "0,2451545,bell${_bell}rung,6e+08,0,0,0,0,0\n")
expect(csv "${_table}")

# JSON: quotation marks and backslashes behind a backslash, and what is below a space by
# its number.
set(_json [==[{"time":0,"julian_date":2451545,"bodies":[]==])
string(APPEND _json [==[{"key":"plain","position":[1e+08,0,0],"velocity":[0,0,0]},]==])
string(APPEND _json [==[{"key":"one, two","position":[2e+08,0,0],"velocity":[0,0,0]},]==])
string(APPEND _json [==[{"key":"say \"hi\"","position":[3e+08,0,0],"velocity":[0,0,0]},]==])
string(APPEND _json [==[{"key":"back\\slash","position":[4e+08,0,0],"velocity":[0,0,0]},]==])
string(APPEND _json [==[{"key":"tab\u0009bed","position":[5e+08,0,0],"velocity":[0,0,0]},]==])
string(APPEND _json [==[{"key":"bell\u0007rung","position":[6e+08,0,0],"velocity":[0,0,0]}]==])
string(APPEND _json "]}\n")
expect(json "${_json}")

message(STATUS "as expected")
