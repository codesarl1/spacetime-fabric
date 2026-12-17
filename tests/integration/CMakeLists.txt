# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Whole-system tests: the modules working together, checked against data from JPL.
stf_add_test(stf_integration_tests
    SOURCES
        test_jpl_validation.cpp
        test_missions.cpp
        test_systems_validation.cpp
        test_ulysses.cpp
    DEPS
        stf::sim
        stf::scenario
        stf::dynamics
        stf::kernels)
