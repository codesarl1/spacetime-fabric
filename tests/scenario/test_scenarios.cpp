// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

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
#include <span>
#include <string>
#include <string_view>

import stf.core;
import stf.dynamics;
import stf.scenario;

using Catch::Matchers::ContainsSubstring;
using stf::Origin;
using stf::Vec3;
namespace epochs = stf::epochs;

namespace {

constexpr double km = 1000.0;

// Period [s] of a circular orbit of bodies i and j at their present separation.
double pair_period(const stf::Scenario& scenario, std::size_t i, std::size_t j) {
    const double r = (scenario.state.position[j] - scenario.state.position[i]).norm();
    return 2.0 * std::numbers::pi * std::sqrt(r * r * r / (scenario.gm[i] + scenario.gm[j]));
}

std::size_t catalogue_index(std::string_view key) {
    const auto all = stf::scenario_catalogue();
    return static_cast<std::size_t>(std::ranges::find(all, key, &stf::ScenarioInfo::key) - all.begin());
}

} // namespace

TEST_CASE("the built-in scenarios can all be built", "[scenario][scenarios]") {
    // Those of the solar system come first, then the spacecraft (the others: test_systems.cpp).
    const auto catalogue = stf::scenario_catalogue().first(18);
    REQUIRE(stf::scenario_catalogue().size() == 26);
    CHECK(catalogue[0].key == "earth-moon"); // the default
    CHECK(catalogue[1].key == "sun-earth-moon");

    for (const stf::ScenarioInfo& info : catalogue) {
        CAPTURE(info.key);
        CHECK(info.group == (catalogue_index(info.key) < 4 ? "Solar system" : "Spacecraft"));
        const auto scenario = stf::make_scenario(info.key);
        REQUIRE(scenario.has_value());
        CHECK(scenario->key == info.key);
        CHECK(scenario->name == info.name);
        CHECK(scenario->description == info.description);
        CHECK_FALSE(scenario->description.empty());
        // The solar system and Ulysses at J2000.0; the missions on a day of their flight.
        if (catalogue_index(info.key) < 5) {
            CHECK(scenario->epoch_jd_tdb == epochs::j2000);
        } else {
            CHECK(scenario->epoch_jd_tdb > 2'441'000.0); // after 1970
            CHECK(scenario->framed < scenario->bodies.size());
            CHECK(std::ranges::count(scenario->bodies, stf::BodyKind::spacecraft, &stf::BodyInfo::kind) >= 1);
        }
        CHECK(scenario->bodies.size() >= 2);
        CHECK(scenario->gm.size() == scenario->bodies.size());
        CHECK(scenario->state.size() == scenario->bodies.size());
        for (std::size_t i = 0; i < scenario->bodies.size(); ++i) {
            CHECK(scenario->gm[i] == scenario->bodies[i].gm);
        }
        CHECK(scenario->suggested_step > 0.0);
    }

    CHECK(stf::make_scenario("earth-moon")->bodies.size() == 2);
    CHECK(stf::make_scenario("sun-earth-moon")->bodies.size() == 3);
    CHECK(stf::make_scenario("inner-planets")->bodies.size() == 6);
    CHECK(stf::make_scenario("solar-system")->bodies.size() == 11);
    CHECK(stf::make_scenario("ulysses")->bodies.size() == 4);
    CHECK(catalogue[4].key == "ulysses");
}

TEST_CASE("an unknown scenario is refused and the known ones are listed", "[scenario][scenarios]") {
    CHECK(stf::scenario_group("earth-moon") == "Solar system");
    CHECK(stf::scenario_group("solar-system") == "Solar system");
    CHECK(stf::scenario_group("oj-287") == "Stars, pulsars and black holes");
    CHECK(stf::scenario_group("andromeda").empty());
    CHECK(stf::scenario_group("").empty());
    const auto scenario = stf::make_scenario("andromeda");
    REQUIRE_FALSE(scenario.has_value());
    CHECK_THAT(scenario.error(), ContainsSubstring("unknown scenario 'andromeda'"));
    CHECK_THAT(scenario.error(),
               ContainsSubstring("earth-moon, sun-earth-moon, inner-planets, solar-system, ulysses, "
                                 "voyager-1-jupiter, voyager-2-saturn, voyagers-leaving, pioneer-10-jupiter, "
                                 "new-horizons-pluto, cassini-earth, juno-earth, parker-solar-probe, "
                                 "mangalyaan-mars, chandrayaan-1-moon, chandrayaan-2-moon, chandrayaan-3-moon, "
                                 "artemis-1-moon, sgr-a-star, alpha-centauri, proxima, hulse-taylor, "
                                 "double-pulsar, gaia-bh1, cygnus-x1, oj-287"));
}

