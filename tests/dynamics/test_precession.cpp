// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The classic test of general relativity, done by brute force: integrate two bodies with the
// post-Newtonian equations of motion and measure how fast the orbit's periapsis turns. The
// expected rate is a closed formula that shares no code with the equations of motion.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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
using stf::test::advance;
using stf::test::mercury_orbit;
using stf::test::relative;
using stf::test::System;
using stf::test::two_body;

namespace {

constexpr double gm_sun = stf::constants::de440::gm_sun;
constexpr int steps_per_orbit = 160;

// r.v of the relative orbit: negative while the bodies approach, zero at closest approach.
double radial_rate(const System& system) {
    const stf::RelativeState state = relative(system.state);
    return state.position.dot(state.velocity);
}

// Starts the two bodies at periapsis, integrates until their `orbits`-th return to periapsis
// (the instant of closest approach, located to rounding level), and returns the angle [rad]
// per orbit by which the direction of periapsis has turned in the direction of motion.
//
// This is the definition of periapsis advance; it does not rely on osculating elements, whose
// periodic variations would otherwise limit the accuracy of the measurement.
double measured_advance_per_orbit(stf::ForceModel& force, double gm1, double gm2, int orbits) {
    const stf::OrbitalElements orbit = mercury_orbit(); // true anomaly 0: at periapsis
    const double mu = gm1 + gm2;
    System system = two_body(gm1, gm2, orbit);
    const double dt = stf::orbital_period(mu, orbit.semi_major_axis) / steps_per_orbit;
    const stf::RelativeState start = relative(system.state);

    // Go three quarters of the way round the last orbit, then step until closest approach
    // has just been passed.
    stf::GaussLegendre integrator(4);
    advance(integrator, force, system, dt, orbits * steps_per_orbit - steps_per_orbit / 4);
    REQUIRE(radial_rate(system) < 0.0);
    System before = system;
    while (radial_rate(system) < 0.0) {
        before = system;
        integrator.step(force, system.gm, system.state, dt);
    }

    // Closest approach lies within the last step. Find the partial step tau from `before`
    // at which r.v = 0, by bisection (each trial is a single step, so it is as accurate as
    // the integration itself).
    double low = 0.0;
    double high = dt;
    System at_periapsis = before;
    for (int iteration = 0; iteration < 60; ++iteration) {
        const double tau = 0.5 * (low + high);
        at_periapsis = before;
        integrator.step(force, at_periapsis.gm, at_periapsis.state, tau);
        (radial_rate(at_periapsis) < 0.0 ? low : high) = tau;
    }

    const Vec3 first = start.position;
    const Vec3 last = relative(at_periapsis.state).position;
    const Vec3 orbit_normal = start.position.cross(start.velocity).normalized();
    return std::atan2(first.cross(last).dot(orbit_normal), first.dot(last)) / orbits;
}

double arcseconds_per_century(double advance_per_orbit, double mu) {
    const double orbits_per_century =
        stf::constants::julian_century / stf::orbital_period(mu, mercury_orbit().semi_major_axis);
    return advance_per_orbit * orbits_per_century * (180.0 / std::numbers::pi) * 3600.0;
}

} // namespace

TEST_CASE("a Newtonian two-body orbit does not precess", "[dynamics][precession]") {
    stf::NewtonianGravity force(&stf::kernels::reference());
    const double advance = measured_advance_per_orbit(force, gm_sun, stf::constants::de440::gm_mercury, 10);
    INFO("measured advance per orbit: " << advance << " rad");
    // Rounding level: more than seven orders of magnitude below the relativistic advance.
    CHECK(std::abs(advance) < 2e-14);
}

TEST_CASE("integrating Mercury's orbit gives the relativistic perihelion advance",
          "[dynamics][precession][relativity]") {
    const double gm_mercury = stf::constants::de440::gm_mercury;
    const double mu = gm_sun + gm_mercury;
    const stf::OrbitalElements orbit = mercury_orbit();

    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    const double measured = measured_advance_per_orbit(force, gm_sun, gm_mercury, 10);
    const double predicted = stf::periapsis_advance_per_orbit(mu, orbit.semi_major_axis, orbit.eccentricity);
    INFO("measured " << arcseconds_per_century(measured, mu) << " arcsec/century, formula "
                     << arcseconds_per_century(predicted, mu) << ", relative difference "
                     << measured / predicted - 1.0);

    // The formula is exact up to terms of second post-Newtonian order (about 1e-7 here).
    CHECK_THAT(measured, WithinRel(predicted, 1e-6));
    CHECK_THAT(arcseconds_per_century(measured, mu), WithinAbs(42.98, 0.01));
}

TEST_CASE("the perihelion advance scales with the PPN parameters as (2 + 2 gamma - beta) / 3",
          "[dynamics][precession][relativity]") {
    const stf::PpnParameters ppn = GENERATE(stf::PpnParameters{1.0, 0.0}, stf::PpnParameters{2.0, 1.0},
                                            stf::PpnParameters{0.5, 1.5}, stf::PpnParameters{4.0, 1.0});
    CAPTURE(ppn.beta, ppn.gamma);

    const double gm_mercury = stf::constants::de440::gm_mercury;
    const double mu = gm_sun + gm_mercury;
    const stf::OrbitalElements orbit = mercury_orbit();

    stf::PostNewtonianGravity force(ppn, stf::constants::c, &stf::kernels::reference());
    const double measured = measured_advance_per_orbit(force, gm_sun, gm_mercury, 10);
    const double general_relativity = stf::periapsis_advance_per_orbit(mu, orbit.semi_major_axis, orbit.eccentricity);
    const double factor = (2.0 + 2.0 * ppn.gamma - ppn.beta) / 3.0;
    INFO("measured / GR - expected = " << measured / general_relativity - factor);

    // beta = 4, gamma = 1 makes the factor zero: the orbit must then not precess at all.
    CHECK_THAT(measured, WithinAbs(factor * general_relativity, 1e-6 * general_relativity));
}

TEST_CASE("the perihelion advance depends on the total mass, whatever the mass ratio",
          "[dynamics][precession][relativity]") {
    // From a massless test particle to two equal masses, with the same total.
    const double fraction = GENERATE(0.0, 1.0e-3, 0.25, 0.5);
    CAPTURE(fraction);

    const double mu = gm_sun;
    const stf::OrbitalElements orbit = mercury_orbit();
    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    const double measured = measured_advance_per_orbit(force, (1.0 - fraction) * mu, fraction * mu, 10);
    const double predicted = stf::periapsis_advance_per_orbit(mu, orbit.semi_major_axis, orbit.eccentricity);
    INFO("measured / formula - 1 = " << measured / predicted - 1.0);

    CHECK_THAT(measured, WithinRel(predicted, 1e-6));
}
