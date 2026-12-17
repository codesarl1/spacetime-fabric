// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "support.hpp"

import stf.core;
import stf.dynamics;
import stf.kernels;

using stf::Vec3;
using stf::Vec3Array;
using stf::test::System;

namespace {

System sun_earth_moon_like() {
    using namespace stf::constants;
    System system;
    system.gm = {de440::gm_sun, de440::gm_earth, de440::gm_moon};
    system.state.add(Vec3(-4.5e5, 1.2e5, 0.0), Vec3(-0.01, -0.09, 0.0));
    system.state.add(Vec3(au, 0.0, 0.0), Vec3(0.0, 29'780.0, 0.0));
    system.state.add(Vec3(au + 3.844e8, 0.0, 2.0e7), Vec3(-30.0, 29'780.0 + 1'022.0, 40.0));
    return system;
}

} // namespace

TEST_CASE("force models report their names", "[dynamics][forces]") {
    CHECK(stf::NewtonianGravity().name() == "Newtonian");
    CHECK(stf::PostNewtonianGravity().name() == "Post-Newtonian (EIH)");
}

TEST_CASE("the post-Newtonian force is the Newtonian force plus a small correction", "[dynamics][forces]") {
    const System system = sun_earth_moon_like();
    stf::NewtonianGravity newtonian;
    stf::PostNewtonianGravity relativistic;

    Vec3Array a_newton;
    Vec3Array a_relativistic;
    newtonian.accelerations(system.gm, system.state, a_newton);
    relativistic.accelerations(system.gm, system.state, a_relativistic);
    REQUIRE(a_newton.size() == 3);
    REQUIRE(a_relativistic.size() == 3);

    for (std::size_t i = 0; i < 3; ++i) {
        const double ratio = (a_relativistic[i] - a_newton[i]).norm() / a_newton[i].norm();
        CAPTURE(i, ratio);
        CHECK(ratio > 0.0);
        CHECK(ratio < 1.0e-7); // (v/c)^2 is about 1e-8 at the Earth's orbit
    }
}

TEST_CASE("the post-Newtonian force tends to the Newtonian one as c grows", "[dynamics][forces]") {
    const System system = sun_earth_moon_like();
    stf::NewtonianGravity newtonian;
    Vec3Array a_newton;
    newtonian.accelerations(system.gm, system.state, a_newton);

    // Raising c tenfold shrinks the difference a hundredfold.
    double previous = 0.0;
    for (const double factor : {1.0, 10.0, 100.0}) {
        stf::PostNewtonianGravity relativistic({}, factor * stf::constants::c);
        Vec3Array a;
        relativistic.accelerations(system.gm, system.state, a);
        const double difference = (a[1] - a_newton[1]).norm();
        CAPTURE(factor, difference);
        if (previous > 0.0) {
            CHECK(std::abs(difference / previous - 0.01) < 1.0e-4);
        }
        previous = difference;
    }
}

TEST_CASE("force models use the kernel set they are given", "[dynamics][forces]") {
    // With few bodies the SIMD sets hand the work to the plain loops (too few to fill their
    // vectors), so asteroids are added: forty bodies take every set's own path.
    System system = sun_earth_moon_like();
    const bool many = GENERATE(false, true);
    CAPTURE(many);
    if (many) {
        for (int k = 0; k < 37; ++k) {
            const double angle = 0.7 * k;
            const double r = (1.2 + 0.05 * k) * stf::constants::au;
            const double speed = std::sqrt(stf::constants::de440::gm_sun / r);
            system.gm.push_back(1.0e8 * (1 + k % 5));
            system.state.add(Vec3(r * std::cos(angle), r * std::sin(angle), 1.0e9 * std::sin(3.0 * angle)),
                             Vec3(-speed * std::sin(angle), speed * std::cos(angle), 10.0 * k));
        }
    }
    Vec3Array expected;
    stf::PostNewtonianGravity reference({}, stf::constants::c, &stf::kernels::reference());
    reference.accelerations(system.gm, system.state, expected);

    const std::size_t index = GENERATE_COPY(Catch::Generators::range(std::size_t{0}, stf::kernels::available().size()));
    const stf::kernels::KernelSet& kernels = stf::kernels::available()[index];
    CAPTURE(kernels.name);

    stf::PostNewtonianGravity force({}, stf::constants::c, &kernels);
    Vec3Array actual;
    force.accelerations(system.gm, system.state, actual);
    // Sums taken in another order differ by rounding: a few parts in 10^14 of the largest
    // acceleration in the system.
    double largest = 0.0;
    for (std::size_t i = 0; i < system.state.size(); ++i) {
        largest = std::max(largest, expected[i].norm());
    }
    for (std::size_t i = 0; i < system.state.size(); ++i) {
        CAPTURE(i);
        CHECK((actual[i] - expected[i]).norm() <= 1.0e-13 * largest);
    }
}

TEST_CASE("PPN parameters can be changed on a force model", "[dynamics][forces]") {
    const System system = sun_earth_moon_like();
    stf::PostNewtonianGravity force;
    CHECK(force.ppn() == stf::PpnParameters{1.0, 1.0});

    Vec3Array general_relativity;
    force.accelerations(system.gm, system.state, general_relativity);

    force.set_ppn({.beta = 1.0, .gamma = 0.0});
    Vec3Array without_space_curvature;
    force.accelerations(system.gm, system.state, without_space_curvature);
    CHECK((general_relativity[1] - without_space_curvature[1]).norm() > 0.0);
}
