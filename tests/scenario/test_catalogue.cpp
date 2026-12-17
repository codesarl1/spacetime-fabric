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

#include <array>
#include <cmath>
#include <cstddef>
#include <set>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.scenario;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
namespace epochs = stf::epochs;

namespace {

constexpr double km = 1000.0;
constexpr double au = stf::constants::au;

// State of `body` relative to `center` at an epoch of the built-in ephemeris.
stf::RelativeState relative_state(std::string_view body, std::string_view center, double jd) {
    const stf::EphemerisRecord* a = stf::reference_ephemeris(body)->at(jd);
    const stf::EphemerisRecord* b = stf::reference_ephemeris(center)->at(jd);
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    return {.position = a->position - b->position, .velocity = a->velocity - b->velocity};
}

} // namespace

TEST_CASE("the body catalogue is complete and consistent", "[scenario][catalogue]") {
    const auto bodies = stf::body_catalogue();
    REQUIRE(bodies.size() == 11);
    CHECK(bodies.front().key == "sun");

    std::set<std::string_view> keys;
    std::set<int> ids;
    for (const stf::BodyInfo& body : bodies) {
        CAPTURE(body.key);
        keys.insert(body.key);
        ids.insert(body.horizons_id);
        CHECK_FALSE(body.name.empty());
        CHECK(body.gm > 0.0);
        CHECK(body.radius > 1.0e6);
        CHECK(stf::find_body(body.key) == &body);
        for (const float channel : body.color) {
            CHECK(channel >= 0.0F);
            CHECK(channel <= 1.0F);
        }
    }
    CHECK(keys.size() == bodies.size());
    CHECK(ids.size() == bodies.size());

    CHECK(stf::find_body("vulcan") == nullptr);
    CHECK(stf::find_body("") == nullptr);
    CHECK(stf::reference_ephemeris("vulcan") == nullptr);
}

TEST_CASE("the spacecraft are bodies without mass, apart from the catalogue of bodies",
          "[scenario][catalogue][spacecraft]") {
    const auto craft = stf::spacecraft_catalogue();
    REQUIRE(craft.size() == 13);
    const stf::BodyInfo& ulysses = craft.front();
    CHECK(ulysses.key == "ulysses");
    CHECK(ulysses.name == "Ulysses");
    CHECK(ulysses.horizons_id == -55); // what JPL calls it
    CHECK(ulysses.kind == stf::BodyKind::spacecraft);
    CHECK(ulysses.gm == 0.0);
    CHECK(ulysses.radius == 1.65); // half of 3.3 m
    for (const float channel : ulysses.color) {
        CHECK(channel >= 0.0F);
        CHECK(channel <= 1.0F);
    }
    // Found by its key as the bodies are, and not one of them.
    CHECK(stf::find_body("ulysses") == &ulysses);
    for (const stf::BodyInfo& body : stf::body_catalogue()) {
        CAPTURE(body.key);
        CHECK(body.key != ulysses.key);
        CHECK(body.horizons_id != ulysses.horizons_id);
        CHECK(body.kind != stf::BodyKind::spacecraft);
        CHECK(stf::find_body(body.key) == &body);
    }

    // Its path is JPL's too, at the same four instants; not from the ephemeris of the
    // planets but from the trajectory worked out by those who flew it.
    const stf::EphemerisTable* table = stf::reference_ephemeris("ulysses");
    REQUIRE(table != nullptr);
    CHECK(table->target_id == -55);
    CHECK(table->target_name == "Ulysses (spacecraft)");
    CHECK(table->source == "ulysses");
    REQUIRE(table->records.size() == 4);
    for (const double jd :
         {epochs::j2000, epochs::j2000_plus_30_days, epochs::j2000_plus_1_year, epochs::j2000_plus_10_years}) {
        CHECK(table->at(jd) != nullptr);
    }
    // Each body's table is its own: the craft's is not the last body's, nor the first's.
    CHECK(table != stf::reference_ephemeris("pluto"));
    CHECK(table != stf::reference_ephemeris("sun"));
    CHECK(stf::reference_ephemeris("pluto")->target_id == 9);
    CHECK(stf::reference_ephemeris("sun")->target_id == 10);

    // The orbit Jupiter left it on in 1992, as the European Space Agency gives it for 1992
    // to 2001 (cosmos.esa.int/web/ulysses/orbital-elements, read 2026-12-16): semi-major
    // axis 3.3730032 au, eccentricity 0.60306, 79.12801 degrees to the ecliptic (of 1950,
    // which is 0.01 degrees from that of 2000). That is from 1.34 to 5.41 au from the Sun,
    // once round in 6.19 years. The state at J2000 is on that orbit, a little changed by
    // the planets since: past its furthest, on its way in, south of the plane.
    const double gm_sun = stf::find_body("sun")->gm;
    const stf::RelativeState from_sun = relative_state("ulysses", "sun", epochs::j2000);
    const stf::OrbitalElements orbit = stf::elements_from_state(gm_sun, from_sun);
    CHECK_THAT(orbit.semi_major_axis / au, WithinAbs(3.3730032, 0.001));
    CHECK_THAT(orbit.eccentricity, WithinAbs(0.60306, 0.0003));
    CHECK_THAT(orbit.inclination * 180.0 / 3.14159265358979, WithinAbs(79.12801, 0.02));
    CHECK_THAT(orbit.semi_major_axis * (1.0 - orbit.eccentricity) / au, WithinAbs(1.339, 0.002));
    CHECK_THAT(orbit.semi_major_axis * (1.0 + orbit.eccentricity) / au, WithinAbs(5.407, 0.002));
    CHECK_THAT(stf::orbital_period(gm_sun, orbit.semi_major_axis) / (365.25 * stf::constants::day),
               WithinAbs(6.19, 0.01));
    CHECK(orbit.true_anomaly > 3.14159265358979); // past aphelion
    CHECK_THAT(from_sun.position.norm() / au, WithinAbs(4.16, 0.01));
    CHECK(from_sun.position.z() < -2.0 * au);
    CHECK(from_sun.position.dot(from_sun.velocity) < 0.0); // coming in
}

