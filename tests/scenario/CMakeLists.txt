# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_scenario_tests
    SOURCES
        test_catalogue.cpp
        test_edit.cpp
        test_file.cpp
        test_horizons.cpp
        test_scenarios.cpp
        test_systems.cpp
    DEPS
        stf::scenario
        stf::dynamics)