TEST_CASE("the Earth-Moon scenario is centred on its own barycentre", "[scenario][scenarios]") {
    const auto scenario = stf::make_scenario("earth-moon");
    REQUIRE(scenario.has_value());

    const stf::Invariants result = stf::invariants(scenario->gm, scenario->state);
    CHECK(result.barycenter().norm() < 1.0e-6); // a micrometre
    CHECK(result.barycenter_velocity().norm() < 1.0e-12);

    // Re-centring moves both bodies together: their separation is still JPL's.
    const stf::EphemerisRecord* earth = stf::reference_ephemeris("earth")->at(epochs::j2000);
    const stf::EphemerisRecord* moon = stf::reference_ephemeris("moon")->at(epochs::j2000);
    const Vec3 separation = scenario->state.position[1] - scenario->state.position[0];
    const Vec3 relative_velocity = scenario->state.velocity[1] - scenario->state.velocity[0];
    CHECK((separation - (moon->position - earth->position)).norm() < 1.0e-3);
    CHECK((relative_velocity - (moon->velocity - earth->velocity)).norm() < 1.0e-9);

    // The barycentre is inside the Earth, about 4700 km from its centre.
    const double earth_offset = scenario->state.position[0].norm();
    CHECK(earth_offset > 4'300.0 * km);
    CHECK(earth_offset < 5'000.0 * km);
    CHECK(earth_offset < scenario->bodies[0].radius);
}

TEST_CASE("the Ulysses scenario has the spacecraft as a body without mass among three with",
          "[scenario][scenarios][spacecraft]") {
    const auto scenario = stf::make_scenario("ulysses");
    REQUIRE(scenario.has_value());
    CHECK(scenario->name == "Ulysses over the Sun's poles");
    CHECK(stf::scenario_group("ulysses") == "Spacecraft");
    CHECK_THAT(scenario->source, ContainsSubstring("JPL Horizons"));
    CHECK_THAT(scenario->source, ContainsSubstring("no mass"));
    REQUIRE(scenario->bodies.size() == 4);
    CHECK(scenario->bodies[0].key == "sun");
    CHECK(scenario->bodies[1].key == "earth");
    CHECK(scenario->bodies[2].key == "jupiter");
    CHECK(scenario->bodies[3].key == "ulysses");
    CHECK(scenario->framed == 0); // all four in the first view
    constexpr std::size_t craft = 3;
    CHECK(scenario->bodies[craft].kind == stf::BodyKind::spacecraft);
    CHECK(scenario->gm[craft] == 0.0);
    for (std::size_t i = 0; i < craft; ++i) {
        CHECK(scenario->gm[i] > 0.0);
        CHECK(scenario->bodies[i].kind != stf::BodyKind::spacecraft);
    }

    // Around the centre of mass of the three that have any: the craft does not count.
    const stf::Invariants result = stf::invariants(scenario->gm, scenario->state);
    CHECK(result.barycenter().norm() < 1.0e-3);
    CHECK(result.barycenter_velocity().norm() < 1.0e-12);
    // Moved there together: from the Sun the craft is where JPL has it.
    const stf::EphemerisRecord* sun = stf::reference_ephemeris("sun")->at(epochs::j2000);
    const stf::EphemerisRecord* ulysses = stf::reference_ephemeris("ulysses")->at(epochs::j2000);
    const Vec3 from_sun = scenario->state.position[craft] - scenario->state.position[0];
    CHECK((from_sun - (ulysses->position - sun->position)).norm() < 1.0e-3);
    CHECK(
        ((scenario->state.velocity[craft] - scenario->state.velocity[0]) - (ulysses->velocity - sun->velocity)).norm() <
        1.0e-9);

    // Two orbits at right angles, nearly: the craft's stands 79 degrees on the Earth's.
    const auto orbit_normal = [&](std::size_t body) {
        const Vec3 r = scenario->state.position[body] - scenario->state.position[0];
        const Vec3 v = scenario->state.velocity[body] - scenario->state.velocity[0];
        return r.cross(v).normalized();
    };
    const double between = std::acos(orbit_normal(craft).dot(orbit_normal(1))) * 180.0 / std::numbers::pi;
    CHECK(between > 78.0);
    CHECK(between < 80.0);

    // The step is the one that suits the Earth's year, the shortest there is here: twelve
    // hours. The craft takes six years to go round.
    CHECK(scenario->suggested_step == 43'200.0);
    CHECK(pair_period(*scenario, 0, 1) < pair_period(*scenario, 0, craft));
}

TEST_CASE("the solar-system scenario keeps the JPL coordinates", "[scenario][scenarios]") {
    const auto scenario = stf::make_scenario("solar-system");
    REQUIRE(scenario.has_value());
    for (std::size_t i = 0; i < scenario->bodies.size(); ++i) {
        CAPTURE(scenario->bodies[i].key);
        const stf::EphemerisRecord* record = stf::reference_ephemeris(scenario->bodies[i].key)->at(epochs::j2000);
        CHECK(scenario->state.position[i] == record->position);
        CHECK(scenario->state.velocity[i] == record->velocity);
    }
}

TEST_CASE("scenarios can be made from any bodies at any epoch of the ephemeris", "[scenario][scenarios]") {
    constexpr std::array<std::string_view, 3> bodies = {"sun", "jupiter", "saturn"};
    const auto scenario = stf::make_scenario(bodies, epochs::j2000_plus_10_years, Origin::solar_system_barycenter);
    REQUIRE(scenario.has_value());
    CHECK(scenario->key == "custom");
    CHECK(scenario->epoch_jd_tdb == epochs::j2000_plus_10_years);
    CHECK(scenario->bodies[1].key == "jupiter");
    CHECK(scenario->state.position[1] ==
          stf::reference_ephemeris("jupiter")->at(epochs::j2000_plus_10_years)->position);

    SECTION("an unknown body") {
        constexpr std::array<std::string_view, 2> keys = {"sun", "nibiru"};
        const auto result = stf::make_scenario(keys, epochs::j2000, Origin::own_barycenter);
        REQUIRE_FALSE(result.has_value());
        CHECK_THAT(result.error(), ContainsSubstring("nibiru"));
    }
    SECTION("a body listed twice") {
        constexpr std::array<std::string_view, 3> keys = {"earth", "moon", "earth"};
        const auto result = stf::make_scenario(keys, epochs::j2000, Origin::own_barycenter);
        REQUIRE_FALSE(result.has_value());
        CHECK_THAT(result.error(), ContainsSubstring("twice"));
    }
    SECTION("no bodies") {
        const auto result =
            stf::make_scenario(std::span<const std::string_view>{}, epochs::j2000, Origin::own_barycenter);
        CHECK_FALSE(result.has_value());
    }
    SECTION("an epoch the ephemeris does not hold") {
        const auto result = stf::make_scenario(bodies, 2'460'000.5, Origin::own_barycenter);
        REQUIRE_FALSE(result.has_value());
        CHECK_THAT(result.error(), ContainsSubstring("2460000.5"));
    }
    SECTION("a single body is allowed") {
        constexpr std::array<std::string_view, 1> keys = {"sun"};
        const auto result = stf::make_scenario(keys, epochs::j2000, Origin::own_barycenter);
        REQUIRE(result.has_value());
        CHECK(result->state.position[0].norm() == 0.0);
        CHECK(result->suggested_step > 0.0);
    }
}

TEST_CASE("the suggested step resolves the fastest orbit", "[scenario][scenarios]") {
    // With the Moon present the step is an hour: about 650 steps per lunar orbit.
    for (const std::string_view key : {"earth-moon", "sun-earth-moon", "solar-system"}) {
        CAPTURE(key);
        CHECK(stf::make_scenario(key)->suggested_step == 3600.0);
    }

    // Without it, the innermost planet sets the pace.
    constexpr std::array<std::string_view, 3> bodies = {"sun", "mercury", "jupiter"};
    const auto scenario = stf::make_scenario(bodies, epochs::j2000, Origin::own_barycenter);
    REQUIRE(scenario.has_value());
    const double fastest = pair_period(*scenario, 0, 1);
    CHECK(fastest < pair_period(*scenario, 0, 2));
    CHECK(scenario->suggested_step > 3600.0);
    CHECK(scenario->suggested_step <= fastest / 500.0);
    CHECK(scenario->suggested_step >= fastest / 1500.0);
}
