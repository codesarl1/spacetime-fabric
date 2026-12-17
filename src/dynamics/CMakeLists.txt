# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(dynamics
    MODULES
        clocks.cppm
        dynamics.cppm
        forces.cppm
        integrators.cppm
        invariants.cppm
        kepler.cppm
        state.cppm
        tableau.cppm
    SOURCES
        clocks.cpp
        forces.cpp
        integrators.cpp
        invariants.cpp
        kepler.cpp
        tableau.cpp
    DEPS
        stf::core
        stf::kernels
        Eigen3::Eigen)
