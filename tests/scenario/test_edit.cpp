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
#include <optional>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.scenario;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Scenario;
using stf::Vec3;

namespace {

constexpr std::size_t sun = 0;
constexpr std::size_t earth = 1;
constexpr std::size_t moon = 2;

// The mass-weighted mean of the positions (or of the velocities) of some bodies.
Vec3 centre(const Scenario& scenario, const std::vector<std::size_t>& bodies, bool of_velocity) {
    Vec3 sum = Vec3::Zero();
    double mass = 0.0;
    for (const std::size_t body : bodies) {
        sum += scenario.gm[body] * (of_velocity ? scenario.state.velocity[body] : scenario.state.position[body]);
        mass += scenario.gm[body];
    }
    return sum / mass;
}

} // namespace

TEST_CASE("a scenario can be continued from where a simulation of it has got to", "[scenario][edit]") {
    const Scenario start = *stf::make_scenario("earth-moon");
    stf::State later = start.state;
    later.position.set(1, Vec3(1.0e8, 2.0e8, 3.0e6));
    later.velocity.set(0, Vec3(1.0, -2.0, 0.5));

    const Scenario next = stf::continued(start, later, 3.0 * stf::constants::day);
    CHECK(next.epoch_jd_tdb == start.epoch_jd_tdb + 3.0);
    CHECK(next.key == start.key);
    CHECK(next.name == start.name + ", changed");
    CHECK(next.gm == start.gm);
    CHECK(next.suggested_step == start.suggested_step);
    REQUIRE(next.bodies.size() == start.bodies.size());
    CHECK(next.bodies[1].name == "Moon");
    CHECK(next.state.position[1] == Vec3(1.0e8, 2.0e8, 3.0e6));
    CHECK(next.state.velocity[0] == Vec3(1.0, -2.0, 0.5));
    CHECK(next.state.position[0] == start.state.position[0]);
    // Continued again, it is not called changed twice.
    CHECK(stf::continued(next, later, 0.0).name == next.name);
    CHECK(stf::continued(next, later, 0.0).epoch_jd_tdb == next.epoch_jd_tdb);
}

TEST_CASE("a body's speed around another is changed without moving the pair", "[scenario][edit]") {
    const Scenario before = *stf::make_scenario("earth-moon");
    const stf::RelativeState was = stf::relative_state(before, 1, 0);
    CHECK(was.position == before.state.position[1] - before.state.position[0]);
    CHECK(was.velocity == before.state.velocity[1] - before.state.velocity[0]);

    const double factor = GENERATE(0.0, 0.5, 1.0, 1.4142135623730951, -1.0);
    Scenario after = before;
    stf::scale_relative_velocity(after, 1, 0, factor);
    const stf::RelativeState is = stf::relative_state(after, 1, 0);
    CHECK((is.velocity - factor * was.velocity).norm() < 1.0e-12 * was.velocity.norm());
    CHECK((is.position - was.position).norm() < 1.0e-12 * was.position.norm());
    // The centre of mass of the two is where it was and moves as it did: each has changed
    // its velocity in inverse proportion to its mass.
    CHECK((centre(after, {0, 1}, false) - centre(before, {0, 1}, false)).norm() < 1.0e-6);
    CHECK((centre(after, {0, 1}, true) - centre(before, {0, 1}, true)).norm() < 1.0e-12);
    const Vec3 earth_change = after.state.velocity[0] - before.state.velocity[0];
    const Vec3 moon_change = after.state.velocity[1] - before.state.velocity[1];
    if (factor != 1.0) {
        CHECK_THAT(moon_change.norm() / earth_change.norm(), WithinRel(before.gm[0] / before.gm[1], 1e-9));
        CHECK(moon_change.dot(earth_change) < 0.0);
    } else {
        CHECK(moon_change.norm() < 1.0e-12);
    }
    // Nothing else of the scenario is touched.
    CHECK(after.gm == before.gm);
    CHECK(after.epoch_jd_tdb == before.epoch_jd_tdb);
    CHECK(after.name == before.name);
}

