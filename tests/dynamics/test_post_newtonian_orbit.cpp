// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The closed-form orbit of two bodies at first post-Newtonian order, against the equations of
// motion integrated step by step. The formulas come from the literature and the integration
// from this project's own equations of motion: they share nothing, and agree to what is left
// out of both, which is of second order.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <cmath>
#include <numbers>

#include "support.hpp"

import stf.core;
import stf.dynamics;
import stf.kernels;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::test::relative;
using stf::test::System;

namespace {

constexpr double two_pi = 2.0 * std::numbers::pi;

double radial_rate(const System& system) {
    const stf::RelativeState state = relative(system.state);
    return state.position.dot(state.velocity);
}

struct Measured {
    double period = 0.0;   // from one farthest separation to the next
    double nearest = 0.0;  // the least separation in between
    double farthest = 0.0; // the separation at the end
    double turned = 0.0;   // angle between the two directions of farthest separation
};

// Starts two bodies where the closed form puts them, farthest apart, and follows them with
// the post-Newtonian equations of motion once round.
Measured once_round(double gm1, double gm2, const stf::PostNewtonianOrbit& orbit, double speed_of_light,
                    int steps_per_orbit, double roughly_the_period) {
    System system;
    system.gm = {gm1, gm2};
    system.state.add(Vec3::Zero(), Vec3::Zero());
    const stf::RelativeState start = orbit.at_apoapsis();
    system.state.add(start.position, start.velocity);
    stf::move_to_barycenter(system.gm, system.state, {}, 1.0 / (speed_of_light * speed_of_light));

    stf::PostNewtonianGravity force({}, speed_of_light, &stf::kernels::reference());
    stf::GaussLegendre integrator(4);
    const double dt = roughly_the_period / steps_per_orbit;
    double time = 0.0;

    // To where `sign` times the radial rate stops being negative, located by bisection on
    // the length of the last step.
    const auto to_turning_point = [&](double sign) {
        System before = system;
        int taken = 0;
        while (sign * radial_rate(system) < 0.0) {
            REQUIRE(++taken < 2 * steps_per_orbit);
            before = system;
            REQUIRE(integrator.step(force, system.gm, system.state, dt).converged);
            time += dt;
        }
        time -= dt;
        double low = 0.0;
        double high = dt;
        for (int iteration = 0; iteration < 60; ++iteration) {
            const double tau = 0.5 * (low + high);
            system = before;
            REQUIRE(integrator.step(force, system.gm, system.state, tau).converged);
            (sign * radial_rate(system) < 0.0 ? low : high) = tau;
        }
        time += 0.5 * (low + high);
    };

    Measured measured;
    REQUIRE(integrator.step(force, system.gm, system.state, dt).converged); // off the start, inwards
    time += dt;
    to_turning_point(1.0); // closest
    measured.nearest = relative(system.state).position.norm();
    REQUIRE(integrator.step(force, system.gm, system.state, dt).converged);
    time += dt;
    to_turning_point(-1.0); // farthest again
    measured.period = time;
    const Vec3 end = relative(system.state).position;
    measured.farthest = end.norm();
    measured.turned = std::atan2(start.position.cross(end).z(), start.position.dot(end));
    return measured;
}

} // namespace

