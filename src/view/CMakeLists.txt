# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The shells are looked for on several threads at once (shells.cpp).
find_package(Threads REQUIRED)

stf_add_library(view
    MODULES
        diagnostics.cppm
        fabric.cppm
        guide.cppm
        preferences.cppm
        scale.cppm
        scene.cppm
        section.cppm
        session.cppm
        settings.cppm
        shells.cppm
        trails.cppm
        units.cppm
        view.cppm
        whatif.cppm
    SOURCES
        diagnostics.cpp
        fabric.cpp
        lattice.cpp
        guide.cpp
        preferences.cpp
        scale.cpp
        scene.cpp
        section.cpp
        session.cpp
        shells.cpp
        trails.cpp
        units.cpp
        whatif.cpp
    DEPS
        stf::core
        stf::dynamics
        stf::gfx
        stf::scenario
        stf::sim
        stf::spacetime
        Eigen3::Eigen
        Threads::Threads)