TEST_CASE("a body is moved with its satellites, and the pair's centre of mass stays", "[scenario][edit]") {
    const Scenario before = *stf::make_scenario("sun-earth-moon");
    // The Moon goes around the Earth, which goes around the Sun. Nothing goes around the Moon,
    // and the heavier of two has no satellites that the lighter could take from it.
    CHECK(stf::satellites(before, earth, sun) == std::vector<std::size_t>{moon});
    CHECK(stf::satellites(before, moon, earth).empty());
    CHECK(stf::satellites(before, moon, sun).empty());
    CHECK(stf::satellites(before, sun, earth).empty());
    CHECK(stf::satellites(before, earth, moon).empty());
    CHECK(stf::satellites(before, earth, earth).empty());

    // The Earth a fifth faster around the Sun, and a million km further out.
    stf::RelativeState wanted = stf::relative_state(before, earth, sun);
    wanted.velocity *= 1.2;
    wanted.position += 1.0e9 * wanted.position.normalized();
    Scenario after = before;
    stf::set_relative_state(after, earth, sun, wanted);

    const stf::RelativeState is = stf::relative_state(after, earth, sun);
    CHECK((is.position - wanted.position).norm() < 1.0e-3);
    CHECK((is.velocity - wanted.velocity).norm() < 1.0e-9);
    // The Moon is where it was as seen from the Earth.
    const stf::RelativeState moon_was = stf::relative_state(before, moon, earth);
    const stf::RelativeState moon_is = stf::relative_state(after, moon, earth);
    CHECK((moon_is.position - moon_was.position).norm() < 1.0e-3);
    CHECK((moon_is.velocity - moon_was.velocity).norm() < 1.0e-9);
    // And the three together have the centre of mass and the momentum they had.
    CHECK((centre(after, {sun, earth, moon}, false) - centre(before, {sun, earth, moon}, false)).norm() < 1.0e-3);
    CHECK((centre(after, {sun, earth, moon}, true) - centre(before, {sun, earth, moon}, true)).norm() < 1.0e-10);

    // The Moon alone, around the Earth: the Sun is not touched, the Earth hardly.
    Scenario moon_only = before;
    stf::scale_relative_velocity(moon_only, moon, earth, 0.0);
    CHECK(moon_only.state.position[sun] == before.state.position[sun]);
    CHECK(moon_only.state.velocity[sun] == before.state.velocity[sun]);
    CHECK(stf::relative_state(moon_only, moon, earth).velocity.norm() < 1.0e-9);
    CHECK((moon_only.state.velocity[earth] - before.state.velocity[earth]).norm() < 20.0); // m/s, of 30 km/s

    // The heavier relative to the lighter: the lighter and its satellite take nearly all of it.
    Scenario sun_moved = before;
    stf::RelativeState sun_wanted = stf::relative_state(before, sun, earth);
    sun_wanted.position *= 1.1;
    stf::set_relative_state(sun_moved, sun, earth, sun_wanted);
    CHECK((stf::relative_state(sun_moved, sun, earth).position - sun_wanted.position).norm() < 1.0e-3);
    CHECK((stf::relative_state(sun_moved, moon, earth).position - moon_was.position).norm() < 1.0e-3);
    CHECK((sun_moved.state.position[sun] - before.state.position[sun]).norm() < 1.0e-5 * 1.5e10);

    // A body relative to itself: nothing happens.
    Scenario same = before;
    stf::set_relative_state(same, earth, earth, wanted);
    CHECK(same.state.position[earth] == before.state.position[earth]);

    // A satellite is lighter than what it goes around. With a Moon twice as heavy as the
    // Earth it is the Earth that goes around the Moon.
    Scenario heavy_moon = before;
    stf::set_gm(heavy_moon, moon, 2.0 * before.gm[earth]);
    CHECK(stf::satellites(heavy_moon, earth, sun).empty());
    CHECK(stf::satellites(heavy_moon, moon, sun) == std::vector<std::size_t>{earth});
}

TEST_CASE("each body is counted from the one it goes around", "[scenario][edit]") {
    const Scenario three = *stf::make_scenario("sun-earth-moon");
    CHECK(stf::primary_of(three, moon) == earth);
    CHECK(stf::primary_of(three, earth) == sun);
    CHECK(stf::primary_of(three, sun) == earth); // the heaviest: from the body that pulls on it most

    const Scenario all = *stf::make_scenario("solar-system");
    const auto key_of_primary = [&](std::string_view key) {
        for (std::size_t body = 0; body < all.bodies.size(); ++body) {
            if (all.bodies[body].key == key) {
                return all.bodies[stf::primary_of(all, body)].key;
            }
        }
        return std::string("no such body");
    };
    CHECK(key_of_primary("moon") == "earth");
    CHECK(key_of_primary("earth") == "sun");
    CHECK(key_of_primary("pluto") == "sun");
    // The Sun from Jupiter, which pulls on it ten times as hard as any other: not from
    // Mercury, the nearest and the first in the list.
    CHECK(key_of_primary("sun") == "jupiter");

    const Scenario two = *stf::make_scenario("earth-moon");
    CHECK(stf::primary_of(two, 0) == 1);
    CHECK(stf::primary_of(two, 1) == 0);
}

