// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The turning of orbits beyond the solar system, against what has been measured.
//
// Each binary is started as its scenario has it, integrated with the post-Newtonian equations
// of motion from one closest approach to a later one, and the angle by which the direction
// of closest approach has turned is compared with the rate found by timing the pulsar or by
// following the star. The measured rates share nothing with this program but the masses and
// the orbit's period and eccentricity.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;

namespace {

constexpr double year = stf::constants::julian_year;
constexpr double degrees = 180.0 / std::numbers::pi;

// The first two bodies of a scenario, alone.
struct Pair {
    std::vector<double> gm;
    stf::State state;
    double time = 0.0;

    [[nodiscard]] stf::RelativeState relative() const {
        return {.position = state.position[1] - state.position[0], .velocity = state.velocity[1] - state.velocity[0]};
    }
    // Negative while the two approach each other.
    [[nodiscard]] double radial_rate() const {
        const stf::RelativeState now = relative();
        return now.position.dot(now.velocity);
    }
};

Pair pair_of(const stf::Scenario& scenario) {
    Pair pair{.gm = {scenario.gm[0], scenario.gm[1]}, .state = {}};
    pair.state.add(scenario.state.position[0], scenario.state.velocity[0]);
    pair.state.add(scenario.state.position[1], scenario.state.velocity[1]);
    return pair;
}

struct Turning {
    double per_orbit = 0.0; ///< [rad], in the direction of motion
    double period = 0.0;    ///< [s], from one closest approach to the next
};

// Integrates the pair from where it is to its next closest approach and from there through
// `orbits` more, in steps of a `steps_per_orbit`-th of its Kepler period. Each closest
// approach is located to rounding (by bisection on the length of the last step), so the
// measurement does not rely on osculating elements, which wobble within each revolution.
Turning measured_turning(const stf::Scenario& scenario, stf::ForceModel& force, int orbits, int steps_per_orbit) {
    Pair pair = pair_of(scenario);
    const double mu = pair.gm[0] + pair.gm[1];
    const double dt =
        stf::orbital_period(mu, stf::elements_from_state(mu, pair.relative()).semi_major_axis) / steps_per_orbit;
    stf::GaussLegendre integrator(4);
    const auto step = [&](Pair& which, double length) {
        REQUIRE(integrator.step(force, which.gm, which.state, length).converged);
        which.time += length;
    };
    const auto to_closest_approach = [&] {
        for (int taken = 0; pair.radial_rate() >= 0.0; ++taken) { // on the way out: on to where they turn back
            REQUIRE(taken < 2 * steps_per_orbit);
            step(pair, dt);
        }
        Pair before = pair;
        for (int taken = 0; pair.radial_rate() < 0.0; ++taken) {
            REQUIRE(taken < 2 * steps_per_orbit);
            before = pair;
            step(pair, dt);
        }
        double low = 0.0;
        double high = dt;
        for (int iteration = 0; iteration < 60; ++iteration) {
            const double length = 0.5 * (low + high);
            pair = before;
            step(pair, length);
            (pair.radial_rate() < 0.0 ? low : high) = length;
        }
    };

    to_closest_approach();
    const Vec3 first = pair.relative().position;
    const double started = pair.time;
    for (int orbit = 0; orbit < orbits; ++orbit) {
        step(pair, dt); // off the closest approach, outwards
        to_closest_approach();
    }
    const stf::RelativeState last = pair.relative();
    const Vec3 normal = last.position.cross(last.velocity).normalized();
    return {.per_orbit = std::atan2(first.cross(last.position).dot(normal), first.dot(last.position)) / orbits,
            .period = (pair.time - started) / orbits};
}

// What the first post-Newtonian formula gives for the scenario's first two bodies [rad per
// orbit], with Kepler's orbit through where they are.
double formula(const stf::Scenario& scenario) {
    const double mu = scenario.gm[0] + scenario.gm[1];
    const stf::OrbitalElements orbit = stf::elements_from_state(mu, stf::relative_state(scenario, 1, 0));
    return stf::periapsis_advance_per_orbit(mu, orbit.semi_major_axis, orbit.eccentricity);
}

// The same for an orbit given by its period [s] and eccentricity as they are measured:
// 3 (2 pi / P)^(5/3) (GM / c^3)^(2/3) / (1 - e^2) per unit of time, the form in which those
// who time pulsars write it.
double formula(const stf::Scenario& scenario, double period, double eccentricity) {
    const double mu = scenario.gm[0] + scenario.gm[1];
    const double c = stf::constants::c;
    const double mean_motion = 2.0 * std::numbers::pi / period;
    return 3.0 * std::pow(mean_motion, 5.0 / 3.0) * std::pow(mu / (c * c * c), 2.0 / 3.0) /
           (1.0 - eccentricity * eccentricity) * period;
}

} // namespace

