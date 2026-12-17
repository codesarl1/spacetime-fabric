# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

cmake_minimum_required(VERSION 3.30)

project(spacetime_fabric
    VERSION 0.1.0
    DESCRIPTION "Relativistic N-body simulation and real-time visualisation of spacetime"
    LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Use a preset: cmake --preset dev")
endif()

# Our own code is C++20 named modules; CMake can only scan those with these generators.
if(NOT CMAKE_GENERATOR MATCHES "^(Ninja|Visual Studio 1[78])")
    message(FATAL_ERROR
        "Spacetime Fabric is built from C++ modules, which need the Ninja (or Visual Studio 2022+) "
        "generator; '${CMAKE_GENERATOR}' cannot build them. Use a preset: cmake --preset dev")
endif()

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(Options)
include(CompilerSettings)
include(Dependencies)
include(Credits)
include(StfTargets)
include(EmbedText)
include(EmbedBinary)
include(TestPatterns)
include(Format)

add_subdirectory(src)
include(Install)

if(STF_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
    stf_check_test_patterns("${CMAKE_CURRENT_SOURCE_DIR}/tests")
endif()

stf_print_configuration()