TEST_CASE("a body can be given another mass", "[scenario][edit]") {
    Scenario scenario = *stf::make_scenario("earth-moon");
    const double radius = scenario.bodies[1].radius;
    stf::set_gm(scenario, 1, 2.0 * scenario.gm[1]);
    CHECK(scenario.gm[1] == 2.0 * stf::constants::de440::gm_moon);
    CHECK(scenario.bodies[1].gm == scenario.gm[1]);
    CHECK(scenario.bodies[1].radius == radius); // a ball of rock keeps its size

    // A black hole's size is its mass: GM/c^2 in these coordinates, 1.48 km for a solar mass.
    CHECK_THAT(stf::horizon_radius(stf::constants::de440::gm_sun), WithinRel(1476.6, 1e-4));
    scenario.bodies[0].kind = stf::BodyKind::black_hole;
    stf::set_gm(scenario, 0, 10.0 * stf::constants::de440::gm_sun);
    CHECK_THAT(scenario.bodies[0].radius, WithinRel(14766.0, 1e-4));
}

TEST_CASE("bodies can be added to a scenario and taken out of it", "[scenario][edit]") {
    const Scenario before = *stf::make_scenario("sun-earth-moon");
    Scenario scenario = before;

    stf::BodyInfo second_moon = before.bodies[moon];
    second_moon.name = "Second Moon";
    const stf::RelativeState there{.position = Vec3(0.0, 2.0e8, 0.0), .velocity = Vec3(-1400.0, 0.0, 0.0)};
    const std::size_t added = stf::add_body(scenario, second_moon, there, earth);
    REQUIRE(added == 3);
    REQUIRE(scenario.bodies.size() == 4);
    REQUIRE(scenario.gm.size() == 4);
    REQUIRE(scenario.state.size() == 4);
    CHECK(scenario.bodies[3].key == "moon-2"); // not the Moon's own
    CHECK(scenario.bodies[3].name == "Second Moon");
    CHECK(scenario.gm[3] == before.gm[moon]);
    CHECK((stf::relative_state(scenario, 3, earth).position - there.position).norm() < 1.0e-3);
    CHECK((stf::relative_state(scenario, 3, earth).velocity - there.velocity).norm() < 1.0e-9);
    for (const std::size_t body : {sun, earth, moon}) {
        CHECK(scenario.state.position[body] == before.state.position[body]);
        CHECK(scenario.state.velocity[body] == before.state.velocity[body]);
    }
    // A third of the same, and one given no key; one placed in the coordinates themselves.
    CHECK(scenario.bodies[stf::add_body(scenario, second_moon, there, earth)].key == "moon-3");
    stf::BodyInfo nameless;
    nameless.gm = 1.0e10;
    const std::size_t free = stf::add_body(scenario, nameless, there);
    CHECK(scenario.bodies[free].key == "body");
    CHECK(scenario.state.position[free] == there.position);
    CHECK(scenario.state.velocity[free] == there.velocity);
    CHECK(scenario.gm[free] == 1.0e10);

    // Taking the Earth out leaves the others as they were, in their order.
    stf::remove_body(scenario, earth);
    REQUIRE(scenario.bodies.size() == 5);
    REQUIRE(scenario.gm.size() == 5);
    REQUIRE(scenario.state.size() == 5);
    CHECK(scenario.bodies[0].key == "sun");
    CHECK(scenario.bodies[1].key == "moon");
    CHECK(scenario.bodies[2].key == "moon-2");
    CHECK(scenario.gm[1] == before.gm[moon]);
    CHECK(scenario.state.position[1] == before.state.position[moon]);
    CHECK(scenario.state.velocity[0] == before.state.velocity[sun]);
    stf::remove_body(scenario, 17); // there is no such body: nothing happens
    CHECK(scenario.bodies.size() == 5);
}

TEST_CASE("taking a body out keeps the first view on the bodies it was of", "[scenario][edit][systems]") {
    // Sagittarius A* and S2 are the first view; S29, S38 and S55 come after them.
    const stf::Scenario centre = *stf::make_scenario("sgr-a-star");
    REQUIRE(centre.framed == 2);
    REQUIRE(centre.state.size() == 5);

    stf::Scenario without_far = centre;
    stf::remove_body(without_far, 4); // one that is not in the view: nothing changes
    CHECK(without_far.framed == 2);
    CHECK(without_far.state.size() == 4);

    stf::Scenario without_s2 = centre;
    stf::remove_body(without_s2, 1); // one of the two: a view of one body is a view of all
    CHECK(without_s2.framed == 0);

    // Of three framed bodies, two stay framed.
    stf::Scenario three = centre;
    three.framed = 3;
    stf::remove_body(three, 0);
    CHECK(three.framed == 2);
    three = centre;
    three.framed = 3;
    stf::remove_body(three, 2);
    CHECK(three.framed == 2);
    three = centre;
    three.framed = 3;
    stf::remove_body(three, 3); // the first that is not framed
    CHECK(three.framed == 3);
}
