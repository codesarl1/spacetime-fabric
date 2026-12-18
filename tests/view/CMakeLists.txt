# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_view_tests
    SOURCES
        test_diagnostics.cpp
        test_fabric.cpp
        test_guide.cpp
        test_lattice.cpp
        test_preferences.cpp
        test_scale.cpp
        test_scene.cpp
        test_section.cpp
        test_session.cpp
        test_shells.cpp
        test_trails.cpp
        test_units.cpp
        test_whatif.cpp
    DEPS
        stf::view
        stf::sim
        stf::spacetime
        stf::scenario
        stf::gfx
        stf::dynamics)
