# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_control_tests
    SOURCES
        test_body_commands.cpp
        test_commands.cpp
        test_host.cpp
        test_rpc.cpp
        test_scenario_commands.cpp
        test_simulation_commands.cpp
        test_view_commands.cpp
    DEPS
        stf::control
        stf::engine
        stf::view
        stf::gfx
        stf::json)
