# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Spacetime Fabric driven by a program: commands by name, JSON-RPC 2.0 and the Model Context
# Protocol. No GPU and no window: it acts on a session (stf.view), which is the application
# without its window.
# Messages from other threads are handed to the session's own (exchange.cpp).
find_package(Threads REQUIRED)

stf_add_library(control
    MODULES
        control.cppm
        detail.cppm
        types.cppm
        commands/commands.cppm
    SOURCES
        commands/bodies.cpp
        commands/program.cpp
        commands/scenarios.cpp
        commands/simulation.cpp
        commands/support.cpp
        commands/table.cpp
        commands/view.cpp
        exchange.cpp
        listener.cpp
        rpc.cpp
        schema.cpp
    DEPS
        stf::core
        stf::dynamics
        stf::gfx
        stf::scenario
        stf::sim
        stf::spacetime
        stf::view
        stf::json
        Eigen3::Eigen
        Threads::Threads)