TEST_CASE("catalogue values are the published ones", "[scenario][catalogue]") {
    // Spot checks against the sources named in the catalogue.
    CHECK(stf::find_body("sun")->gm == 1.3271244004127942e20);
    CHECK(stf::find_body("earth")->gm == 3.9860043550702266e14);
    CHECK(stf::find_body("moon")->gm == 4.9028001184575496e12);
    CHECK(stf::find_body("jupiter")->gm == 1.2671276409999998e17);
    CHECK(stf::find_body("sun")->radius == 6.957e8);
    CHECK(stf::find_body("earth")->radius == 6.3710084e6);

    // The familiar mass ratios follow from the GM values.
    CHECK_THAT(stf::find_body("earth")->gm / stf::find_body("moon")->gm, WithinRel(81.3005682, 1e-8));
    CHECK_THAT(stf::find_body("sun")->gm / stf::find_body("jupiter")->gm, WithinRel(1047.3486, 1e-6));
}

TEST_CASE("every body has a reference ephemeris from JPL at the four epochs", "[scenario][catalogue]") {
    for (const stf::BodyInfo& body : stf::body_catalogue()) {
        CAPTURE(body.key);
        const stf::EphemerisTable* table = stf::reference_ephemeris(body.key);
        REQUIRE(table != nullptr);
        CHECK(table->target_id == body.horizons_id);
        CHECK(table->source == "DE441");
        // And at the start of each mission (in data/horizons/missions/).
        REQUIRE(table->records.size() == 4 + 13);
        for (const double jd :
             {epochs::j2000, epochs::j2000_plus_30_days, epochs::j2000_plus_1_year, epochs::j2000_plus_10_years}) {
            CHECK(table->at(jd) != nullptr);
        }
    }
    CHECK(epochs::j2000 == stf::constants::jd_j2000);
    CHECK(epochs::j2000_plus_1_year - epochs::j2000 == 365.25);
    CHECK(epochs::j2000_plus_10_years - epochs::j2000 == 3652.5);
}

