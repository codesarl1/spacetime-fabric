// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The scenarios beyond the solar system, against numbers worked out independently: a table
// computed from the same published elements by a separate program (Python, sharing no code
// with this project: plain Kepler formulas, and for the close binaries the post-Newtonian
// relations solved the other way round, by Newton's method), and figures quoted in the
// papers themselves.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.scenario;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Scenario;
using stf::Vec3;

namespace {

constexpr double au = stf::constants::au;
constexpr double year = stf::constants::julian_year;
constexpr double day = stf::constants::day;
constexpr double solar_mass = 1.3271244e20; // G times it, as the IAU defines the unit

constexpr std::array<std::string_view, 8> systems = {"sgr-a-star",    "alpha-centauri", "proxima",   "hulse-taylor",
                                                     "double-pulsar", "gaia-bh1",       "cygnus-x1", "oj-287"};

std::size_t index_of(const Scenario& scenario, std::string_view key) {
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        if (scenario.bodies[i].key == key) {
            return i;
        }
    }
    FAIL("the scenario " << scenario.key << " has no body " << key);
    return 0;
}

// A body as seen from the first body of its scenario [m, m/s], from the independent program.
struct Reference {
    std::string_view scenario;
    std::string_view body;
    std::array<double, 3> position;
    std::array<double, 3> velocity;
    /// How closely the two programs can agree. For the close binaries each solves the
    /// post-Newtonian relations its own way, and the two ways differ by what those relations
    /// leave out: the square of GM/(a c^2), over the eccentricity. That is 1e-9 at most, but
    /// for the black holes of OJ 287, where GM/(a c^2) is 0.016.
    double agreement = 1.0e-9;
};

constexpr std::array<Reference, 13> reference = {{
    {"sgr-a-star",
     "s2",
     {-291547974096886.25, 0.578125, 0.015625},
     {-8.250935934484005e-09, -475493.1874242117, 1.4551915228366852e-11}},
    {"sgr-a-star",
     "s29",
     {-253011850493182, 50489716093024.672, 501185765948629.38},
     {544373.8675167301, -242554.22669010042, -713804.71743945777}},
    {"sgr-a-star",
     "s38",
     {-59276408738689.391, -268495260768909.34, 132243270985662.17},
     {280515.4559291203, -609436.76526259037, -238677.28043192608}},
    {"sgr-a-star",
     "s55",
     {45097379610753.828, -69586887906502.203, 31904785145047.656},
     {2566563.8084907457, -1192189.7159432045, -645636.15247485286}},
    {"alpha-centauri",
     "alpha-cen-b",
     {-5213481206237.7441, 644410510153.34375, 0},
     {-1249.0221799878032, -4815.797631737134, 5.6843418860808015e-14}},
    {"alpha-centauri",
     "proxima",
     {-57546292830443.266, 1897880440309795, 384421425732341.5},
     {-336.04337125146105, -2223.2801052277109, 137.66663817582156}},
    {"proxima", "proxima-b", {2863073417.9631672, -6634547265.4561005, 0}, {43224.048857595422, 19650.185597217092, 0}},
    {"proxima", "proxima-d", {4196555762.7808619, 70265519.48466301, 0}, {-2883.0257162952694, 62918.2837984734, 0}},
    {"hulse-taylor", "companion", {-3151835712.568048, 0, 0}, {0, -213518.7530525719, 0}},
    {"double-pulsar", "pulsar-b", {-955967488.14070237, 0, 0}, {0, -572380.82024564862, 0}},
    {"gaia-bh1", "star", {-303143097347.35956, 0, 0}, {0, -50355.201880981433, 0}},
    {"cygnus-x1", "black-hole", {-37190691681.679817, 0, 0}, {0, -465144.71729005774, 0}, 3.0e-9},
    {"oj-287", "secondary", {-2819274456266813, 0, 0}, {0, -16899996.828370411, 0}, 3.0e-3},
}};

// The Kepler orbit of body `body` about body `around` through where the two are.
stf::OrbitalElements orbit_of(const Scenario& scenario, std::size_t body, std::size_t around) {
    return stf::elements_from_state(scenario.gm[body] + scenario.gm[around],
                                    stf::relative_state(scenario, body, around));
}

