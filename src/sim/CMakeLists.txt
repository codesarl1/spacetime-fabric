# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(sim
    MODULES
        history.cppm
        pacer.cppm
        sim.cppm
        simulation.cppm
    SOURCES
        history.cpp
        pacer.cpp
        simulation.cpp
    DEPS
        stf::core
        stf::dynamics
        stf::scenario
        Eigen3::Eigen)
