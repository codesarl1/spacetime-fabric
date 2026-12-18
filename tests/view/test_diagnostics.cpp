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

#include <cmath>
#include <cstddef>
#include <string_view>

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::History;
using stf::OrbitalElements;
using stf::RelativeState;
using stf::Vec3;
using stf::view::ConservationSeries;
using stf::view::OrbitSeries;

namespace {

constexpr double pi = 3.141592653589793;
constexpr double arcseconds = 648'000.0 / pi; // per radian
constexpr double inverse_c2 = 1.0 / stf::constants::c2;

const double sun_gm = stf::find_body("sun")->gm;
const double mercury_gm = stf::find_body("mercury")->gm;

// Mercury's orbit, roughly.
OrbitalElements mercury_like() {
    return {.semi_major_axis = 5.790905e10,
            .eccentricity = 0.20563,
            .inclination = 0.12,
            .longitude_of_ascending_node = 0.84,
            .argument_of_periapsis = 0.5,
            .true_anomaly = 0.0};
}

// A two-body state: the heavy body at `origin`, moving with `drift`, the light one on the
// given orbit around it.
stf::State two_bodies(const RelativeState& relative, const Vec3& origin = Vec3(3.0e9, -1.0e9, 2.0e8),
                      const Vec3& drift = Vec3(120.0, -40.0, 9.0)) {
    stf::State state;
    state.add(origin, drift);
    state.add(origin + relative.position, drift + relative.velocity);
    return state;
}

int index_of(const stf::Scenario& scenario, std::string_view key) {
    return stf::view::find_body_index(scenario, key);
}

} // namespace

TEST_CASE("the conservation series is the history's diagnostics against time in days", "[view][diagnostics]") {
    History history(2, 16);
    const stf::State state = two_bodies({.position = Vec3(1.0e10, 0.0, 0.0), .velocity = Vec3(0.0, 1.0e4, 0.0)});
    for (int k = 0; k < 5; ++k) {
        history.push(43'200.0 * k, state,
                     {.energy_error = 1.0e-16 * k,
                      .momentum_error = -2.0e-17 * k,
                      .angular_momentum_error = 3.0e-18 * k,
                      .barycenter_drift = 0.25 * k,
                      .energy_change = -4.0e12 * k,
                      .momentum_change = 5.0e9 * k,
                      .angular_momentum_change = 6.0e18 * k});
    }
    ConservationSeries series;
    series.days = {9.0, 9.0, 9.0, 9.0, 9.0, 9.0, 9.0}; // what was there before is replaced
    stf::view::conservation_series(history, series);
    REQUIRE(series.size() == 5);
    REQUIRE(series.energy.size() == 5);
    REQUIRE(series.momentum.size() == 5);
    REQUIRE(series.angular_momentum.size() == 5);
    REQUIRE(series.barycenter.size() == 5);
    for (std::size_t i = 0; i < 5; ++i) {
        const auto k = static_cast<double>(i);
        CHECK(series.days[i] == 0.5 * k);
        CHECK(series.energy[i] == 1.0e-16 * k);
        CHECK(series.momentum[i] == -2.0e-17 * k);
        CHECK(series.angular_momentum[i] == 3.0e-18 * k);
        CHECK(series.barycenter[i] == 0.25 * k);
        CHECK(series.energy_change[i] == -4.0e12 * k);
        CHECK(series.momentum_change[i] == 5.0e9 * k);
        CHECK(series.angular_momentum_change[i] == 6.0e18 * k);
    }

    stf::view::conservation_series(History(2, 4), series);
    CHECK(series.size() == 0);
    CHECK(series.energy.empty());
}

