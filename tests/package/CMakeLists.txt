# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The engine installed, moved, and used by a project outside this build: see check.cmake.
#
# Not in a build with the sanitizers: its libraries only link into programs built with them.
if(STF_SANITIZERS_USED)
    return()
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
set(_python "")
if(Python3_FOUND)
    set(_python "${Python3_EXECUTABLE}")
endif()
set(_shared OFF)
if(TARGET stf_c_shared)
    set(_shared ON)
endif()

list(JOIN STF_KERNEL_SETS "|" _kernels)

add_test(NAME package.an_outside_project_builds_against_the_installed_engine
    COMMAND ${CMAKE_COMMAND}
        "-DBUILD_DIR=${PROJECT_BINARY_DIR}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/outside"
        "-DCONFIG=$<CONFIG>"
        "-DGENERATOR=${CMAKE_GENERATOR}"
        "-DC_COMPILER=${CMAKE_C_COMPILER}"
        "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}"
        "-DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}"
        "-DPYTHON=${_python}"
        "-DSHARED=${_shared}"
        "-DFP_FLAG=${_stf_fp_flags}"
        "-DKERNELS=${_kernels}"
        "-DSTATIC_RUNTIME=${STF_STATIC_RUNTIME}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check.cmake")
set_tests_properties(package.an_outside_project_builds_against_the_installed_engine PROPERTIES
    LABELS package
    TIMEOUT 900
    PASS_REGULAR_EXPRESSION "an outside project builds against the installed engine")
