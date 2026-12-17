// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <numbers>

import stf.core;
import stf.dynamics;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;

namespace {

constexpr double gm_sun = stf::constants::de440::gm_sun;
constexpr double au = stf::constants::au;
constexpr double pi = std::numbers::pi;

} // namespace

TEST_CASE("a circular orbit at 1 au has the Gaussian year as its period", "[dynamics][kepler]") {
    CHECK_THAT(stf::orbital_period(gm_sun, au) / stf::constants::day, WithinRel(365.2568983, 1e-8));

    const double speed = std::sqrt(gm_sun / au); // about 29.78 km/s
    CHECK_THAT(speed, WithinRel(29'784.7, 1e-5));

    const stf::RelativeState state{.position = Vec3(au, 0.0, 0.0), .velocity = Vec3(0.0, speed, 0.0)};
    const stf::OrbitalElements elements = stf::elements_from_state(gm_sun, state);
    CHECK_THAT(elements.semi_major_axis, WithinRel(au, 1e-14));
    CHECK_THAT(elements.eccentricity, WithinAbs(0.0, 1e-14));
    CHECK_THAT(elements.inclination, WithinAbs(0.0, 1e-15));
}

TEST_CASE("orbital elements and state vectors convert back and forth", "[dynamics][kepler]") {
    const stf::OrbitalElements elements = GENERATE(
        // Mercury-like
        stf::OrbitalElements{0.387098 * au, 0.205630, 0.1223, 0.8435, 0.5083, 1.0},
        // highly eccentric and retrograde
        stf::OrbitalElements{17.8 * au, 0.967, 2.83, 1.02, 1.95, 4.0},
        // nearly circular, nearly in the reference plane
        stf::OrbitalElements{1.0 * au, 0.0167, 1.0e-5, 3.0, 1.8, 5.5});
    CAPTURE(elements.eccentricity, elements.inclination);

    const stf::RelativeState state = stf::state_from_elements(gm_sun, elements);
    const stf::OrbitalElements recovered = stf::elements_from_state(gm_sun, state);

    CHECK_THAT(recovered.semi_major_axis, WithinRel(elements.semi_major_axis, 1e-12));
    CHECK_THAT(recovered.eccentricity, WithinAbs(elements.eccentricity, 1e-13));
    CHECK_THAT(recovered.inclination, WithinAbs(elements.inclination, 1e-13));
    // The node is poorly defined for a tiny inclination, so compare with a matching tolerance.
    const double node_tolerance = 1e-12 / std::max(std::sin(elements.inclination), 1e-12) + 1e-13;
    CHECK_THAT(recovered.longitude_of_ascending_node, WithinAbs(elements.longitude_of_ascending_node, node_tolerance));
    CHECK_THAT(recovered.argument_of_periapsis + recovered.longitude_of_ascending_node,
               WithinAbs(elements.argument_of_periapsis + elements.longitude_of_ascending_node, 1e-11));
    CHECK_THAT(recovered.true_anomaly, WithinAbs(elements.true_anomaly, 1e-11));

    // Geometry: distance from the focus is p / (1 + e cos nu).
    const double p = elements.semi_major_axis * (1.0 - elements.eccentricity * elements.eccentricity);
    CHECK_THAT(state.position.norm(),
               WithinRel(p / (1.0 + elements.eccentricity * std::cos(elements.true_anomaly)), 1e-14));
}

TEST_CASE("the eccentricity vector points at periapsis and has length e", "[dynamics][kepler]") {
    const stf::OrbitalElements elements{0.387098 * au, 0.205630, 0.1223, 0.8435, 0.5083, 2.2};
    const stf::RelativeState state = stf::state_from_elements(gm_sun, elements);

    stf::OrbitalElements at_periapsis = elements;
    at_periapsis.true_anomaly = 0.0;
    const Vec3 towards_periapsis = stf::state_from_elements(gm_sun, at_periapsis).position.normalized();

    const Vec3 e = stf::eccentricity_vector(gm_sun, state);
    CHECK_THAT(e.norm(), WithinAbs(elements.eccentricity, 1e-14));
    CHECK((e.normalized() - towards_periapsis).norm() <= 1e-13);
}

TEST_CASE("Kepler propagation follows the orbit exactly", "[dynamics][kepler]") {
    const stf::OrbitalElements elements{0.387098 * au, 0.205630, 0.1223, 0.8435, 0.5083, 0.0};
    const stf::RelativeState periapsis = stf::state_from_elements(gm_sun, elements);
    const double period = stf::orbital_period(gm_sun, elements.semi_major_axis);
    const double a = elements.semi_major_axis;
    const double e = elements.eccentricity;

    SECTION("after one period the body is back where it started") {
        const stf::RelativeState later = stf::propagate_kepler(gm_sun, periapsis, period);
        CHECK((later.position - periapsis.position).norm() <= 1e-11 * a);
        CHECK((later.velocity - periapsis.velocity).norm() <= 1e-11 * periapsis.velocity.norm());
    }

    SECTION("half a period after periapsis it is at apoapsis") {
        const stf::RelativeState later = stf::propagate_kepler(gm_sun, periapsis, 0.5 * period);
        CHECK_THAT(later.position.norm(), WithinRel(a * (1.0 + e), 1e-12));
        CHECK((later.position.normalized() + periapsis.position.normalized()).norm() <= 1e-12);
    }

    SECTION("energy, angular momentum and eccentricity vector are constant along the orbit") {
        const double energy = 0.5 * periapsis.velocity.squaredNorm() - gm_sun / periapsis.position.norm();
        const Vec3 h = periapsis.position.cross(periapsis.velocity);
        const Vec3 ecc = stf::eccentricity_vector(gm_sun, periapsis);
        for (const double fraction : {0.1, 0.37, 0.5, 0.83, 2.6, -0.4}) {
            const stf::RelativeState s = stf::propagate_kepler(gm_sun, periapsis, fraction * period);
            CAPTURE(fraction);
            CHECK_THAT(0.5 * s.velocity.squaredNorm() - gm_sun / s.position.norm(), WithinRel(energy, 1e-12));
            CHECK((s.position.cross(s.velocity) - h).norm() <= 1e-12 * h.norm());
            CHECK((stf::eccentricity_vector(gm_sun, s) - ecc).norm() <= 1e-12);
        }
    }

    SECTION("propagating there and back is the identity") {
        const stf::RelativeState there = stf::propagate_kepler(gm_sun, periapsis, 0.31 * period);
        const stf::RelativeState back = stf::propagate_kepler(gm_sun, there, -0.31 * period);
        CHECK((back.position - periapsis.position).norm() <= 1e-11 * a);
    }
}

TEST_CASE("general relativity advances Mercury's perihelion by 43 arcseconds per century",
          "[dynamics][kepler][relativity]") {
    // Mercury's mean elements at J2000 (Standish & Williams, "Keplerian Elements for
    // Approximate Positions of the Major Planets").
    const double a = 0.38709927 * au;
    const double e = 0.20563593;
    const double mu = gm_sun + stf::constants::de440::gm_mercury;

    const double per_orbit = stf::periapsis_advance_per_orbit(mu, a, e);
    const double orbits_per_century = stf::constants::julian_century / stf::orbital_period(mu, a);
    const double arcseconds = per_orbit * orbits_per_century * (180.0 / pi) * 3600.0;
    CHECK_THAT(arcseconds, WithinAbs(42.98, 0.01));

    // In the PPN framework the advance scales with (2 + 2 gamma - beta) / 3.
    CHECK_THAT(stf::periapsis_advance_per_orbit(mu, a, e, {.beta = 1.0, .gamma = 0.0}),
               WithinRel(per_orbit / 3.0, 1e-14));
    CHECK_THAT(stf::periapsis_advance_per_orbit(mu, a, e, {.beta = 2.0, .gamma = 1.0}),
               WithinRel(per_orbit * 2.0 / 3.0, 1e-14));
    // Without relativity (c -> infinity) a Keplerian orbit does not precess.
    CHECK(stf::periapsis_advance_per_orbit(mu, a, e, {}, 0.0) == 0.0);
}
