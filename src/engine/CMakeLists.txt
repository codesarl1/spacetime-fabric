# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# stf::engine: the libraries that compute, under one name and one module (stf.engine).
stf_add_library(engine
    MODULES
        engine.cppm
    DEPS
        stf::core
        stf::dynamics
        stf::kernels
        stf::scenario
        stf::sim
        stf::spacetime)