double period_of(const Scenario& scenario, std::size_t body, std::size_t around) {
    return stf::orbital_period(scenario.gm[body] + scenario.gm[around],
                               orbit_of(scenario, body, around).semi_major_axis);
}

} // namespace

TEST_CASE("the scenarios beyond the solar system can all be built", "[scenario][systems]") {
    const auto catalogue = stf::scenario_catalogue();
    REQUIRE(catalogue.size() == 26);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(catalogue[i].group == "Solar system");
    }
    for (std::size_t i = 4; i < 18; ++i) {
        CHECK(catalogue[i].group == "Spacecraft");
    }
    for (std::size_t i = 0; i < systems.size(); ++i) {
        const stf::ScenarioInfo& info = catalogue[18 + i];
        CAPTURE(info.key);
        CHECK(info.key == systems[i]);
        CHECK(info.group == "Stars, pulsars and black holes");
        CHECK_FALSE(info.source.empty());
        const auto scenario = stf::make_scenario(info.key);
        REQUIRE(scenario.has_value());
        CHECK(scenario->key == info.key);
        CHECK(scenario->name == info.name);
        CHECK(scenario->description == info.description);
        CHECK(scenario->source == info.source);
        CHECK(scenario->description.size() > 100);
        CHECK(scenario->bodies.size() >= 2);
        CHECK(scenario->gm.size() == scenario->bodies.size());
        CHECK(scenario->state.size() == scenario->bodies.size());
        CHECK(scenario->suggested_step > 0.0);
        CHECK(scenario->epoch_jd_tdb > 2'440'000.0);
        CHECK(scenario->epoch_jd_tdb < 2'470'000.0);
        CHECK(scenario->framed <= scenario->bodies.size());
        for (std::size_t body = 0; body < scenario->bodies.size(); ++body) {
            CAPTURE(body);
            CHECK(scenario->gm[body] == scenario->bodies[body].gm);
            CHECK_FALSE(scenario->bodies[body].key.empty());
            CHECK_FALSE(scenario->bodies[body].name.empty());
            CHECK(scenario->state.position[body].allFinite());
            CHECK(scenario->state.velocity[body].allFinite());
            for (std::size_t other = 0; other < body; ++other) {
                CHECK(scenario->bodies[other].key != scenario->bodies[body].key);
                // No two start inside each other.
                CHECK((scenario->state.position[body] - scenario->state.position[other]).norm() >
                      scenario->bodies[body].radius + scenario->bodies[other].radius);
            }
        }
        // The centre of mass is at rest at the origin: moving it there again changes nothing.
        stf::State again = scenario->state;
        stf::move_to_barycenter(scenario->gm, again);
        const double size = (scenario->state.position[1] - scenario->state.position[0]).norm();
        const double speed = (scenario->state.velocity[1] - scenario->state.velocity[0]).norm();
        for (std::size_t body = 0; body < scenario->bodies.size(); ++body) {
            CHECK((again.position[body] - scenario->state.position[body]).norm() < 1.0e-9 * size);
            CHECK((again.velocity[body] - scenario->state.velocity[body]).norm() < 1.0e-9 * speed);
        }
        // Each can be written as text and read back the same.
        const auto read = stf::parse_scenario(stf::format_scenario(*scenario));
        REQUIRE(read.has_value());
        CHECK(read->source == scenario->source);
        CHECK(read->framed == scenario->framed);
        CHECK(read->state.position[1] == scenario->state.position[1]);
        CHECK(read->bodies[0].kind == scenario->bodies[0].kind);
    }
    // The solar system's say where their numbers are from as well.
    CHECK_THAT(std::string(catalogue[0].source), ContainsSubstring("JPL"));
    CHECK(stf::make_scenario("earth-moon")->source == catalogue[0].source);
    CHECK(stf::make_scenario("earth-moon")->framed == 0);
}