// These would fail if a file held another body, another frame, or other units.
TEST_CASE("the reference ephemeris describes the solar system we know", "[scenario][catalogue]") {
    const double gm_sun = stf::find_body("sun")->gm;

    SECTION("planets have their textbook orbits") {
        struct Expected {
            std::string_view key;
            double semi_major_axis_au;
            double eccentricity;
            double inclination_deg; // to the ecliptic
        };
        const Expected expected =
            GENERATE(Expected{"mercury", 0.3871, 0.2056, 7.00}, Expected{"venus", 0.7233, 0.0068, 3.39},
                     Expected{"mars", 1.5237, 0.0934, 1.85}, Expected{"jupiter", 5.203, 0.0484, 1.30},
                     Expected{"saturn", 9.537, 0.0542, 2.49}, Expected{"uranus", 19.19, 0.0472, 0.77},
                     Expected{"neptune", 30.07, 0.0086, 1.77}, Expected{"pluto", 39.48, 0.2488, 17.14});
        CAPTURE(expected.key);

        const stf::RelativeState state = relative_state(expected.key, "sun", epochs::j2000);
        const stf::OrbitalElements orbit = stf::elements_from_state(gm_sun + stf::find_body(expected.key)->gm, state);
        // Osculating elements wander around the mean ones because the planets disturb each other.
        CHECK_THAT(orbit.semi_major_axis / au, WithinRel(expected.semi_major_axis_au, 0.01));
        CHECK_THAT(orbit.eccentricity, WithinAbs(expected.eccentricity, 0.006));
        CHECK_THAT(orbit.inclination * 180.0 / 3.14159265358979, WithinAbs(expected.inclination_deg, 0.05));
    }

    SECTION("the Earth is near perihelion in early January, moving at 30.3 km/s") {
        const stf::RelativeState earth = relative_state("earth", "sun", epochs::j2000);
        CHECK_THAT(earth.position.norm() / au, WithinAbs(0.9833, 0.0002));
        CHECK_THAT(earth.velocity.norm(), WithinAbs(30.29e3, 0.03e3));
        // The frame is the ecliptic: the Earth stays in the x-y plane, moving anticlockwise.
        CHECK(std::abs(earth.position.z()) < 10'000.0 * km);
        CHECK(earth.position.cross(earth.velocity).z() > 0.0);
    }

    SECTION("the Moon is where the Moon should be") {
        const double mu = stf::find_body("earth")->gm + stf::find_body("moon")->gm;
        for (const double jd :
             {epochs::j2000, epochs::j2000_plus_30_days, epochs::j2000_plus_1_year, epochs::j2000_plus_10_years}) {
            CAPTURE(jd);
            const stf::RelativeState moon = relative_state("moon", "earth", jd);
            CHECK(moon.position.norm() > 356'000.0 * km);
            CHECK(moon.position.norm() < 407'000.0 * km);
            const stf::OrbitalElements orbit = stf::elements_from_state(mu, moon);
            CHECK_THAT(orbit.inclination * 180.0 / 3.14159265358979, WithinAbs(5.15, 0.2));
            CHECK_THAT(stf::orbital_period(mu, orbit.semi_major_axis) / stf::constants::day, WithinAbs(27.3, 0.8));
        }
    }

    SECTION("the origin is the barycentre of the solar system") {
        std::vector<double> gm;
        stf::State state;
        for (const stf::BodyInfo& body : stf::body_catalogue()) {
            const stf::EphemerisRecord* record = stf::reference_ephemeris(body.key)->at(epochs::j2000);
            gm.push_back(body.gm);
            state.add(record->position, record->velocity);
        }
        const stf::Invariants result = stf::invariants(gm, state);
        INFO("barycentre of the eleven bodies: " << result.barycenter().norm() / km << " km from the origin, moving at "
                                                 << result.barycenter_velocity().norm() << " m/s");
        // The Sun alone is a million km from the barycentre. What remains here is the pull of the
        // asteroids and Kuiper-belt objects that JPL includes and the catalogue does not.
        CHECK(stf::reference_ephemeris("sun")->at(epochs::j2000)->position.norm() > 1.0e6 * km);
        CHECK(result.barycenter().norm() < 500.0 * km);
        CHECK(result.barycenter_velocity().norm() < 1.0e-3);
    }
}

TEST_CASE("every spacecraft has no mass and a path of its own from JPL", "[scenario][catalogue][spacecraft]") {
    const auto craft = stf::spacecraft_catalogue();
    for (std::size_t i = 0; i < craft.size(); ++i) {
        const stf::BodyInfo& one = craft[i];
        CAPTURE(one.key);
        CHECK(one.kind == stf::BodyKind::spacecraft);
        CHECK(one.gm == 0.0);
        CHECK(one.radius > 0.0);
        CHECK(one.radius < 15.0); // half the largest size: none is 30 m across
        CHECK(stf::find_body(one.key) == &one);
        const stf::EphemerisTable* table = stf::reference_ephemeris(one.key);
        REQUIRE(table != nullptr);
        CHECK(table->target_id == one.horizons_id);
        CHECK(table->source != "DE441");   // its navigators' trajectory, not the planets' tables
        CHECK(table->records.size() >= 2); // a start and a check
        for (std::size_t j = 0; j < i; ++j) {
            CHECK(craft[j].key != one.key);
            CHECK(craft[j].horizons_id != one.horizons_id);
        }
    }
}