TEST_CASE("a Keplerian orbit keeps its size, its shape and the direction of its periapsis", "[view][diagnostics]") {
    const double mu = sun_gm + mercury_gm;
    const OrbitalElements elements = mercury_like();
    const RelativeState start = stf::state_from_elements(mu, elements);
    const double period = stf::orbital_period(mu, elements.semi_major_axis);

    // Three orbits, 40 samples each.
    History history(2, 256);
    for (int k = 0; k <= 120; ++k) {
        const double time = period * k / 40.0;
        history.push(time, two_bodies(stf::propagate_kepler(mu, start, time)), {});
    }
    const std::vector<double> gm = {sun_gm, mercury_gm};
    OrbitSeries series;
    stf::view::orbit_series(history, gm, 1, 0, {}, 0.0, series);

    REQUIRE(series.size() == 121);
    CHECK_THAT(series.period, WithinRel(period, 1e-12));
    for (std::size_t i = 0; i < series.size(); ++i) {
        CHECK_THAT(series.days[i], WithinRel(period * static_cast<double>(i) / 40.0 / 86'400.0, 1e-12));
        CHECK_THAT(series.periapsis_turn[i], WithinAbs(0.0, 1e-5)); // arcseconds
        CHECK_THAT(series.semi_major_axis[i], WithinRel(elements.semi_major_axis, 1e-10));
        CHECK_THAT(series.eccentricity[i], WithinAbs(elements.eccentricity, 1e-10));
    }
    // Newton's gravity predicts no turn.
    CHECK(series.predicted_turn.empty());
    CHECK(series.predicted_rate == 0.0);

    // The orbit of the heavy body around the light one is the same orbit.
    OrbitSeries other_way;
    stf::view::orbit_series(history, gm, 0, 1, {}, 0.0, other_way);
    CHECK_THAT(other_way.period, WithinRel(period, 1e-12));
    CHECK_THAT(other_way.semi_major_axis[60], WithinRel(elements.semi_major_axis, 1e-10));
    CHECK_THAT(other_way.periapsis_turn[120], WithinAbs(0.0, 1e-5));
}

TEST_CASE("the turn of periapsis is measured in the direction of motion and counts whole turns",
          "[view][diagnostics]") {
    const double mu = sun_gm + mercury_gm;
    // The orbit seen from above its plane, or from below (the body then goes round the other
    // way in the coordinates); periapsis turning with the motion, or against it.
    const double inclination = GENERATE(0.12, 3.0, 1.4);
    const double turn_per_sample = GENERATE(0.02, -0.035, 0.31);
    CAPTURE(inclination, turn_per_sample);

    OrbitalElements elements = mercury_like();
    elements.inclination = inclination;
    History history(2, 512);
    const int samples = 400;
    for (int k = 0; k < samples; ++k) {
        OrbitalElements now = elements;
        now.argument_of_periapsis = elements.argument_of_periapsis + turn_per_sample * k;
        now.true_anomaly = 0.7 * k; // wherever the body is on its orbit
        history.push(1000.0 * k, two_bodies(stf::state_from_elements(mu, now)), {});
    }
    const std::vector<double> gm = {sun_gm, mercury_gm};
    OrbitSeries series;
    stf::view::orbit_series(history, gm, 1, 0, {}, 0.0, series);

    REQUIRE(series.size() == static_cast<std::size_t>(samples));
    CHECK(series.periapsis_turn[0] == 0.0);
    for (const std::size_t i : {std::size_t{1}, std::size_t{57}, std::size_t{399}}) {
        // 399 samples of 0.31 rad are nearly twenty whole turns.
        CHECK_THAT(series.periapsis_turn[i], WithinRel(turn_per_sample * static_cast<double>(i) * arcseconds, 1e-9));
        CHECK_THAT(series.eccentricity[i], WithinAbs(elements.eccentricity, 1e-12));
    }
}

TEST_CASE("the prediction for Mercury is the famous 43 arcseconds per century", "[view][diagnostics]") {
    const double mu = sun_gm + mercury_gm;
    const OrbitalElements elements = mercury_like();
    const double period = stf::orbital_period(mu, elements.semi_major_axis);
    History history(2, 16);
    for (int k = 0; k < 5; ++k) {
        const double time = 0.2 * period * k;
        history.push(time, two_bodies(stf::propagate_kepler(mu, stf::state_from_elements(mu, elements), time)), {});
    }
    const std::vector<double> gm = {sun_gm, mercury_gm};

    OrbitSeries series;
    stf::view::orbit_series(history, gm, 1, 0, {}, inverse_c2, series);
    const double per_century = series.predicted_rate * 36'525.0;
    CHECK_THAT(per_century, WithinAbs(42.98, 0.01));
    REQUIRE(series.predicted_turn.size() == 5);
    CHECK(series.predicted_turn[0] == 0.0);
    CHECK_THAT(series.predicted_turn[4], WithinRel(series.predicted_rate * 0.8 * period / 86'400.0, 1e-12));

    // It scales with the PPN parameters as (2 + 2 gamma - beta) / 3.
    stf::view::orbit_series(history, gm, 1, 0, {.beta = 1.5, .gamma = 0.25}, inverse_c2, series);
    CHECK_THAT(series.predicted_rate * 36'525.0, WithinRel(per_century * (2.0 + 0.5 - 1.5) / 3.0, 1e-12));
}

TEST_CASE("a body that is passing by has no period and no predicted turn", "[view][diagnostics]") {
    // Twice the speed of a circular orbit: well above escape speed.
    const double mu = sun_gm + mercury_gm;
    const double distance = 6.0e10;
    const double circular = std::sqrt(mu / distance);
    History history(2, 8);
    for (int k = 0; k < 3; ++k) {
        history.push(
            100.0 * k,
            two_bodies({.position = Vec3(distance, 1.0e7 * k, 0.0), .velocity = Vec3(0.0, 2.0 * circular, 0.0)}), {});
    }
    const std::vector<double> gm = {sun_gm, mercury_gm};
    OrbitSeries series;
    stf::view::orbit_series(history, gm, 1, 0, {}, inverse_c2, series);
    REQUIRE(series.size() == 3);
    CHECK(series.period == 0.0);
    CHECK(series.predicted_rate == 0.0);
    CHECK(series.predicted_turn.empty());
    CHECK(std::isnan(series.semi_major_axis[0]));
    CHECK(series.eccentricity[0] > 1.0);
    CHECK(std::isfinite(series.periapsis_turn[2]));
}

TEST_CASE("an orbit series of nothing is empty", "[view][diagnostics]") {
    const std::vector<double> gm = {sun_gm, mercury_gm};
    OrbitSeries series;
    series.days = {1.0, 2.0};
    series.periapsis_turn = {1.0, 2.0};
    series.predicted_turn = {1.0, 2.0};
    series.period = 5.0;

    SECTION("no history") {
        stf::view::orbit_series(History(2, 8), gm, 1, 0, {}, inverse_c2, series);
    }
    History history(2, 8);
    history.push(0.0, two_bodies({.position = Vec3(6.0e10, 0.0, 0.0), .velocity = Vec3(0.0, 4.0e4, 0.0)}), {});
    SECTION("a body around itself") {
        stf::view::orbit_series(history, gm, 1, 1, {}, inverse_c2, series);
    }
    SECTION("a body that is not there") {
        stf::view::orbit_series(history, gm, 2, 0, {}, inverse_c2, series);
    }
    SECTION("around a body that is not there") {
        stf::view::orbit_series(history, gm, 0, 7, {}, inverse_c2, series);
    }
    CHECK(series.size() == 0);
    CHECK(series.periapsis_turn.empty());
    CHECK(series.predicted_turn.empty());
    CHECK(series.semi_major_axis.empty());
    CHECK(series.eccentricity.empty());
    CHECK(series.period == 0.0);
}

TEST_CASE("a circular orbit, which has no periapsis, gives no turn", "[view][diagnostics]") {
    const double mu = sun_gm + mercury_gm;
    const double distance = 6.0e10;
    const double speed = std::sqrt(mu / distance);
    History history(2, 64);
    for (int k = 0; k < 40; ++k) {
        const double angle = 0.2 * k;
        history.push(100.0 * k,
                     two_bodies({.position = distance * Vec3(std::cos(angle), std::sin(angle), 0.0),
                                 .velocity = speed * Vec3(-std::sin(angle), std::cos(angle), 0.0)}),
                     {});
    }
    const std::vector<double> gm = {sun_gm, mercury_gm};
    OrbitSeries series;
    stf::view::orbit_series(history, gm, 1, 0, {}, 0.0, series);
    REQUIRE(series.size() == 40);
    for (std::size_t i = 0; i < series.size(); ++i) {
        CHECK(std::isfinite(series.periapsis_turn[i]));
        CHECK(series.eccentricity[i] < 1e-12);
    }
}

TEST_CASE("in the simulation, relativity turns the Moon's orbit as predicted and Newton's gravity does not",
          "[view][diagnostics]") {
    // The Earth and the Moon alone. General relativity turns the periapsis of their orbit by
    // 6 pi G (M + m) / (c^2 a (1 - e^2)) every orbit: 0.00004 arcseconds. The orbit through
    // the present state also swings a little within each orbit, so the turn is read after
    // whole orbits. Point masses: the Earth's shape turns the orbit ten thousand times
    // faster.
    const bool relativistic = GENERATE(true, false);
    CAPTURE(relativistic);
    stf::Simulation simulation(*stf::make_scenario("earth-moon"),
                               {.model = relativistic ? stf::GravityModel::relativistic : stf::GravityModel::newtonian,
                                .effects = {},
                                .history_capacity = 4096,
                                .history_stride = 1});
    const int earth = index_of(simulation.scenario(), "earth");
    const int moon = index_of(simulation.scenario(), "moon");
    REQUIRE(earth >= 0);
    REQUIRE(moon >= 0);

    // What general relativity predicts, whichever law is being simulated.
    OrbitSeries series;
    stf::view::orbit_series(simulation.history(), simulation.gm(), static_cast<std::size_t>(moon),
                            static_cast<std::size_t>(earth), {}, inverse_c2, series);
    const double period = series.period;
    const double predicted_rate = series.predicted_rate; // arcseconds per day
    CHECK_THAT(period / 86'400.0, WithinAbs(27.3, 0.6));
    CHECK_THAT(predicted_rate * period / 86'400.0, WithinRel(4.5e-5, 0.05));

    const int orbits = 3;
    const int steps = static_cast<int>(std::lround(orbits * period / simulation.step_size()));
    for (int i = 0; i < steps; ++i) {
        REQUIRE(simulation.step().converged);
    }
    stf::view::orbit_series(simulation.history(), simulation.gm(), static_cast<std::size_t>(moon),
                            static_cast<std::size_t>(earth), simulation.ppn(), relativistic ? inverse_c2 : 0.0, series);
    REQUIRE(series.size() == static_cast<std::size_t>(steps) + 1);
    const double turned = series.periapsis_turn.back();
    const double predicted = predicted_rate * (series.days.back() - series.days.front());
    INFO("periapsis turned " << turned << " arcseconds in " << orbits << " orbits; relativity predicts " << predicted);
    if (relativistic) {
        CHECK_THAT(turned, WithinRel(predicted, 0.03));
        REQUIRE(series.predicted_turn.size() == series.size());
        CHECK_THAT(series.predicted_turn.back(), WithinRel(predicted, 1e-9));
    } else {
        CHECK(std::abs(turned) < 0.01 * predicted);
        CHECK(series.predicted_turn.empty());
    }
}

TEST_CASE("each body's primary is the heavier body whose gravity varies most around it", "[view][diagnostics]") {
    const stf::Scenario scenario = *stf::make_scenario("solar-system");
    const auto primary = [&](std::string_view key) {
        return stf::view::primary_of(scenario.gm, scenario.state, static_cast<std::size_t>(index_of(scenario, key)));
    };
    CHECK(primary("sun") == -1);
    CHECK(primary("mercury") == index_of(scenario, "sun"));
    CHECK(primary("earth") == index_of(scenario, "sun"));
    CHECK(primary("jupiter") == index_of(scenario, "sun"));
    // The Sun pulls on the Moon twice as hard as the Earth does; the Moon still orbits the Earth.
    CHECK(primary("moon") == index_of(scenario, "earth"));
}

TEST_CASE("the orbit shown by default is the one in which relativity shows best", "[view][diagnostics]") {
    const auto choice = [](std::string_view key) {
        const stf::Scenario scenario = *stf::make_scenario(key);
        const stf::view::OrbitChoice orbit = stf::view::default_orbit(scenario.gm, scenario.state);
        // The default settings of a view of the scenario carry it.
        const stf::view::ViewSettings settings = stf::view::default_settings(scenario);
        CHECK(settings.orbit_body == orbit.body);
        CHECK(settings.orbit_around == orbit.around);
        return std::pair(orbit.body >= 0 ? std::string(scenario.bodies[static_cast<std::size_t>(orbit.body)].key) : "",
                         orbit.around >= 0 ? std::string(scenario.bodies[static_cast<std::size_t>(orbit.around)].key)
                                           : "");
    };
    CHECK(choice("earth-moon") == std::pair<std::string, std::string>("moon", "earth"));
    // The Earth swings around its barycentre with the Moon every month, which hides its slow turn.
    CHECK(choice("sun-earth-moon") == std::pair<std::string, std::string>("moon", "earth"));
    CHECK(choice("solar-system") == std::pair<std::string, std::string>("mercury", "sun"));

    // A single body, or two that are flying apart: nothing is in orbit.
    stf::State alone;
    alone.add(Vec3::Zero(), Vec3::Zero());
    CHECK(stf::view::default_orbit(std::vector<double>{sun_gm}, alone) == stf::view::OrbitChoice{});
    const stf::State apart = two_bodies({.position = Vec3(6.0e10, 0.0, 0.0), .velocity = Vec3(0.0, 2.0e5, 0.0)});
    CHECK(stf::view::default_orbit(std::vector<double>{sun_gm, mercury_gm}, apart) == stf::view::OrbitChoice{});
}
