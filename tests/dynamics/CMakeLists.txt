# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_dynamics_tests
    SOURCES
        test_clocks.cpp
        test_figures.cpp
        test_forces.cpp
        test_gauss_legendre_tableau.cpp
        test_integrators.cpp
        test_invariants.cpp
        test_kepler.cpp
        test_post_newtonian_orbit.cpp
        test_precession.cpp
    DEPS
        stf::dynamics
        stf::kernels)
