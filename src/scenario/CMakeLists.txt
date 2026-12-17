# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The reference ephemeris is compiled into the library, so the program needs no data files at
# run time.
set(_horizons_files "")
foreach(_body sun mercury venus earth moon mars jupiter saturn uranus neptune pluto ulysses)
    list(APPEND _horizons_files "${_body}=${PROJECT_SOURCE_DIR}/data/horizons/${_body}.txt")
endforeach()
stf_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/horizons_data.hpp"
    NAMESPACE stf::embedded
    ARRAY horizons_files
    FILES ${_horizons_files})

stf_add_library(scenario
    MODULES
        scenario.cppm
    SOURCES
        catalogue.cpp
        edit.cpp
        file.cpp
        horizons.cpp
        scenarios.cpp
        systems.cpp
    DEPS
        stf::core
        stf::dynamics
        Eigen3::Eigen)
# (For building it here only: an installed copy's interface needs none of it.)
target_include_directories(stf_scenario PRIVATE "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>")
