// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <array>
#include <cmath>
#include <numbers>

#include "support.hpp"

import stf.core;
import stf.dynamics;

using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::test::System;

TEST_CASE("clock rates of two bodies match a hand calculation", "[dynamics][clocks]") {
    System system;
    system.gm = {8.0, 2.0};
    system.state.add(Vec3(0.0, 0.0, 0.0), Vec3(0.0, 3.0, 0.0));
    system.state.add(Vec3(4.0, 0.0, 0.0), Vec3(1.0, 2.0, 2.0));

    std::array<double, 2> offsets{};
    stf::clock_rate_offsets(system.gm, system.state, offsets, 0.01);
    // (v^2/2 + potential of the other body) / c^2
    CHECK_THAT(offsets[0], WithinRel((4.5 + 2.0 / 4.0) * 0.01, 1e-15));
    CHECK_THAT(offsets[1], WithinRel((4.5 + 8.0 / 4.0) * 0.01, 1e-15));
}

TEST_CASE("a body alone and at rest keeps coordinate time", "[dynamics][clocks]") {
    System system;
    system.gm = {5.0};
    system.state.add(Vec3(1.0, 2.0, 3.0), Vec3::Zero());

    std::array<double, 1> offsets{1.0};
    stf::clock_rate_offsets(system.gm, system.state, offsets);
    CHECK(offsets[0] == 0.0);
}

TEST_CASE("a clock on a circular orbit runs slow by 3 GM / (2 r c^2)", "[dynamics][clocks]") {
    // The textbook result for a satellite: GM/(r c^2) from the potential and half as much
    // again from its speed, since v^2 = GM/r on a circular orbit.
    const double gm_sun = stf::constants::de440::gm_sun;
    const double r = stf::constants::au;
    System system = stf::test::two_body(
        gm_sun, 0.0, {.semi_major_axis = r, .eccentricity = 0.0, .inclination = 0.3, .true_anomaly = 1.0});

    std::array<double, 2> offsets{};
    stf::clock_rate_offsets(system.gm, system.state, offsets);
    CHECK_THAT(offsets[1], WithinRel(1.5 * gm_sun / (r * stf::constants::c2), 1e-14));
    CHECK(offsets[0] == 0.0); // the massless satellite does not disturb the central clock

    // About 1.48e-8: a clock at the Earth's distance from the Sun loses 0.47 s per year.
    CHECK(std::abs(offsets[1] - 1.48e-8) < 0.01e-8);
}