TEST_CASE("every scenario has a step and a pace that suit it", "[scenario][systems][pace]") {
    const double hour = 3600.0;
    struct Suited {
        std::string_view key;
        double step;   // [s]
        double pace;   // [simulated s per s]
        double period; // of the quickest orbit in its first view [s]
    };
    for (const Suited& expected :
         {Suited{"earth-moon", hour, day, 27.3 * day}, Suited{"sun-earth-moon", hour, day, 27.3 * day},
          Suited{"inner-planets", hour, day, 27.3 * day}, Suited{"solar-system", hour, day, 27.3 * day},
          Suited{"sgr-a-star", 5.0 * day, year, 16.05 * year},
          Suited{"alpha-centauri", 100.0 * day, 5.0 * year, 79.76 * year},
          Suited{"proxima", 600.0, 6.0 * hour, 5.122 * day}, Suited{"hulse-taylor", 60.0, 1800.0, 0.322997 * day},
          Suited{"double-pulsar", 10.0, 300.0, 0.102252 * day}, Suited{"gaia-bh1", 0.5 * day, 10.0 * day, 185.59 * day},
          Suited{"cygnus-x1", 900.0, 6.0 * hour, 5.5998 * day},
          Suited{"oj-287", 10.0 * day, 100.0 * day, 9.236 * year}}) {
        CAPTURE(expected.key);
        const Scenario scenario = *stf::make_scenario(expected.key);
        CHECK(scenario.suggested_step == expected.step);
        CHECK(scenario.suggested_step == stf::suggest_step(scenario.gm, scenario.state));
        CHECK(stf::suggest_pace(scenario) == expected.pace);
        // Its quickest orbit takes between a quarter and a whole minute to watch, in
        // hundreds to thousands of steps.
        CHECK(expected.period / expected.pace > 14.0);
        CHECK(expected.period / expected.pace < 45.0);
        CHECK(expected.period / scenario.suggested_step > 250.0);
        CHECK(expected.period / scenario.suggested_step < 6000.0);
    }

    // The pace is that of the bodies of the first view. Among all the stars around the black
    // hole of the Milky Way the quickest is S55, with 12 years to S2's 16.
    Scenario centre = *stf::make_scenario("sgr-a-star");
    REQUIRE(centre.framed == 2);
    centre.framed = 0;
    CHECK(stf::suggest_pace(centre) == 100.0 * day);
    centre.framed = 9; // more than there are: all
    CHECK(stf::suggest_pace(centre) == 100.0 * day);

    // Two bodies that do not hold each other: the time a circle at their distance would take.
    Scenario passing = *stf::make_scenario("earth-moon");
    stf::scale_relative_velocity(passing, 1, 0, 3.0);
    CHECK(stf::suggest_pace(passing) == day); // 29 days for a circle at the Moon's distance then
    // A single body, or bodies without mass: a day a second, for want of anything that orbits.
    Scenario alone = *stf::make_scenario("earth-moon");
    stf::remove_body(alone, 1);
    CHECK(stf::suggest_pace(alone) == day);
    Scenario dust = *stf::make_scenario("earth-moon");
    stf::set_gm(dust, 0, 0.0);
    stf::set_gm(dust, 1, 0.0);
    CHECK(stf::suggest_pace(dust) == day);

    // Steps longer than a day, for pairs that take decades: 1, 2 or 5 times a power of ten
    // days, a five-hundredth of the time a circle at their distance takes at most.
    stf::State wide;
    wide.add(Vec3::Zero(), Vec3::Zero());
    wide.add(Vec3(30.0 * au, 0.0, 0.0), Vec3::Zero());
    const std::array<double, 2> suns = {solar_mass, 0.0};
    const double circle = 2.0 * std::numbers::pi * std::sqrt(std::pow(30.0 * au, 3) / solar_mass); // 164 years
    CHECK(stf::suggest_step(suns, wide) == 100.0 * day);
    CHECK(circle / 500.0 > 100.0 * day);
    CHECK(circle / 500.0 < 200.0 * day);
    wide.position.set(1, Vec3(50.0 * au, 0.0, 0.0)); // 354 years: 258 days a step at most
    CHECK(stf::suggest_step(suns, wide) == 200.0 * day);
    wide.position.set(1, Vec3(100.0 * au, 0.0, 0.0)); // 1000 years: 730 days
    CHECK(stf::suggest_step(suns, wide) == 500.0 * day);
    wide.position.set(1, Vec3(39.0 * au, 0.0, 0.0)); // 244 years: 178 days, which is not yet 200
    CHECK(stf::suggest_step(suns, wide) == 100.0 * day);
    wide.position.set(1, Vec3(73.0 * au, 0.0, 0.0)); // 624 years: 456 days, which is not yet 500
    CHECK(stf::suggest_step(suns, wide) == 200.0 * day);
    wide.position.set(1, Vec3(3.0 * au, 0.0, 0.0)); // 5.2 years: 3.8 days
    CHECK(stf::suggest_step(suns, wide) == 2.0 * day);
    wide.position.set(1, Vec3(1.9 * au, 0.0, 0.0)); // 2.6 years: 1.9 days, and below two days the steps are of a day
    CHECK(stf::suggest_step(suns, wide) == day);
}

