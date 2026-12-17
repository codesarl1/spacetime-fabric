// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The missions among the built-in scenarios: from where JPL has each spacecraft at the start,
// gravity alone takes it to near where JPL has it later.
//
// Nearly, not exactly: the spacecraft fired their thrusters a little now and then, the planets
// are points (no flattening, and those with moons stand for their whole system), and sunlight
// pushes. The limits are what the simulation reaches, measured, with some room; each scenario's
// description gives them in round numbers.

#include <catch2/catch_test_macros.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string_view>

import stf.core;
import stf.scenario;
import stf.sim;

namespace {

constexpr double km = 1000.0;

struct Check {
    std::string_view scenario;
    std::string_view craft;
    double jd;                  // when it is checked (TDB)
    double within;              // how near JPL's position it has to be then [m]
    std::string_view near = {}; // the body it passes, if it does by then, and how near it comes to it [m]
    double nearest_from = 0.0;
    double nearest_to = 0.0;
    std::string_view also = {}; // another spacecraft in the same scenario, and how near it has to be
    double also_within = 0.0;
};

std::size_t index_of(const stf::Simulation& simulation, std::string_view key) {
    const auto bodies = simulation.bodies();
    const auto found = std::ranges::find(bodies, key, &stf::BodyInfo::key);
    REQUIRE(found != bodies.end());
    return static_cast<std::size_t>(found - bodies.begin());
}

// Runs the scenario to the instant of the check: where the spacecraft is then, against JPL,
// and how near it came to the body it passed.
void check_mission(const Check& check) {
    CAPTURE(check.scenario, check.craft);
    auto scenario = stf::make_scenario(check.scenario);
    REQUIRE(scenario.has_value());
    stf::Simulation simulation(std::move(*scenario));
    const std::size_t craft = index_of(simulation, check.craft);
    CHECK(simulation.gm()[craft] == 0.0);
    const std::size_t near = index_of(simulation, check.near.empty() ? check.craft : check.near);

    // The nearest of the steps, which are short there; the last step is cut to land on the instant.
    const double target = (check.jd - simulation.scenario().epoch_jd_tdb) * stf::constants::day;
    const double step = simulation.step_size();
    double nearest = std::numeric_limits<double>::infinity();
    while (target - simulation.time() > 1.0e-6) {
        simulation.set_step_size(std::min(step, target - simulation.time()));
        REQUIRE(simulation.step().converged);
        nearest = std::min(nearest, (simulation.state().position[craft] - simulation.state().position[near]).norm());
    }
    const stf::EphemerisRecord* jpl = stf::reference_ephemeris(check.craft)->at(check.jd);
    REQUIRE(jpl != nullptr);
    const double off = (simulation.state().position[craft] - jpl->position).norm();
    CAPTURE(off / km, nearest / km);
    CHECK(off < check.within);
    if (!check.also.empty()) {
        const std::size_t other = index_of(simulation, check.also);
        const stf::EphemerisRecord* also = stf::reference_ephemeris(check.also)->at(check.jd);
        REQUIRE(also != nullptr);
        const double also_off = (simulation.state().position[other] - also->position).norm();
        CAPTURE(also_off / km);
        CHECK(also_off < check.also_within);
    }
    if (!check.near.empty()) {
        CHECK(nearest > check.nearest_from);
        CHECK(nearest < check.nearest_to);
    }
}

} // namespace

// Heights of the passes from NASA and ISRO, from the centre of what was passed: the radius
// added to the height above the surface (or the clouds).

TEST_CASE("Voyager 1 passes Jupiter as it did (349,000 km) and goes on to near where it went",
          "[integration][jpl][missions]") {
    check_mission(
        {"voyager-1-jupiter", "voyager-1", 2'443'964.5, 45'000.0 * km, "jupiter", 340'000.0 * km, 360'000.0 * km});
}

TEST_CASE("Voyager 2 passes Saturn as it did (161,000 km)", "[integration][jpl][missions]") {
    check_mission(
        {"voyager-2-saturn", "voyager-2", 2'444'878.5, 75'000.0 * km, "saturn", 155'000.0 * km, 167'000.0 * km});
}

TEST_CASE("the Voyagers leave the solar system as they did", "[integration][jpl][missions]") {
    // Ten years on, some 10 billion kilometres out (to 2026 it is 2.4 and 1.4 million km).
    check_mission({.scenario = "voyagers-leaving",
                   .craft = "voyager-1",
                   .jd = 2'451'545.0,
                   .within = 270'000.0 * km,
                   .also = "voyager-2",
                   .also_within = 65'000.0 * km});
}

TEST_CASE("Pioneer 10 passes Jupiter as it did (204,000 km)", "[integration][jpl][missions]") {
    check_mission(
        {"pioneer-10-jupiter", "pioneer-10", 2'442'062.5, 60'000.0 * km, "jupiter", 195'000.0 * km, 210'000.0 * km});
}

TEST_CASE("New Horizons passes Pluto and Charon as it did", "[integration][jpl][missions]") {
    // From the point Pluto and Charon circle, 2,100 km from Pluto's centre: not as simply
    // compared with the 13,700 km from Pluto's centre it passed at.
    check_mission(
        {"new-horizons-pluto", "new-horizons", 2'457'249.5, 3'500.0 * km, "pluto", 14'000.0 * km, 17'000.0 * km});
}

TEST_CASE("Cassini passes the Earth near as low as it did (7,542 km)", "[integration][jpl][missions]") {
    check_mission({"cassini-earth", "cassini", 2'451'436.5, 170'000.0 * km, "earth", 7'300.0 * km, 7'700.0 * km});
}

TEST_CASE("Juno passes the Earth as low as it did (6,930 km)", "[integration][jpl][missions]") {
    check_mission({"juno-earth", "juno", 2'456'611.5, 70'000.0 * km, "earth", 6'850.0 * km, 7'050.0 * km});
}

TEST_CASE("Parker Solar Probe passes Venus as low as it did (6,430 km)", "[integration][jpl][missions]") {
    check_mission(
        {"parker-solar-probe", "parker-solar-probe", 2'460'690.5, 43'000.0 * km, "venus", 6'300.0 * km, 6'550.0 * km});
}

TEST_CASE("Parker Solar Probe comes as near the Sun as it did (6.9 million km)", "[integration][jpl][missions]") {
    check_mission(
        {"parker-solar-probe", "parker-solar-probe", 2'460'690.5, 43'000.0 * km, "sun", 6.8e6 * km, 7.0e6 * km});
}

TEST_CASE("Mangalyaan comes to Mars as it did", "[integration][jpl][missions]") {
    check_mission({"mangalyaan-mars", "mangalyaan", 2'456'923.5, 5'100.0 * km});
}

TEST_CASE("Chandrayaan-1 circles the Moon some 200 km up as it does", "[integration][jpl][missions]") {
    check_mission(
        {"chandrayaan-1-moon", "chandrayaan-1", 2'457'579.5, 1'000.0 * km, "moon", 1'880.0 * km, 1'990.0 * km});
}

TEST_CASE("Chandrayaan-2, Chandrayaan-3 and Artemis I come to the Moon as they did", "[integration][jpl][missions]") {
    check_mission({"chandrayaan-2-moon", "chandrayaan-2", 2'458'715.625, 2'800.0 * km});
    check_mission({"chandrayaan-3-moon", "chandrayaan-3", 2'460'162.0, 350.0 * km});
    check_mission({"artemis-1-moon", "artemis-1", 2'459'905.0, 110.0 * km});
}
