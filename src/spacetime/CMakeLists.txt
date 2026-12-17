# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(spacetime
    MODULES
        fabric.cppm
        field.cppm
        metric.cppm
        shells.cppm
        spacetime.cppm
    SOURCES
        fabric.cpp
        field.cpp
        metric.cpp
        shells.cpp
    DEPS
        stf::core
        stf::kernels
        Eigen3::Eigen)