TEST_CASE("the systems are where an independent program puts them", "[scenario][systems]") {
    for (const Reference& expected : reference) {
        CAPTURE(expected.scenario, expected.body);
        const Scenario scenario = *stf::make_scenario(expected.scenario);
        const stf::RelativeState relative = stf::relative_state(scenario, index_of(scenario, expected.body), 0);
        const Vec3 position(expected.position[0], expected.position[1], expected.position[2]);
        const Vec3 velocity(expected.velocity[0], expected.velocity[1], expected.velocity[2]);
        CHECK((relative.position - position).norm() < expected.agreement * position.norm());
        CHECK((relative.velocity - velocity).norm() < expected.agreement * velocity.norm());
    }
}

TEST_CASE("the kinds, masses and sizes of the bodies are those published", "[scenario][systems]") {
    using stf::BodyKind;
    const Scenario centre = *stf::make_scenario("sgr-a-star");
    REQUIRE(centre.bodies.size() == 5);
    CHECK(centre.bodies[0].name == "Sagittarius A*");
    CHECK(centre.bodies[0].kind == BodyKind::black_hole);
    CHECK_THAT(centre.gm[0], WithinRel(4.297e6 * solar_mass, 1e-12));
    // Its horizon: GM/c^2 in the coordinates of the equations of motion, 6.3 million km,
    // which is half of the 12.7 million km (0.085 au) usually quoted for its radius.
    CHECK_THAT(centre.bodies[0].radius, WithinRel(0.5 * 0.0848 * au, 2e-3));
    CHECK(centre.bodies[1].kind == BodyKind::star);
    CHECK_THAT(centre.gm[1], WithinRel(13.6 * solar_mass, 1e-12));
    for (const std::size_t test_particle : {2U, 3U, 4U}) {
        CHECK(centre.gm[test_particle] == 0.0);
    }
    CHECK(centre.framed == 2); // the first view is of the hole and S2

    const Scenario neighbours = *stf::make_scenario("alpha-centauri");
    REQUIRE(neighbours.bodies.size() == 3);
    CHECK_THAT(neighbours.gm[0] / solar_mass, WithinRel(1.0788, 1e-12));
    CHECK_THAT(neighbours.gm[1] / solar_mass, WithinRel(0.9092, 1e-12));
    CHECK_THAT(neighbours.gm[2] / solar_mass, WithinRel(0.1221, 1e-12));
    CHECK_THAT(neighbours.bodies[0].radius, WithinRel(1.2175 * 6.957e8, 1e-12));
    CHECK(neighbours.framed == 2);

    const Scenario nearest = *stf::make_scenario("proxima");
    REQUIRE(nearest.bodies.size() == 3);
    CHECK(nearest.bodies[0].kind == BodyKind::star);
    CHECK(nearest.bodies[1].kind == BodyKind::ordinary);
    CHECK_THAT(nearest.gm[index_of(nearest, "proxima-b")], WithinRel(1.07 * 3.986004e14, 1e-12));
    CHECK_THAT(nearest.gm[index_of(nearest, "proxima-d")], WithinRel(0.26 * 3.986004e14, 1e-12));
    CHECK(nearest.bodies[index_of(nearest, "proxima-b")].radius > 6.3e6); // of rock like the Earth's, about its size
    CHECK(nearest.bodies[index_of(nearest, "proxima-b")].radius < 6.7e6);

    for (const std::string_view key : {"hulse-taylor", "double-pulsar"}) {
        const Scenario pulsars = *stf::make_scenario(key);
        REQUIRE(pulsars.bodies.size() == 2);
        for (const stf::BodyInfo& body : pulsars.bodies) {
            CHECK(body.kind == BodyKind::neutron_star);
            CHECK(body.radius == 12.0e3);
        }
    }
    CHECK_THAT(stf::make_scenario("hulse-taylor")->gm[0] / solar_mass, WithinRel(1.438, 1e-12));
    CHECK_THAT(stf::make_scenario("double-pulsar")->gm[1] / solar_mass, WithinRel(1.248868, 1e-12));

    const Scenario dark = *stf::make_scenario("gaia-bh1");
    CHECK(dark.bodies[0].kind == BodyKind::black_hole);
    CHECK(dark.bodies[1].kind == BodyKind::star);
    CHECK_THAT(4.0 * dark.bodies[0].radius, WithinRel(56.8e3, 2e-3)); // 57 km across, by its circumference

    const Scenario swan = *stf::make_scenario("cygnus-x1");
    CHECK(swan.bodies[0].kind == BodyKind::star);
    CHECK(swan.bodies[1].kind == BodyKind::black_hole);
    CHECK(swan.gm[0] > swan.gm[1]);

    const Scenario quasar = *stf::make_scenario("oj-287");
    CHECK(quasar.bodies[0].kind == BodyKind::black_hole);
    CHECK(quasar.bodies[1].kind == BodyKind::black_hole);
    CHECK_THAT(quasar.gm[0] / quasar.gm[1], WithinRel(18348.0 / 150.13, 1e-12));
}

