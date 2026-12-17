# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(gfx
    MODULES
        camera.cppm
        gfx.cppm
        lattice.cppm
        mesh.cppm
        renderer.cppm
        scene.cppm
        sheet.cppm
        shells.cppm
    SOURCES
        camera.cpp
        lattice.cpp
        mesh.cpp
        renderer.cpp
        scene.cpp
        sheet.cpp
        shells.cpp
    DEPS
        stf::core
        Eigen3::Eigen)