TEST_CASE("the Hulse-Taylor pulsar's orbit turns at the rate its timing shows", "[integration][systems][relativity]") {
    const stf::Scenario scenario = *stf::make_scenario("hulse-taylor");
    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    const Turning turning = measured_turning(scenario, force, 20, 4000);
    const double per_year = turning.per_orbit * degrees * year / turning.period;
    INFO("measured " << per_year << " degrees a year; from one closest approach to the next "
                     << turning.period / 86'400.0 << " d");

    // Weisberg & Huang 2016: 4.226585(4) degrees a year. The masses are published to four
    // digits (1.438 and 1.390 solar masses), which leaves the rate uncertain by 3 parts in
    // 10 000: it goes as their sum to the power 2/3.
    CHECK_THAT(per_year, WithinRel(4.226585, 3e-4));
    // The orbit takes the time that is measured, 0.322997448918 days, to a part in a hundred
    // million: it was started on the orbit that has that period under these equations.
    const double period = 0.322997448918 * 86'400.0;
    CHECK_THAT(turning.period, WithinRel(period, 1e-8));
    // And the formula of the first post-Newtonian order, in the measured period and
    // eccentricity, agrees with the integration to what the next order would add.
    CHECK_THAT(turning.per_orbit, WithinRel(formula(scenario, period, 0.6171340), 3e-5));
    CHECK_THAT(formula(scenario, period, 0.6171340) * degrees * year / period, WithinAbs(4.22623, 1e-5));

    // Newton's gravity leaves the orbit where it is.
    stf::NewtonianGravity newton(&stf::kernels::reference());
    CHECK(std::abs(measured_turning(scenario, newton, 5, 4000).per_orbit) < 1.0e-12);
}

TEST_CASE("the double pulsar's orbit turns at the rate its timing shows", "[integration][systems][relativity]") {
    const stf::Scenario scenario = *stf::make_scenario("double-pulsar");
    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    const Turning turning = measured_turning(scenario, force, 20, 2000);
    const double per_year = turning.per_orbit * degrees * year / turning.period;
    INFO("measured " << per_year << " degrees a year; from one closest approach to the next "
                     << turning.period / 86'400.0 << " d");

    // Kramer et al. 2021: 16.899323(13) degrees a year, with masses known to six digits. Of
    // that, the next order and the spin of pulsar A take away 0.00004, which is not modelled.
    CHECK_THAT(per_year, WithinRel(16.899323, 5e-5));
    const double period = 0.1022515592973 * 86'400.0;
    CHECK_THAT(turning.period, WithinRel(period, 1e-8));
    CHECK_THAT(turning.per_orbit, WithinRel(formula(scenario, period, 0.087777023), 5e-5));
    // The formula alone, with these masses: 16.89937, as the paper has it for first order.
    CHECK_THAT(formula(scenario, period, 0.087777023) * degrees * year / period, WithinAbs(16.89937, 1e-5));
}

TEST_CASE("the star S2 turns its orbit around the black hole by 12 arcminutes a round",
          "[integration][systems][relativity]") {
    const stf::Scenario scenario = *stf::make_scenario("sgr-a-star");
    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    const Turning turning = measured_turning(scenario, force, 2, 40'000);
    const double arcminutes = turning.per_orbit * degrees * 60.0;
    INFO("measured " << arcminutes << " arcminutes per orbit of " << turning.period / year << " years");

    // GRAVITY Collaboration 2020 and 2022: the turning that general relativity predicts,
    // 12.1 arcminutes per orbit, is there to within 0.997 +- 0.144 times.
    CHECK_THAT(arcminutes, WithinAbs(12.1 * 0.997, 12.1 * 0.144));
    CHECK_THAT(arcminutes, WithinAbs(12.2, 0.05));
    CHECK_THAT(turning.per_orbit, WithinRel(formula(scenario), 2e-3));
    CHECK_THAT(turning.period / year, WithinAbs(16.045, 0.005));
}

TEST_CASE("orbits in weaker fields turn as the formula says", "[integration][systems][relativity]") {
    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    // A star around a black hole at the distance of Mars from the Sun: a third of an
    // arcsecond per orbit. Cygnus X-1: ten arcseconds.
    const stf::Scenario dark = *stf::make_scenario("gaia-bh1");
    const Turning wide = measured_turning(dark, force, 3, 4000);
    CHECK_THAT(wide.per_orbit, WithinRel(formula(dark), 1e-4));
    CHECK_THAT(wide.per_orbit * degrees * 3600.0, WithinAbs(0.36, 0.01));
    CHECK_THAT(wide.period / 86'400.0, WithinRel(185.59, 1e-9));

    const stf::Scenario swan = *stf::make_scenario("cygnus-x1");
    const Turning close = measured_turning(swan, force, 3, 4000);
    CHECK_THAT(close.per_orbit, WithinRel(formula(swan), 1e-4));
    CHECK_THAT(close.per_orbit * degrees * 3600.0, WithinAbs(9.7, 0.1));
    CHECK_THAT(close.period / 86'400.0, WithinRel(5.599829, 1e-9));
}

TEST_CASE("OJ 287 is beyond what the first post-Newtonian equations can vouch for",
          "[integration][systems][relativity]") {
    const stf::Scenario scenario = *stf::make_scenario("oj-287");
    stf::PostNewtonianGravity force({}, stf::constants::c, &stf::kernels::reference());
    const Turning turning = measured_turning(scenario, force, 3, 20'000);
    const double per_orbit = turning.per_orbit * degrees;
    INFO("measured " << per_orbit << " degrees per orbit of " << turning.period / year << " years");

    // The formula of first order says 29.8 degrees; the equations of first order, integrated,
    // give 34.8, since at a quarter of the speed of light what the formula leaves out is not
    // small; and the model fitted to the quasar's outbursts, which goes several orders
    // further and includes the spin of the larger hole, has 38.62 (Dey et al. 2018). The
    // scenario's description says what this program gives.
    const double period = 12.062 * year / 1.306;
    CHECK_THAT(formula(scenario, period, 0.657) * degrees, WithinAbs(29.80, 0.01));
    CHECK(per_orbit > 30.0);
    CHECK(per_orbit < 38.62);
    CHECK_THAT(per_orbit, WithinAbs(34.8, 0.2));
    // The period is the one given, 9.236 years, to a part in a thousand: here what the
    // closed form of the orbit leaves out shows.
    CHECK_THAT(turning.period, WithinRel(period, 1e-3));
    CHECK(std::abs(turning.period / period - 1.0) > 1e-4);
}