TEST_CASE("the orbits have the periods and sizes that were measured", "[scenario][systems]") {
    // S2: 16.05 years, within 120 au of the black hole at 7700 km/s (GRAVITY 2018, 2020).
    const Scenario centre = *stf::make_scenario("sgr-a-star");
    const stf::OrbitalElements s2 = orbit_of(centre, 1, 0);
    CHECK_THAT(period_of(centre, 1, 0) / year, WithinAbs(16.045, 0.002));
    CHECK_THAT(s2.semi_major_axis * (1.0 - s2.eccentricity) / au, WithinAbs(119.5, 0.5));
    CHECK_THAT(s2.eccentricity, WithinAbs(0.88441, 1e-9));
    const double mu = centre.gm[0] + centre.gm[1];
    CHECK_THAT(std::sqrt(mu / s2.semi_major_axis * (1.0 + s2.eccentricity) / (1.0 - s2.eccentricity)),
               WithinRel(7.75e6, 5e-3));
    // It starts at its farthest, half a period before the passage of 2018.3789, in the plane
    // of the sheet, with its periapsis on +x.
    CHECK_THAT((centre.epoch_jd_tdb - 2'451'545.0) / 365.25 + 2000.0, WithinAbs(2018.3789 - 8.0225, 0.001));
    CHECK_THAT(std::abs(s2.true_anomaly), WithinAbs(std::numbers::pi, 1e-6));
    const stf::RelativeState s2_now = stf::relative_state(centre, 1, 0);
    CHECK(std::abs(s2_now.position.z()) < 1.0e-9 * s2_now.position.norm());
    CHECK(s2_now.position.x() < 0.0);
    CHECK(s2_now.position.cross(s2_now.velocity).z() > 0.0); // counter-clockwise from above
    // The other three: the periods their sizes give (Kepler's third law with the same mass).
    CHECK_THAT(period_of(centre, 2, 0) / year, WithinRel(16.045 * std::pow(0.3975 / 0.12495, 1.5), 1e-3));
    CHECK_THAT(orbit_of(centre, 2, 0).eccentricity, WithinAbs(0.9693, 1e-9));
    CHECK_THAT(orbit_of(centre, 3, 0).eccentricity, WithinAbs(0.8145, 1e-9));
    CHECK_THAT(orbit_of(centre, 4, 0).eccentricity, WithinAbs(0.7267, 1e-9));
    // Their planes are tilted to S2's as the inclinations and nodes say: for two orbits,
    // cos(tilt) = cos i1 cos i2 + sin i1 sin i2 cos(node1 - node2).
    const auto tilt_to_s2 = [&](std::size_t body) {
        const stf::RelativeState state = stf::relative_state(centre, body, 0);
        return std::acos(state.position.cross(state.velocity).normalized().z());
    };
    const auto expected_tilt = [](double i1, double node1, double i2, double node2) {
        const double degree = std::numbers::pi / 180.0;
        return std::acos(std::cos(i1 * degree) * std::cos(i2 * degree) +
                         std::sin(i1 * degree) * std::sin(i2 * degree) * std::cos((node1 - node2) * degree));
    };
    CHECK_THAT(tilt_to_s2(2), WithinAbs(expected_tilt(134.70, 228.19, 144.37, 7.00), 1e-9));
    CHECK_THAT(tilt_to_s2(3), WithinAbs(expected_tilt(134.70, 228.19, 166.65, 109.45), 1e-9));
    CHECK_THAT(tilt_to_s2(4), WithinAbs(expected_tilt(134.70, 228.19, 158.52, 314.94), 1e-9));

    // Alpha Centauri A and B: 79.76 years, 11.2 to 35.4 au apart.
    const Scenario neighbours = *stf::make_scenario("alpha-centauri");
    const stf::OrbitalElements pair = orbit_of(neighbours, 1, 0);
    CHECK_THAT(period_of(neighbours, 1, 0) / year, WithinAbs(79.762, 0.02));
    CHECK_THAT(pair.semi_major_axis * (1.0 - pair.eccentricity) / au, WithinAbs(11.2, 0.05));
    CHECK_THAT(pair.semi_major_axis * (1.0 + pair.eccentricity) / au, WithinAbs(35.4, 0.05));
    CHECK_THAT(neighbours.epoch_jd_tdb, WithinAbs(2'448'349.0625, 1e-6)); // J1991.25
    // At that date the two were 35.1 au apart, near their widest, which the tilt of the
    // orbit shortens to 19.13 arcseconds in the sky. (The Hipparcos satellite measured 19.11
    // arcseconds then, at the position angle these elements give to within 0.3 degrees.)
    CHECK_THAT(stf::relative_state(neighbours, 1, 0).position.norm() / au, WithinAbs(35.12, 0.02));
    // Proxima: 12 950 au away, at 273 m/s, on an orbit of 8700 au and half a million years
    // (Kervella et al. 2017: 8.7 +0.7 -0.4 thousand au, e = 0.50 +0.08 -0.09, 547 +66 -40 thousand years).
    const double pair_mass = neighbours.gm[0] + neighbours.gm[1];
    const Vec3 centre_of_pair =
        (neighbours.gm[0] * neighbours.state.position[0] + neighbours.gm[1] * neighbours.state.position[1]) / pair_mass;
    const Vec3 motion_of_pair =
        (neighbours.gm[0] * neighbours.state.velocity[0] + neighbours.gm[1] * neighbours.state.velocity[1]) / pair_mass;
    const stf::RelativeState proxima{.position = neighbours.state.position[2] - centre_of_pair,
                                     .velocity = neighbours.state.velocity[2] - motion_of_pair};
    CHECK_THAT(proxima.position.norm() / au, WithinAbs(12'948.0, 5.0));
    CHECK_THAT(proxima.velocity.norm(), WithinAbs(273.3, 0.5));
    const stf::OrbitalElements wide = stf::elements_from_state(pair_mass + neighbours.gm[2], proxima);
    CHECK_THAT(wide.semi_major_axis / au, WithinAbs(8700.0, 700.0));
    CHECK_THAT(wide.eccentricity, WithinAbs(0.50, 0.09));
    CHECK_THAT(stf::orbital_period(pair_mass + neighbours.gm[2], wide.semi_major_axis) / year,
               WithinAbs(547.0e3, 66.0e3));

    // Proxima's planets: 11.19 and 5.12 days.
    const Scenario nearest = *stf::make_scenario("proxima");
    CHECK_THAT(period_of(nearest, index_of(nearest, "proxima-b"), 0) / day, WithinAbs(11.1868, 0.01));
    CHECK_THAT(period_of(nearest, index_of(nearest, "proxima-d"), 0) / day, WithinAbs(5.122, 0.01));

    // The binaries are started at their widest, on the orbit that has the measured period
    // and eccentricity under the relativistic equations of motion. That the period then is
    // the measured one is tested by integration (tests/integration/test_systems_validation.cpp).
    // Here: it is the orbit Kepler's laws give, as nearly as relativity is weak in each. The
    // least and greatest separations are Kepler's for the measured period, but for OJ 287,
    // where they are 16 % and 2 % less. (The model fitted to that quasar has its smaller hole
    // cross the larger one's disc between 3218 and 18 384 au from it: Dey et al. 2018, Table 3.)
    struct Binary {
        std::string_view key;
        double period_days, eccentricity, least_km, most_km, relativity;
    };
    for (const Binary& expected :
         {Binary{"hulse-taylor", 0.322997448918, 0.6171340, 0.7463e6, 3.1518e6, 1e-4},
          Binary{"double-pulsar", 0.1022515592973, 0.087777023, 0.8017e6, 0.9560e6, 1e-4},
          Binary{"gaia-bh1", 185.59, 0.451, 0.7667 * au / 1e3, 2.0264 * au / 1e3, 1e-5},
          Binary{"cygnus-x1", 5.599829, 0.0189, 0.23938 * au / 1e3, 0.24860 * au / 1e3, 1e-4},
          Binary{"oj-287", 12.062 * 365.25 / 1.306, 0.657, 3360.0 * au / 1e3, 18818.0 * au / 1e3, 0.1}}) {
        CAPTURE(expected.key);
        const Scenario scenario = *stf::make_scenario(expected.key);
        const stf::OrbitalElements kepler = orbit_of(scenario, 1, 0);
        CHECK_THAT(period_of(scenario, 1, 0) / day, WithinRel(expected.period_days, expected.relativity));
        CHECK_THAT(kepler.eccentricity, WithinAbs(expected.eccentricity, expected.relativity));
        const stf::RelativeState now = stf::relative_state(scenario, 1, 0);
        CHECK_THAT(now.position.norm() / 1e3, WithinRel(expected.most_km, std::min(expected.relativity, 1e-3) + 1e-4));
        // Exactly: the post-Newtonian orbit of that period and eccentricity, at its widest.
        const stf::PostNewtonianOrbit orbit = stf::post_newtonian_orbit(
            scenario.gm[0], scenario.gm[1], expected.period_days * day, expected.eccentricity);
        CHECK_THAT(now.position.x(), WithinRel(-orbit.semi_major_axis * (1.0 + orbit.eccentricity), 1e-13));
        CHECK_THAT(now.velocity.y(), WithinRel(-orbit.speed_at_apoapsis, 1e-13));
        CHECK_THAT(orbit.semi_major_axis * (1.0 - orbit.eccentricity) / 1e3,
                   WithinRel(expected.least_km, std::min(expected.relativity, 1e-3) + 1e-4));
        CHECK(now.position.cross(now.velocity).z() > 0.0); // counter-clockwise from above
        CHECK(now.position.z() == 0.0);
        CHECK(now.velocity.z() == 0.0);
        // Smaller than Kepler's for that period, since relativity pulls harder.
        const double both = scenario.gm[0] + scenario.gm[1];
        CHECK(orbit.semi_major_axis <
              std::cbrt(both * std::pow(expected.period_days * day / (2.0 * std::numbers::pi), 2)));
    }
    const Scenario quasar = *stf::make_scenario("oj-287");
    CHECK(stf::relative_state(quasar, 1, 0).position.norm() > 18'384.0 * au);
    // The dates: half a period after a measured passage of periapsis.
    CHECK_THAT(stf::make_scenario("hulse-taylor")->epoch_jd_tdb,
               WithinAbs(2'452'145.40097849 + 0.5 * 0.322997448918, 1e-7));
    CHECK_THAT(stf::make_scenario("double-pulsar")->epoch_jd_tdb,
               WithinAbs(2'455'700.73301754 + 0.5 * 0.1022515592973, 1e-7));
    CHECK_THAT(stf::make_scenario("gaia-bh1")->epoch_jd_tdb, WithinAbs(2'457'387.9 + 0.5 * 185.59, 1e-6));
}