TEST_CASE("without relativity the post-Newtonian orbit is Kepler's", "[dynamics][kepler][post-newtonian]") {
    const double gm1 = 3.0e14;
    const double gm2 = 1.0e14;
    const double period = 86'400.0;
    const stf::PostNewtonianOrbit orbit = stf::post_newtonian_orbit(gm1, gm2, period, 0.3, 0.0);
    const double a = std::cbrt((gm1 + gm2) * std::pow(period / two_pi, 2));
    CHECK_THAT(orbit.semi_major_axis, WithinRel(a, 1e-14));
    CHECK_THAT(orbit.eccentricity, WithinAbs(0.3, 1e-15));
    CHECK_THAT(orbit.speed_at_apoapsis, WithinRel(std::sqrt((gm1 + gm2) * 0.7 / (a * 1.3)), 1e-14));
    CHECK(orbit.periapsis_advance == 0.0);

    const stf::RelativeState start = orbit.at_apoapsis();
    CHECK_THAT(start.position.x(), WithinRel(-1.3 * a, 1e-14)); // farthest apart on the -x side
    CHECK(start.position.y() == 0.0);
    CHECK(start.position.z() == 0.0);
    CHECK(start.velocity == Vec3(0.0, -orbit.speed_at_apoapsis, 0.0)); // counter-clockwise seen from +z
    const stf::OrbitalElements elements = stf::elements_from_state(gm1 + gm2, start);
    CHECK_THAT(elements.semi_major_axis, WithinRel(a, 1e-13));
    CHECK_THAT(elements.eccentricity, WithinAbs(0.3, 1e-13));
    CHECK_THAT(stf::eccentricity_vector(gm1 + gm2, start).x(), WithinAbs(0.3, 1e-13)); // closest on +x

    // A circle stays a circle.
    const stf::PostNewtonianOrbit circle = stf::post_newtonian_orbit(gm1, gm2, period, 0.0, 0.0);
    CHECK(circle.eccentricity == 0.0);
    CHECK_THAT(circle.semi_major_axis, WithinRel(a, 1e-14));
}

TEST_CASE("the post-Newtonian orbit is the one the equations of motion follow",
          "[dynamics][kepler][post-newtonian][relativity]") {
    // Units in which GM and the size of the orbit are of order one, and a speed of light
    // slow enough for relativity to matter: GM/(a c^2) is 1.2e-4 with c = 100.
    const double gm1 = 1.0;
    const double gm2 = 0.3;
    const double period = two_pi;
    const double eccentricity = 0.4;

    const auto errors = [&](double speed_of_light) {
        const double inverse_c2 = 1.0 / (speed_of_light * speed_of_light);
        const stf::PostNewtonianOrbit orbit = stf::post_newtonian_orbit(gm1, gm2, period, eccentricity, inverse_c2);
        const Measured measured = once_round(gm1, gm2, orbit, speed_of_light, 4000, period);
        struct Errors {
            double period, nearest, farthest, turned, relativity;
        };
        return Errors{
            .period = std::abs(measured.period / period - 1.0),
            .nearest = std::abs(measured.nearest / (orbit.semi_major_axis * (1.0 - orbit.eccentricity)) - 1.0),
            .farthest = std::abs(measured.farthest / (orbit.semi_major_axis * (1.0 + orbit.eccentricity)) - 1.0),
            .turned = std::abs(measured.turned / orbit.periapsis_advance - 1.0),
            .relativity = (gm1 + gm2) * inverse_c2 / orbit.semi_major_axis};
    };

    const auto weak = errors(100.0);
    INFO("c = 100: GM/(a c^2) = " << weak.relativity << "; errors: period " << weak.period << ", nearest "
                                  << weak.nearest << ", farthest " << weak.farthest << ", turning " << weak.turned);
    REQUIRE_THAT(weak.relativity, WithinRel(1.19e-4, 0.01));
    // What Kepler's laws would get wrong by a few times 1e-4 is right to a few times 1e-8:
    // the square of it, which is what first order leaves out.
    CHECK(weak.period < 1.0e-6);
    CHECK(weak.nearest < 1.0e-6);
    CHECK(weak.farthest < 1.0e-6);
    CHECK(weak.turned < 1.0e-2); // the turning is itself of first order: its error relative to it is of first order

    // Three times as relativistic, the errors are nine times as large: they are of second order.
    const auto strong = errors(100.0 / std::sqrt(3.0));
    INFO("c = 58: errors: period " << strong.period << ", nearest " << strong.nearest << ", farthest "
                                   << strong.farthest << ", turning " << strong.turned);
    CHECK_THAT(strong.period / weak.period, WithinRel(9.0, 0.1));
    CHECK_THAT(strong.nearest / weak.nearest, WithinRel(9.0, 0.1));
    CHECK_THAT(strong.turned / weak.turned, WithinRel(3.0, 0.1));

    // And they are relativity's doing: started on Kepler's orbit for that period, the same
    // equations take a different time, by first order.
    const stf::PostNewtonianOrbit kepler = stf::post_newtonian_orbit(gm1, gm2, period, eccentricity, 0.0);
    const Measured off = once_round(gm1, gm2, kepler, 100.0, 4000, period);
    CHECK(std::abs(off.period / period - 1.0) > 1.0e-4);
}
