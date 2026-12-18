# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(dynamics
    MODULES
        clocks.cppm
        dynamics.cppm
        effects.cppm
        figures.cppm
        forces.cppm
        integrators.cppm
        invariants.cppm
        kepler.cppm
        state.cppm
        tableau.cppm
    SOURCES
        clocks.cpp
        effects.cpp
        figures.cpp
        forces.cpp
        integrators.cpp
        invariants.cpp
        kepler.cpp
        tableau.cpp
    DEPS
        stf::core
        stf::kernels
        Eigen3::Eigen)

# Effects beyond point masses, as chosen with STF_EFFECTS. The definitions are public: what
# uses the engine can tell which it has.
if("figures" IN_LIST STF_EFFECT_LIST)
    target_sources(stf_dynamics PRIVATE figure_gravity.cpp)
    target_compile_definitions(stf_dynamics PUBLIC STF_HAVE_EFFECT_FIGURES=1)
endif()
