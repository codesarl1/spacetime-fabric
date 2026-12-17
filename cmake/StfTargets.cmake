# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Helpers that define Spacetime Fabric's own libraries, executables and tests consistently.

# stf_add_library(<name>
#     MODULES <module interface units (*.cppm)>...
#     [SOURCES <implementation units and ordinary sources>...]
#     [DEPS <public dependencies>...]
#     [PRIVATE_DEPS <private dependencies>...])
#
# Creates the static library stf_<name> (alias stf::<name>) that provides the named module
# stf.<name>.
function(stf_add_library name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "MODULES;SOURCES;DEPS;PRIVATE_DEPS")
    set(_target stf_${name})

    add_library(${_target} STATIC)
    add_library(stf::${name} ALIAS ${_target})
    # The name it has for a program outside this build, too (see cmake/Install.cmake).
    set_target_properties(${_target} PROPERTIES EXPORT_NAME ${name})
    target_sources(${_target}
        PUBLIC FILE_SET CXX_MODULES BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${ARG_MODULES}
        PRIVATE ${ARG_SOURCES})
    target_link_libraries(${_target} PUBLIC ${ARG_DEPS} PRIVATE ${ARG_PRIVATE_DEPS})
    stf_configure_target(${_target})
endfunction()

# stf_add_test(<name> SOURCES <files>... [DEPS <libraries>...] [PREFIX <text>])
#
# Creates the Catch2 test executable <name> and registers each of its test cases with CTest.
# The tags of a test case become its CTest labels, which the test presets filter on:
#
#   [long]  takes minutes without optimisation; skipped by the Debug presets
#
# PREFIX is put before the name of each test case in CTest: for sources that are compiled
# into more than one executable, whose test cases would otherwise have the same names.
function(stf_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "PREFIX" "SOURCES;DEPS")

    add_executable(${name} ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE ${ARG_DEPS} Catch2::Catch2WithMain)
    stf_configure_target(${name})

    catch_discover_tests(${name} TEST_PREFIX "${ARG_PREFIX}" ADD_TAGS_AS_LABELS)
endfunction()
