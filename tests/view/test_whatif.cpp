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

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>
#include <system_error>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.view;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Scenario;
using stf::Vec3;
using stf::view::BodyChange;
using stf::view::Fate;
using stf::view::Forecast;

namespace {

constexpr std::size_t earth = 0; // of "earth-moon"
constexpr std::size_t moon = 1;

// The Earth and Moon with the Moon's speed around the Earth multiplied.
Scenario moon_at_speed(double factor) {
    return stf::view::changed(*stf::make_scenario("earth-moon"), {.body = 1, .around = 0, .speed = factor});
}

// When a simulation of the scenario, with Newton's gravity, has two bodies meet.
// The forecast is for two point masses alone: so is the simulation it is checked against.
double time_of_impact(const Scenario& scenario) {
    stf::Simulation simulation(scenario, {.model = stf::GravityModel::newtonian, .effects = {}});
    int steps = 0;
    while (simulation.step().converged) {
        REQUIRE(++steps < 100'000);
    }
    REQUIRE(simulation.impact().has_value());
    return simulation.impact()->time;
}

} // namespace

TEST_CASE("a change to a body is made relative to another", "[view][whatif]") {
    const Scenario before = *stf::make_scenario("earth-moon");
    const stf::RelativeState was = stf::relative_state(before, moon, earth);

    const Scenario faster = stf::view::changed(before, {.body = 1, .around = 0, .speed = 1.5});
    CHECK_THAT(stf::relative_state(faster, moon, earth).velocity.norm(), WithinRel(1.5 * was.velocity.norm(), 1e-12));
    CHECK_THAT(stf::relative_state(faster, moon, earth).position.norm(), WithinRel(was.position.norm(), 1e-12));
    CHECK(faster.gm == before.gm);

    const Scenario closer = stf::view::changed(before, {.body = 1, .around = 0, .distance = 0.25});
    CHECK_THAT(stf::relative_state(closer, moon, earth).position.norm(), WithinRel(0.25 * was.position.norm(), 1e-12));
    CHECK_THAT(stf::relative_state(closer, moon, earth).velocity.norm(), WithinRel(was.velocity.norm(), 1e-12));
    // In the same direction as before.
    CHECK(stf::relative_state(closer, moon, earth).position.normalized().dot(was.position.normalized()) > 1.0 - 1e-12);

    const Scenario heavier = stf::view::changed(before, {.body = 1, .around = 0, .mass = 81.0});
    CHECK(heavier.gm[moon] == 81.0 * before.gm[moon]);
    CHECK(heavier.gm[earth] == before.gm[earth]);
    CHECK(heavier.state.position[moon] == before.state.position[moon]);

    // All three at once: as heavy as asked, where asked, as fast as asked.
    const Scenario all =
        stf::view::changed(before, {.body = 1, .around = 0, .speed = 0.5, .distance = 2.0, .mass = 3.0});
    CHECK(all.gm[moon] == 3.0 * before.gm[moon]);
    CHECK_THAT(stf::relative_state(all, moon, earth).position.norm(), WithinRel(2.0 * was.position.norm(), 1e-12));
    CHECK_THAT(stf::relative_state(all, moon, earth).velocity.norm(), WithinRel(0.5 * was.velocity.norm(), 1e-12));

    // A change that names no pair of bodies changes nothing.
    for (const BodyChange& bad :
         {BodyChange{.body = -1, .around = 0, .speed = 2.0}, BodyChange{.body = 1, .around = 1, .speed = 2.0},
          BodyChange{.body = 1, .around = 2, .speed = 2.0}, BodyChange{.body = 2, .around = 0, .speed = 2.0},
          BodyChange{.body = 1, .around = -1, .mass = 2.0}}) {
        CHECK_FALSE(bad.valid(2));
        const Scenario same = stf::view::changed(before, bad);
        CHECK(same.state.velocity[moon] == before.state.velocity[moon]);
        CHECK(same.gm == before.gm);
    }
    CHECK(BodyChange{.body = 1, .around = 0}.valid(2));
    CHECK_FALSE(BodyChange{.body = 1, .around = 0}.changes());
    CHECK(BodyChange{.body = 1, .around = 0, .speed = 1.01}.changes());
    CHECK(BodyChange{.body = 1, .around = 0, .distance = 0.99}.changes());
    CHECK(BodyChange{.body = 1, .around = 0, .mass = 2.0}.changes());
}

TEST_CASE("the forecast for the Moon as it is: an orbit of a month", "[view][whatif]") {
    const Scenario scenario = *stf::make_scenario("earth-moon");
    const Forecast forecast = stf::view::forecast(scenario, moon, earth);
    const stf::RelativeState relative = stf::relative_state(scenario, moon, earth);
    const double mu = scenario.gm[earth] + scenario.gm[moon];

    CHECK(forecast.distance == relative.position.norm());
    CHECK(forecast.speed == relative.velocity.norm());
    CHECK_THAT(forecast.circular_speed, WithinRel(std::sqrt(mu / forecast.distance), 1e-14));
    CHECK_THAT(forecast.escape_speed, WithinRel(std::numbers::sqrt2 * forecast.circular_speed, 1e-14));
    CHECK_THAT(forecast.touching, WithinRel(6'371'000.0 + 1'737'400.0, 1e-3));
    CHECK(forecast.fate == Fate::orbits);
    CHECK_FALSE(forecast.until_impact.has_value());
    CHECK(forecast.rival == -1); // nothing else is there

    // The same orbit as its elements say.
    const stf::OrbitalElements elements = stf::elements_from_state(mu, relative);
    CHECK_THAT(forecast.nearest, WithinRel(elements.semi_major_axis * (1.0 - elements.eccentricity), 1e-10));
    CHECK_THAT(forecast.farthest, WithinRel(elements.semi_major_axis * (1.0 + elements.eccentricity), 1e-10));
    CHECK_THAT(forecast.period, WithinRel(stf::orbital_period(mu, elements.semi_major_axis), 1e-10));
    CHECK(forecast.nearest > 3.5e8);
    CHECK(forecast.farthest < 4.1e8);
    CHECK_THAT(forecast.period / stf::constants::day, WithinAbs(27.3, 0.5));

    // Seen from the other, it is the same orbit.
    const Forecast other = stf::view::forecast(scenario, earth, moon);
    CHECK_THAT(other.period, WithinRel(forecast.period, 1e-12));
    CHECK_THAT(other.nearest, WithinRel(forecast.nearest, 1e-12));
}

TEST_CASE("a little more speed and the Moon leaves; a lot less and it falls", "[view][whatif]") {
    // Escape takes the square root of two times the speed of a circle: 41 % more.
    const Scenario as_it_is = *stf::make_scenario("earth-moon");
    const Forecast now = stf::view::forecast(as_it_is, moon, earth);
    const double to_escape = now.escape_speed / now.speed;
    CHECK(to_escape > 1.3);
    CHECK(to_escape < 1.5);

    const Forecast leaving = stf::view::forecast(moon_at_speed(to_escape * 1.001), moon, earth);
    CHECK(leaving.fate == Fate::escapes);
    CHECK(leaving.farthest == std::numeric_limits<double>::infinity());
    CHECK(leaving.period == std::numeric_limits<double>::infinity());
    CHECK_FALSE(leaving.until_impact.has_value());
    CHECK_THAT(leaving.speed, WithinRel(1.001 * leaving.escape_speed, 1e-9));

    const Forecast staying = stf::view::forecast(moon_at_speed(to_escape * 0.999), moon, earth);
    CHECK(staying.fate == Fate::orbits);
    CHECK(staying.farthest > 100.0 * now.farthest); // but very far out
    CHECK(std::isfinite(staying.period));

    // Slower, its orbit comes closer to the Earth; slow enough, into it.
    const Forecast slower = stf::view::forecast(moon_at_speed(0.5), moon, earth);
    CHECK(slower.fate == Fate::orbits);
    CHECK(slower.nearest < 0.2 * now.nearest);
    CHECK(slower.nearest > slower.touching);
    CHECK(slower.farthest >= now.distance); // and no further out than it is now, or hardly
    CHECK(slower.farthest < 1.001 * now.distance);

    const Forecast grazing = stf::view::forecast(moon_at_speed(0.1), moon, earth);
    CHECK(grazing.fate == Fate::hits);
    CHECK(grazing.nearest < grazing.touching);
    CHECK(grazing.nearest > 1.0e6); // were they points, it would pass 1900 km from the centre
    REQUIRE(grazing.until_impact.has_value());

    const Forecast stopped = stf::view::forecast(moon_at_speed(0.0), moon, earth);
    CHECK(stopped.fate == Fate::hits);
    CHECK(stopped.speed < 1.0e-9); // nothing but rounding
    CHECK(stopped.nearest < 1.0e-9);
    REQUIRE(stopped.until_impact.has_value());
    CHECK(*stopped.until_impact > *grazing.until_impact * 0.99);
    CHECK_THAT(*stopped.until_impact / stf::constants::day, WithinAbs(5.0, 0.5));

    // Backwards it is the same path the other way round: between them, the two ways take one
    // revolution less the part of it that lies inside the Earth.
    const Forecast backwards = stf::view::forecast(moon_at_speed(-0.1), moon, earth);
    CHECK(backwards.fate == Fate::hits);
    CHECK_THAT(backwards.period, WithinRel(grazing.period, 1e-12));
    REQUIRE(backwards.until_impact.has_value());
    CHECK(*backwards.until_impact + *grazing.until_impact < grazing.period);
    CHECK(*backwards.until_impact + *grazing.until_impact > 0.99 * grazing.period);
}

TEST_CASE("the forecast of an impact is when the simulation has the two meet", "[view][whatif][integration]") {
    for (const double factor : {0.0, 0.1, 0.14, -0.1}) {
        CAPTURE(factor);
        const Scenario scenario = moon_at_speed(factor);
        const Forecast forecast = stf::view::forecast(scenario, moon, earth);
        REQUIRE(forecast.fate == Fate::hits);
        REQUIRE(forecast.until_impact.has_value());
        CHECK_THAT(time_of_impact(scenario), WithinRel(*forecast.until_impact, 1e-7));
    }
    // Sent on its way out first, on an orbit that comes back into the Earth: once out to the
    // farthest point, and in again.
    Scenario scenario = moon_at_speed(0.1);
    stf::RelativeState relative = stf::relative_state(scenario, moon, earth);
    relative.velocity += 300.0 * relative.position.normalized();
    stf::set_relative_state(scenario, moon, earth, relative);
    const Forecast forecast = stf::view::forecast(scenario, moon, earth);
    REQUIRE(forecast.fate == Fate::hits);
    CHECK(forecast.farthest > 1.04 * forecast.distance);
    CHECK(*forecast.until_impact > 6.0 * stf::constants::day);
    CHECK_THAT(time_of_impact(scenario), WithinRel(*forecast.until_impact, 1e-7));
    // Sent inwards instead, it gets there sooner than from rest.
    relative.velocity -= 600.0 * relative.position.normalized();
    stf::set_relative_state(scenario, moon, earth, relative);
    const Forecast inwards = stf::view::forecast(scenario, moon, earth);
    REQUIRE(inwards.fate == Fate::hits);
    CHECK(*inwards.until_impact < 4.5 * stf::constants::day);
    CHECK_THAT(time_of_impact(scenario), WithinRel(*inwards.until_impact, 1e-7));
}

TEST_CASE("a body that comes in too fast to be held hits only if it is aimed", "[view][whatif]") {
    Scenario scenario = *stf::make_scenario("earth-moon");
    const Vec3 outwards = stf::relative_state(scenario, moon, earth).position.normalized();
    const stf::RelativeState there = stf::relative_state(scenario, moon, earth);
    // Straight at the Earth at 5 km/s, three times the speed of escape out there.
    stf::set_relative_state(scenario, moon, earth, {.position = there.position, .velocity = -5000.0 * outwards});
    const Forecast aimed = stf::view::forecast(scenario, moon, earth);
    CHECK(aimed.speed > aimed.escape_speed);
    CHECK(aimed.fate == Fate::hits);
    CHECK_FALSE(aimed.until_impact.has_value()); // given for closed paths only
    CHECK(std::isinf(aimed.period));
    // Straight away from it at the same speed: gone.
    stf::set_relative_state(scenario, moon, earth, {.position = there.position, .velocity = 5000.0 * outwards});
    CHECK(stf::view::forecast(scenario, moon, earth).fate == Fate::escapes);
    // Past it, at the same speed across: it swings by and leaves.
    stf::set_relative_state(scenario, moon, earth,
                            {.position = there.position, .velocity = there.velocity.normalized() * 5000.0});
    const Forecast passing = stf::view::forecast(scenario, moon, earth);
    CHECK(passing.fate == Fate::escapes);
    CHECK(passing.nearest > passing.touching);

    // Bodies without mass hold nothing.
    Scenario dust = *stf::make_scenario("earth-moon");
    stf::set_gm(dust, 0, 0.0);
    stf::set_gm(dust, 1, 0.0);
    const Forecast free = stf::view::forecast(dust, moon, earth);
    CHECK(free.fate == Fate::escapes);
    CHECK(free.circular_speed == 0.0);
    CHECK(free.escape_speed == 0.0);
    CHECK(free.nearest == free.distance);
}

TEST_CASE("with the Sun there, the Earth holds a moon only so far out", "[view][whatif]") {
    const Scenario scenario = *stf::make_scenario("sun-earth-moon");
    constexpr std::size_t sun_3 = 0;
    constexpr std::size_t earth_3 = 1;
    constexpr std::size_t moon_3 = 2;
    const Forecast forecast = stf::view::forecast(scenario, moon_3, earth_3);
    CHECK(forecast.fate == Fate::orbits);
    CHECK(forecast.rival == static_cast<int>(sun_3));
    // The Hill radius of the Earth: its distance from the Sun times the cube root of a third
    // of the ratio of the masses. One and a half million km.
    const double apart = (scenario.state.position[earth_3] - scenario.state.position[sun_3]).norm();
    CHECK_THAT(forecast.reach, WithinRel(apart * std::cbrt(scenario.gm[earth_3] / (3.0 * scenario.gm[sun_3])), 1e-12));
    CHECK_THAT(forecast.reach, WithinRel(1.5e9, 0.03));
    CHECK(forecast.farthest < 0.5 * forecast.reach);

    // The Earth around the Sun has no rival; nor has the Moon around the Sun.
    CHECK(stf::view::forecast(scenario, earth_3, sun_3).rival == -1);
    CHECK(stf::view::forecast(scenario, moon_3, sun_3).rival == -1);
    CHECK(stf::view::forecast(scenario, earth_3, sun_3).fate == Fate::orbits);
    CHECK_THAT(stf::view::forecast(scenario, earth_3, sun_3).period / stf::constants::day, WithinAbs(365.25, 1.0));

    const std::string as_it_is = stf::view::describe(forecast, scenario, moon_3, earth_3);
    CHECK_THAT(as_it_is, ContainsSubstring("With that it stays in orbit, between "));
    CHECK_THAT(as_it_is, !ContainsSubstring("holds a satellite"));

    // A third faster: the two alone would keep it, but the orbit reaches past where the Earth
    // can hold it against the Sun.
    const Scenario faster = stf::view::changed(scenario, {.body = 2, .around = 1, .speed = 1.3});
    const Forecast wide = stf::view::forecast(faster, moon_3, earth_3);
    CHECK(wide.fate == Fate::orbits);
    CHECK(wide.farthest > wide.reach);
    const std::string words = stf::view::describe(wide, faster, moon_3, earth_3);
    CHECK_THAT(words, ContainsSubstring("With that it stays in orbit, between "));
    CHECK_THAT(words, ContainsSubstring(
                          "But the Earth holds a satellite against the pull of the Sun only up to 1.472 million km: "));
    CHECK_THAT(words, ContainsSubstring("out there the Sun takes it."));

    // A sixth faster: inside, but more than half way out.
    const Scenario a_little = stf::view::changed(scenario, {.body = 2, .around = 1, .speed = 1.17});
    const Forecast between = stf::view::forecast(a_little, moon_3, earth_3);
    REQUIRE(between.farthest > 0.5 * between.reach);
    REQUIRE(between.farthest < between.reach);
    CHECK_THAT(stf::view::describe(between, a_little, moon_3, earth_3),
               ContainsSubstring("orbits that wide seldom last."));
}

TEST_CASE("the forecast is put in sentences", "[view][whatif]") {
    const Scenario as_it_is = *stf::make_scenario("earth-moon");
    const std::string orbit = stf::view::describe(stf::view::forecast(as_it_is, moon, earth), as_it_is, moon, earth);
    // At the start of the year 2000 the Moon was near its farthest from the Earth, and slow.
    CHECK(orbit ==
          "402 400 km from the Earth, moving at 974 m/s. To stay on a circle there it needs 1.00 km/s; to get away for "
          "good, 1.42 km/s.\n\n"
          "With that it stays in orbit, between 357 800 km and 406 000 km from the Earth, once around in 27.02 d.\n\n"
          "This is what the Moon and the Earth alone would do. The simulation works out what happens with every body "
          "in it.");

    const Scenario fast = moon_at_speed(1.5);
    const std::string leaving = stf::view::describe(stf::view::forecast(fast, moon, earth), fast, moon, earth);
    CHECK_THAT(leaving, ContainsSubstring("With that it leaves the Earth and does not come back."));
    CHECK_THAT(leaving, !ContainsSubstring("stays in orbit"));

    const Scenario still = moon_at_speed(0.0);
    const std::string falling = stf::view::describe(stf::view::forecast(still, moon, earth), still, moon, earth);
    CHECK_THAT(falling, ContainsSubstring("402 400 km from the Earth, at rest relative to it. To stay on a circle"));
    CHECK_THAT(falling, ContainsSubstring(
                            "Its path leads straight to the Earth, and the two touch when their centres are 8 108 km "
                            "apart: it hits the Earth, in 5.161 d."));
    CHECK_THAT(falling, !ContainsSubstring("stays in orbit"));

    const Scenario slow = moon_at_speed(0.1);
    const std::string grazing = stf::view::describe(stf::view::forecast(slow, moon, earth), slow, moon, earth);
    CHECK_THAT(grazing, ContainsSubstring("moving at 97.4 m/s."));
    CHECK_THAT(grazing, ContainsSubstring("Its path leads to within 1 9"));
    CHECK_THAT(grazing, ContainsSubstring(
                            " km of the centre of the Earth, and the two touch at 8 108 km: it hits the Earth, in "));

    // Without a time, when the path is open.
    Scenario scenario = as_it_is;
    const stf::RelativeState there = stf::relative_state(scenario, moon, earth);
    stf::set_relative_state(scenario, moon, earth,
                            {.position = there.position, .velocity = -5000.0 * there.position.normalized()});
    const std::string aimed = stf::view::describe(stf::view::forecast(scenario, moon, earth), scenario, moon, earth);
    CHECK_THAT(aimed, ContainsSubstring("it hits the Earth.\n"));
}

TEST_CASE("the kinds of body on offer are typical ones, from the lightest to the heaviest", "[view][whatif][own]") {
    namespace nominal = stf::constants::nominal;
    const auto kinds = stf::view::body_templates();
    REQUIRE(kinds.size() == 12);
    // After the bodies, a spacecraft: no mass, and so not one of the row from light to heavy.
    const stf::view::BodyTemplate& craft = kinds.back();
    CHECK(craft.name == "Spacecraft");
    CHECK(craft.kind == stf::BodyKind::spacecraft);
    CHECK(craft.gm == 0.0);
    CHECK(craft.radius == 1.65);
    CHECK_FALSE(craft.note.empty());
    for (std::size_t i = 0; i + 1 < kinds.size(); ++i) {
        CAPTURE(kinds[i].name);
        CHECK(kinds[i].kind != stf::BodyKind::spacecraft);
        CHECK(kinds[i].gm > 0.0);
        CHECK(kinds[i].radius > 0.0);
        CHECK_FALSE(kinds[i].name.empty());
        CHECK_FALSE(kinds[i].note.empty());
        if (i > 0) {
            CHECK(kinds[i].gm >= kinds[i - 1].gm);
            CHECK(kinds[i].name != kinds[i - 1].name);
        }
        // A black hole is as large as its horizon; everything else is larger than its own.
        if (kinds[i].kind == stf::BodyKind::black_hole) {
            CHECK(kinds[i].radius == stf::horizon_radius(kinds[i].gm));
        } else {
            CHECK(kinds[i].radius > 2.0 * stf::horizon_radius(kinds[i].gm));
        }
    }
    CHECK(kinds[0].name == "Moon like ours"); // what is put in unless another is chosen
    CHECK(kinds[0].gm == stf::constants::de440::gm_moon);
    CHECK(kinds[1].gm == nominal::gm_earth);
    CHECK(kinds[1].radius == nominal::earth_radius);
    CHECK(kinds[0].radius == 1.7374e6);
    CHECK(kinds[2].gm == nominal::gm_jupiter);
    CHECK(kinds[2].radius == nominal::jupiter_radius);
    CHECK(kinds[3].kind == stf::BodyKind::star);
    CHECK(kinds[3].gm == 0.12 * nominal::gm_sun);
    CHECK(kinds[3].radius == 0.15 * nominal::solar_radius);
    CHECK(kinds[4].kind == stf::BodyKind::white_dwarf);
    CHECK(kinds[4].gm == 0.6 * nominal::gm_sun);
    CHECK(kinds[4].radius == 0.0126 * nominal::solar_radius);
    CHECK(kinds[0].kind == stf::BodyKind::ordinary);
    CHECK(kinds[1].kind == stf::BodyKind::ordinary);
    CHECK(kinds[2].kind == stf::BodyKind::ordinary);
    CHECK(kinds[9].kind == stf::BodyKind::black_hole);
    CHECK(kinds[5].gm == nominal::gm_sun);
    CHECK(kinds[5].radius == nominal::solar_radius);
    CHECK(kinds[5].kind == stf::BodyKind::star);
    CHECK(kinds[6].kind == stf::BodyKind::neutron_star);
    CHECK(kinds[6].gm == 1.4 * nominal::gm_sun);
    CHECK(kinds[6].radius == 12.0e3);
    CHECK(kinds[7].name == "Magnetar"); // a neutron star to gravity
    CHECK(kinds[7].kind == stf::BodyKind::neutron_star);
    CHECK(kinds[7].gm == kinds[6].gm);
    CHECK(kinds[7].radius == kinds[6].radius);
    CHECK(kinds[8].kind == stf::BodyKind::black_hole);
    CHECK(kinds[8].gm == 10.0 * nominal::gm_sun);
    CHECK(kinds[9].gm == 4.3e6 * nominal::gm_sun);
    CHECK(kinds[10].gm == 1.0e9 * nominal::gm_sun);
    CHECK(kinds[10].kind == stf::BodyKind::black_hole);
}

TEST_CASE("a body can be put into a scenario on a circle around another", "[view][whatif][own]") {
    constexpr std::size_t a_moon = 0; // of the kinds
    constexpr std::size_t a_planet = 1;
    const Scenario earth_moon = *stf::make_scenario("earth-moon");
    // Halfway to the Moon is the place suggested around the Earth; around a body alone, 50 radii.
    const double to_moon = (earth_moon.state.position[1] - earth_moon.state.position[0]).norm();
    CHECK(stf::view::suggest_distance(earth_moon, 0) == 0.5 * to_moon);
    CHECK(stf::view::suggest_distance(earth_moon, 1) == 0.5 * to_moon);
    CHECK(stf::view::suggest_distance(earth_moon, 7) == 0.0);
    const Scenario three = *stf::make_scenario("sun-earth-moon");
    // The nearest neighbour of the Sun at this moment is the Moon, which is on the Sun's side of the Earth.
    REQUIRE((three.state.position[2] - three.state.position[0]).norm() <
            (three.state.position[1] - three.state.position[0]).norm());
    CHECK(stf::view::suggest_distance(three, 0) == 0.5 * (three.state.position[2] - three.state.position[0]).norm());
    CHECK(stf::view::suggest_distance(three, 2) == 0.5 * (three.state.position[2] - three.state.position[1]).norm());
    const Scenario alone = *stf::view::without_body(earth_moon, 1);
    CHECK(stf::view::suggest_distance(alone, 0) == 50.0 * alone.bodies[0].radius);

    // A second moon, a tenth as far as ours, in the direction of +y.
    const double distance = 0.1 * to_moon;
    const auto with = stf::view::with_body(
        earth_moon,
        {.kind = a_moon, .name = "Second moon", .around = 0, .distance = distance, .bearing = 0.5 * std::numbers::pi});
    REQUIRE(with.has_value());
    const Scenario& system = with->scenario;
    REQUIRE(system.state.size() == 3);
    CHECK(with->body == 2);
    CHECK(with->around == 0);
    CHECK(system.bodies[2].name == "Second moon");
    CHECK(system.bodies[2].key == "second-moon");
    CHECK(system.bodies[2].kind == stf::BodyKind::ordinary);
    CHECK(system.bodies[2].radius == 1.7374e6);
    CHECK(system.gm[2] == stf::constants::de440::gm_moon);
    CHECK(system.bodies[2].gm == stf::constants::de440::gm_moon);
    const Vec3 offset = system.state.position[2] - system.state.position[0];
    const Vec3 velocity = system.state.velocity[2] - system.state.velocity[0];
    CHECK_THAT(offset.norm(), WithinRel(distance, 1e-12));
    CHECK_THAT(offset.y(), WithinRel(distance, 1e-12));
    CHECK(std::abs(offset.z()) < 1e-9 * distance);
    // On a circle: square to the line between the two, at the speed for it, anticlockwise from +z.
    CHECK_THAT(velocity.norm(),
               WithinRel(std::sqrt((earth_moon.gm[0] + stf::constants::de440::gm_moon) / distance), 1e-12));
    CHECK(std::abs(velocity.dot(offset)) < 1e-9 * velocity.norm() * distance);
    CHECK(offset.x() * velocity.y() - offset.y() * velocity.x() > 0.0);
    const Forecast forecast = stf::view::forecast(system, with->body, with->around);
    CHECK(forecast.fate == Fate::orbits);
    CHECK_THAT(forecast.nearest, WithinRel(distance, 1e-6)); // a circle to the square root of rounding
    CHECK_THAT(forecast.farthest, WithinRel(distance, 1e-6));
    // In the direction asked for: at no bearing it lies along +x.
    const auto along_x = stf::view::with_body(earth_moon, {.kind = a_moon, .around = 0, .distance = distance});
    REQUIRE(along_x.has_value());
    CHECK_THAT((along_x->scenario.state.position[2] - along_x->scenario.state.position[0]).x(),
               WithinRel(distance, 1e-12));
    // The Moon and the Earth are where they were relative to each other, and the three are at
    // rest at their centre of mass.
    CHECK(((system.state.position[1] - system.state.position[0]) -
           (earth_moon.state.position[1] - earth_moon.state.position[0]))
              .norm() < 1e-6);
    Vec3 momentum = Vec3::Zero();
    Vec3 centre = Vec3::Zero();
    for (std::size_t i = 0; i < 3; ++i) {
        momentum += system.gm[i] * system.state.velocity[i];
        centre += system.gm[i] * system.state.position[i];
    }
    CHECK(momentum.norm() < 1e-9 * system.gm[0] * 1000.0);
    CHECK(centre.norm() < 1e-9 * system.gm[0] * to_moon);
    // The step suits the fastest orbit there now is: the new moon's, of less than a day.
    CHECK(earth_moon.suggested_step == 3600.0);
    CHECK(system.suggested_step == 120.0);
    CHECK(system.suggested_step == stf::suggest_step(system.gm, system.state));

    // A name left out is the kind's; a name already taken is made to differ, and the key with it.
    const auto unnamed = stf::view::with_body(system, {.kind = a_moon, .around = 0, .distance = 2.0 * distance});
    REQUIRE(unnamed.has_value());
    CHECK(unnamed->scenario.bodies[3].name == "Moon like ours");
    CHECK(unnamed->scenario.bodies[3].key == "moon-like-ours");
    const auto twin =
        stf::view::with_body(system, {.kind = a_moon, .name = "Second moon", .around = 0, .distance = 2.0 * distance});
    REQUIRE(twin.has_value());
    CHECK(twin->scenario.bodies[3].name == "Second moon 2");
    CHECK(twin->scenario.bodies[3].key == "second-moon-2");
    const auto triplet = stf::view::with_body(
        twin->scenario, {.kind = a_moon, .name = "Second moon", .around = 0, .distance = 3.0 * distance});
    REQUIRE(triplet.has_value());
    CHECK(triplet->scenario.bodies[4].name == "Second moon 3");

    // A spacecraft, which has no mass: on its circle like any other, and nothing changes for
    // the bodies that were there.
    constexpr std::size_t a_craft = 11;
    REQUIRE(stf::view::body_templates()[a_craft].kind == stf::BodyKind::spacecraft);
    const auto probe =
        stf::view::with_body(earth_moon, {.kind = a_craft, .name = "Probe", .around = 0, .distance = distance});
    REQUIRE(probe.has_value());
    const Scenario& flown = probe->scenario;
    REQUIRE(flown.state.size() == 3);
    CHECK(probe->body == 2);
    CHECK(flown.bodies[2].name == "Probe");
    CHECK(flown.bodies[2].kind == stf::BodyKind::spacecraft);
    CHECK(flown.gm[2] == 0.0);
    CHECK(flown.bodies[2].gm == 0.0);
    CHECK(flown.bodies[2].radius == 1.65);
    const Vec3 from_earth = flown.state.position[2] - flown.state.position[0];
    const Vec3 past_earth = flown.state.velocity[2] - flown.state.velocity[0];
    CHECK_THAT(from_earth.norm(), WithinRel(distance, 1e-12));
    CHECK_THAT(past_earth.norm(), WithinRel(std::sqrt(earth_moon.gm[0] / distance), 1e-12)); // the Earth's mass alone
    CHECK(std::abs(past_earth.dot(from_earth)) < 1e-9 * past_earth.norm() * distance);
    for (std::size_t i = 0; i < 2; ++i) {
        // Their centre of mass is where it was: the craft weighs nothing in it.
        CHECK((flown.state.position[i] - earth_moon.state.position[i]).norm() < 1e-6);
        CHECK((flown.state.velocity[i] - earth_moon.state.velocity[i]).norm() < 1e-12);
        CHECK(flown.gm[i] == earth_moon.gm[i]);
    }
    CHECK(stf::view::forecast(flown, probe->body, probe->around).fate == Fate::orbits);
    // It is the fastest thing there is now, and the step is the one for it.
    CHECK(flown.suggested_step == 120.0);
    // A body can be put around it too: nothing holds it there, so it is put there at rest
    // beside the craft.
    const auto beside = stf::view::with_body(flown, {.kind = a_craft, .around = 2, .distance = 1000.0});
    REQUIRE(beside.has_value());
    CHECK(beside->scenario.bodies[3].name == "Spacecraft");
    CHECK((beside->scenario.state.velocity[3] - beside->scenario.state.velocity[2]).norm() == 0.0);
    CHECK_THAT((beside->scenario.state.position[3] - beside->scenario.state.position[2]).norm(),
               WithinRel(1000.0, 1e-6));

    // Refused: no such kind or body, no distance, or so near that the two would touch.
    CHECK_FALSE(stf::view::with_body(earth_moon, {.kind = 12, .around = 0, .distance = distance}).has_value());
    CHECK_FALSE(stf::view::with_body(earth_moon, {.kind = a_moon, .around = 2, .distance = distance}).has_value());
    CHECK_FALSE(stf::view::with_body(earth_moon, {.kind = a_moon, .around = -1, .distance = distance}).has_value());
    CHECK_FALSE(stf::view::with_body(earth_moon, {.kind = a_moon, .around = 0, .distance = 0.0}).has_value());
    CHECK_FALSE(stf::view::with_body(earth_moon, {.kind = a_moon, .around = 0, .distance = std::nan("")}).has_value());
    CHECK_FALSE(
        stf::view::with_body(earth_moon, {.kind = a_moon, .around = 0, .distance = distance, .bearing = std::nan("")})
            .has_value());
    const double touching = earth_moon.bodies[0].radius + 1.7374e6;
    CHECK_FALSE(stf::view::with_body(earth_moon, {.kind = a_moon, .around = 0, .distance = touching}).has_value());
    CHECK(stf::view::with_body(earth_moon, {.kind = a_moon, .around = 0, .distance = 1.001 * touching}).has_value());

    // Where the first view is of some bodies only, the new one is put among them.
    const Scenario centauri = *stf::make_scenario("alpha-centauri");
    REQUIRE(centauri.framed == 2);
    REQUIRE(centauri.state.size() == 3);
    const auto planet = stf::view::with_body(
        centauri, {.kind = a_planet, .name = "Planet", .around = 2, .distance = 0.05 * stf::constants::au});
    REQUIRE(planet.has_value());
    const Scenario& stars = planet->scenario;
    CHECK(stars.framed == 3);
    REQUIRE(stars.state.size() == 4);
    CHECK(planet->body == 2);
    CHECK(planet->around == 3); // Proxima, moved up one
    CHECK(stars.bodies[2].name == "Planet");
    CHECK(stars.bodies[3].key == centauri.bodies[2].key);
    CHECK(stars.bodies[1].key == centauri.bodies[1].key);
    CHECK(stars.gm[2] == stf::constants::nominal::gm_earth);
    CHECK(stars.gm[3] == centauri.gm[2]);
    CHECK_THAT((stars.state.position[2] - stars.state.position[3]).norm(), WithinRel(0.05 * stf::constants::au, 1e-6));
    CHECK_THAT((stars.state.position[3] - stars.state.position[0]).norm(),
               WithinRel((centauri.state.position[2] - centauri.state.position[0]).norm(), 1e-9));
    CHECK_THAT((stars.state.velocity[3] - stars.state.velocity[0]).norm(),
               WithinRel((centauri.state.velocity[2] - centauri.state.velocity[0]).norm(), 1e-9));
    CHECK_THAT((stars.state.position[1] - stars.state.position[0]).norm(),
               WithinRel((centauri.state.position[1] - centauri.state.position[0]).norm(), 1e-9));
    CHECK(stf::view::forecast(stars, planet->body, planet->around).fate == Fate::orbits);
    // Put around one of the pair, it comes after the pair all the same, and its star stays where it is.
    const auto inner = stf::view::with_body(centauri, {.kind = a_planet, .around = 0, .distance = stf::constants::au});
    REQUIRE(inner.has_value());
    CHECK(inner->body == 2);
    CHECK(inner->around == 0);
    CHECK(inner->scenario.framed == 3);
}

TEST_CASE("a body can be taken out of a scenario", "[view][whatif][own]") {
    const Scenario three = *stf::make_scenario("sun-earth-moon");
    const auto without_moon = stf::view::without_body(three, 2);
    REQUIRE(without_moon.has_value());
    REQUIRE(without_moon->state.size() == 2);
    CHECK(without_moon->bodies[1].key == "earth");
    // The others keep their places relative to each other and are at rest at their centre of mass.
    CHECK(((without_moon->state.position[1] - without_moon->state.position[0]) -
           (three.state.position[1] - three.state.position[0]))
              .norm() < 1e-3);
    const Vec3 momentum =
        without_moon->gm[0] * without_moon->state.velocity[0] + without_moon->gm[1] * without_moon->state.velocity[1];
    CHECK(momentum.norm() < 1e-7 * without_moon->gm[1] * 3.0e4);
    // With the Moon gone the fastest orbit is the Earth's, and the step is the one for a year.
    CHECK(three.suggested_step == 3600.0);
    CHECK(without_moon->suggested_step == 43'200.0);
    CHECK_FALSE(stf::view::without_body(three, 3).has_value());
    // The last body stays.
    const Scenario one = *stf::view::without_body(*without_moon, 1);
    CHECK(one.state.size() == 1);
    CHECK(one.bodies[0].key == "sun");
    CHECK_FALSE(stf::view::without_body(one, 0).has_value());
    // Bodies without mass can be all that is left.
    Scenario dust = *without_moon;
    stf::set_gm(dust, 0, 0.0);
    stf::set_gm(dust, 1, 0.0);
    CHECK(stf::view::without_body(dust, 0).has_value());
}

TEST_CASE("bodies are put into a running session and taken out of it", "[view][whatif][own]") {
    constexpr double day = 86'400.0;
    const Scenario three = *stf::make_scenario("sun-earth-moon");
    stf::view::Session session(three);
    REQUIRE(session.pacer().time_warp() == day);
    REQUIRE(session.simulation().step_size() == 3600.0);
    session.settings().body_scale = 7.0; // something of the view that is the user's
    session.update(1.0);
    REQUIRE(session.simulation().time() > 0.0);

    // The Moon taken out: the system as it is at this moment, less the Moon.
    CHECK_FALSE(stf::view::remove(session, 5));
    CHECK_FALSE(session.changed());
    REQUIRE(stf::view::remove(session, 2));
    CHECK(session.simulation().body_count() == 2);
    CHECK(session.changed());
    CHECK(session.simulation().scenario().epoch_jd_tdb > three.epoch_jd_tdb);
    CHECK(session.simulation().time() == 0.0);
    // Other bodies: the step and the pace are those that suit them (a year takes longer than a
    // month), and the view is the default one of them.
    CHECK(session.simulation().step_size() == 43'200.0);
    CHECK_THAT(session.pacer().time_warp(), WithinRel(10.0 * day, 1e-12));
    CHECK(session.settings().body_scale == stf::view::ViewSettings{}.body_scale);

    // A new moon put in, nearer than ours was: into the system as it is by then.
    session.pacer().set_time_warp(20.0 * day); // twice what suits
    session.update(1.0);
    REQUIRE(session.simulation().time() > 19.0 * day);
    const double epoch_then = session.simulation().scenario().epoch_jd_tdb + session.simulation().time() / day;
    const Vec3 earth_from_sun = session.simulation().state().position[1] - session.simulation().state().position[0];
    REQUIRE(stf::view::add(session, {.kind = 0, .name = "New moon", .around = 1, .distance = 3.0e8}));
    CHECK(session.simulation().body_count() == 3);
    CHECK(session.simulation().scenario().epoch_jd_tdb == epoch_then);
    CHECK(
        (session.simulation().state().position[1] - session.simulation().state().position[0] - earth_from_sun).norm() <
        1.0);
    CHECK(session.simulation().bodies()[2].name == "New moon");
    CHECK(session.simulation().step_size() == 1800.0);
    CHECK_THAT(session.pacer().time_warp(), WithinRel(2.0 * day, 1e-12)); // still twice what suits
    CHECK_FALSE(stf::view::add(session, {.kind = 0, .around = 1, .distance = 1.0}));
    CHECK_FALSE(stf::view::add(session, {.kind = 99, .around = 1, .distance = 3.0e8}));
    CHECK(session.simulation().body_count() == 3);
    // It runs: the new moon goes round the Earth.
    session.update(1.0);
    CHECK(session.simulation().time() > 1.9 * day);
    CHECK_FALSE(session.simulation().impact().has_value());
    CHECK_THAT((session.simulation().state().position[2] - session.simulation().state().position[1]).norm(),
               WithinRel(3.0e8, 0.05));
    (void)session.compose(800, 600);

    // A change to the same bodies keeps the step, the pace and the view.
    session.settings().body_scale = 3.0;
    session.simulation().set_step_size(900.0);
    REQUIRE(stf::view::apply(session, {.body = 2, .around = 1, .speed = 1.1}));
    CHECK(session.simulation().step_size() == 900.0);
    CHECK_THAT(session.pacer().time_warp(), WithinRel(2.0 * day, 1e-12));
    CHECK(session.settings().body_scale == 3.0);
    // Also where it makes the fastest orbit a slower one, which another pace would suit: with
    // the same bodies the pace is the user's.
    REQUIRE(stf::view::apply(session, {.body = 2, .around = 1, .distance = 4.0}));
    const double suited_then = stf::suggest_pace(session.simulation().scenario());
    REQUIRE(suited_then > 2.0 * day);
    CHECK_THAT(session.pacer().time_warp(), WithinRel(2.0 * day, 1e-12));

    // All of it undone: the scenario as it was loaded, with its own step, at the pace that is
    // to what suits it as the pace before was to what suited that.
    session.revert();
    CHECK(session.simulation().body_count() == 3);
    CHECK(session.simulation().bodies()[2].key == "moon");
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().step_size() == 3600.0);
    CHECK_THAT(session.pacer().time_warp(), WithinRel(2.0 * day * (day / suited_then), 1e-12));
}

namespace {

// A directory of its own for a test, removed when the test ends.
struct Scratch {
    std::filesystem::path directory;
    explicit Scratch(std::string_view name)
        : directory(std::filesystem::temp_directory_path() / (std::string("stf-test-") + std::string(name))) {
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
};

} // namespace

TEST_CASE("the running system is kept under a name and found again", "[view][whatif][own][disk]") {
    const Scratch scratch("kept-scenarios");
    const std::filesystem::path directory = scratch.directory / "scenarios"; // not there yet
    CHECK(stf::view::kept_scenarios(directory).empty());
    CHECK(stf::view::kept_scenarios({}).empty());

    // Named after the scenario, in plain letters; never as a built-in one is.
    CHECK(stf::view::kept_file("My pulsars", directory) == directory / "my-pulsars.stf");
    CHECK(stf::view::kept_file("Earth-Moon", directory) == directory / "earth-moon-own.stf");
    CHECK(stf::view::kept_file("OJ 287", directory) == directory / "oj-287-own.stf");
    CHECK(stf::view::kept_file("oj 288", directory) == directory / "oj-288.stf");

    // As it was loaded: the scenario itself under the new name, with its source.
    const Scenario pulsars = *stf::make_scenario("double-pulsar");
    stf::view::Session session(pulsars);
    const auto kept = stf::view::keep(session, "  My pulsars \t", directory);
    REQUIRE(kept.has_value());
    CHECK(*kept == directory / "my-pulsars.stf");
    const auto read = stf::read_scenario_file(*kept);
    REQUIRE(read.has_value());
    CHECK(read->key == "my-pulsars");
    CHECK(read->name == "My pulsars");
    CHECK(read->description == pulsars.description);
    CHECK_FALSE(pulsars.source.empty());
    CHECK(read->source == pulsars.source);
    CHECK(read->epoch_jd_tdb == pulsars.epoch_jd_tdb);
    CHECK(read->suggested_step == pulsars.suggested_step);
    CHECK(read->gm == pulsars.gm);
    CHECK(read->state.position[1] == pulsars.state.position[1]);
    CHECK(read->state.velocity[1] == pulsars.state.velocity[1]);

    // After a while, and a change: the system as it is at this moment, with the step in use.
    session.update(1.0);
    REQUIRE(session.simulation().time() > 0.0);
    REQUIRE(stf::view::add(session, {.kind = 1, .name = "Planet", .around = 0, .distance = 1.0e10}));
    session.simulation().set_step_size(2.0);
    session.update(0.5);
    REQUIRE(session.simulation().time() > 0.0);
    const auto later = stf::view::keep(session, "Pulsars with a planet", directory);
    REQUIRE(later.has_value());
    const auto changed = stf::read_scenario_file(*later);
    REQUIRE(changed.has_value());
    CHECK(changed->key == "pulsars-with-a-planet");
    CHECK(changed->name == "Pulsars with a planet");
    CHECK(changed->description == "Kept from \"" + session.simulation().scenario().name + "\".");
    CHECK_THAT(changed->description, ContainsSubstring(", changed"));
    CHECK(changed->source == "Before it was changed: " + pulsars.source);
    CHECK(changed->suggested_step == 2.0);
    CHECK(changed->state.size() == 3);
    CHECK(changed->epoch_jd_tdb ==
          session.simulation().scenario().epoch_jd_tdb + session.simulation().time() / 86'400.0);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(changed->state.position[i] == session.simulation().state().position[i]);
        CHECK(changed->state.velocity[i] == session.simulation().state().velocity[i]);
    }
    // Loaded again, it goes on from there.
    stf::view::Session again(*changed);
    CHECK(again.simulation().body_count() == 3);
    CHECK(again.simulation().step_size() == 2.0);
    CHECK_FALSE(again.changed());

    // Kept again under the same name, it takes the place of what was kept.
    session.revert();
    const auto replaced = stf::view::keep(session, "Pulsars with a planet", directory);
    REQUIRE(replaced.has_value());
    CHECK(*replaced == *later);
    CHECK(stf::read_scenario_file(*replaced)->state.size() == 2);

    // Without a name, or a place, nothing is kept.
    const auto nameless = stf::view::keep(session, " \t ", directory);
    REQUIRE_FALSE(nameless.has_value());
    CHECK(nameless.error() == "A scenario needs a name to be kept under.");
    const auto nowhere = stf::view::keep(session, "Somewhere", {});
    REQUIRE_FALSE(nowhere.has_value());
    CHECK(nowhere.error() == "There is no place to keep scenarios in.");

    // What is kept there, by file name, with what is wrong with those that cannot be read.
    std::ofstream(directory / "broken.stf") << "name = Broken\n[body]\ngm = heavy\n";
    std::ofstream(directory / "notes.txt") << "not a scenario\n";
    std::ofstream(directory / "zeta.stf") << "scenario = by-hand\nname = By hand\ndescription = Written in an editor.\n"
                                             "[body]\ngm = 1e20\nposition = 0 0 0\nvelocity = 0 0 0\n";
    const auto list = stf::view::kept_scenarios(directory);
    REQUIRE(list.size() == 4);
    CHECK(list[3].file == directory / "zeta.stf");
    CHECK(list[3].key == "by-hand");
    CHECK(list[3].name == "By hand");
    CHECK(list[3].description == "Written in an editor.");
    CHECK(list[3].error.empty());
    CHECK(list[0].file == directory / "broken.stf");
    CHECK(list[0].key == "broken");
    CHECK(list[0].name == "broken");
    CHECK(list[0].error ==
          (directory / "broken.stf").string() + ": line 3: gm needs a number that is not negative, got 'heavy'");
    CHECK(list[1].file == directory / "my-pulsars.stf");
    CHECK(list[1].key == "my-pulsars");
    CHECK(list[1].name == "My pulsars");
    CHECK(list[1].description == pulsars.description);
    CHECK(list[1].error.empty());
    CHECK(list[2].name == "Pulsars with a planet");
    CHECK(list[2].error.empty());
}

TEST_CASE("masses and impacts are put in words", "[view][whatif]") {
    namespace de440 = stf::constants::de440;
    CHECK(stf::view::describe_mass(de440::gm_moon) == "7.35e22 kg (0.0123 Earth masses)");
    CHECK(stf::view::describe_mass(de440::gm_earth) == "5.97e24 kg (1.00 Earth mass)");
    CHECK(stf::view::describe_mass(de440::gm_sun) == "1.99e30 kg (1.00 solar mass)");
    // Black holes: thousands of Suns as a number, millions and billions in words.
    CHECK(stf::view::describe_mass(4.3e6 * de440::gm_sun) == "8.55e36 kg (4.30 million solar masses)");
    CHECK(stf::view::describe_mass(18.35e9 * de440::gm_sun) == "3.65e40 kg (18.4 billion solar masses)");
    CHECK(stf::view::describe_mass(1.5e8 * de440::gm_sun) == "2.98e38 kg (150 million solar masses)");
    CHECK(stf::view::describe_mass(2500.0 * de440::gm_sun) == "4.97e33 kg (2500 solar masses)");
    CHECK(stf::view::describe_mass(999.4 * de440::gm_sun) == "1.99e33 kg (999 solar masses)");
    CHECK(stf::view::describe_mass(999.96e3 * de440::gm_sun) == "1.99e36 kg (1.00 million solar masses)");
    CHECK(stf::view::describe_mass(999.96e6 * de440::gm_sun) == "1.99e39 kg (1.00 billion solar masses)");
    CHECK(stf::view::describe_mass(21.2 * de440::gm_sun) == "4.22e31 kg (21.2 solar masses)");
    // Three digits also where rounding carries into the next one.
    CHECK(stf::view::describe_mass(9.997 * de440::gm_sun) == "1.99e31 kg (10.0 solar masses)");
    CHECK(stf::view::describe_mass(99.97 * de440::gm_sun) == "1.99e32 kg (100 solar masses)");
    CHECK(stf::view::describe_mass(0.09997 * de440::gm_sun) == "1.99e29 kg (0.100 solar masses)");
    CHECK(stf::view::describe_mass(1.4 * de440::gm_sun) == "2.78e30 kg (1.40 solar masses)");
    CHECK(stf::view::describe_mass(318.0 * de440::gm_earth) == "1.90e27 kg (318 Earth masses)");
    CHECK(stf::view::describe_mass(1590.0 * de440::gm_earth).ends_with("(1590 Earth masses)")); // no exponent
    CHECK(stf::view::describe_mass(9.999 * stf::constants::G) == "1.00e1 kg");
    CHECK(stf::view::describe_mass(0.0) == "no mass");

    const Scenario scenario = *stf::make_scenario("earth-moon");
    const stf::Impact impact{.first = 0, .second = 1, .time = 5.0 * stf::constants::day, .distance = 8.1e6};
    CHECK(stf::view::describe(impact, scenario) == "The Moon and the Earth met 5 d after the start.");
    // Whichever way round the two are named, the lighter is the one that came.
    CHECK(stf::view::describe(stf::Impact{.first = 1, .second = 0, .time = 3600.0, .distance = 8.1e6}, scenario) ==
          "The Moon and the Earth met 60 min after the start.");
}

TEST_CASE("a change is made to the system as it is now, and the view stays", "[view][whatif][session]") {
    stf::view::Session session(*stf::make_scenario("sun-earth-moon"));
    session.simulation().set_model(stf::GravityModel::newtonian);
    session.simulation().set_step_size(1800.0);
    session.pacer().set_time_warp(86'400.0);
    session.pacer().set_paused(false);
    session.update(3.0); // three days on
    REQUIRE(session.simulation().time() > 2.0 * stf::constants::day);
    const double elapsed = session.simulation().time();
    const double date = session.simulation().scenario().epoch_jd_tdb + elapsed / stf::constants::day;
    const stf::State now = session.simulation().state();
    const Vec3 moon_from_earth = now.position[2] - now.position[1];
    const Vec3 moon_speed = now.velocity[2] - now.velocity[1];

    // The view as the user has it.
    session.focus_on(1);
    session.camera().yaw = 1.25;
    session.camera().distance = 2.0e9;
    session.settings().show_trails = false;
    session.settings().fabric.depth = 0.3;

    // Nothing asked for: nothing happens.
    CHECK_FALSE(stf::view::apply(session, {.body = 2, .around = 1}));
    CHECK_FALSE(stf::view::apply(session, {.body = 2, .around = 2, .speed = 2.0}));
    CHECK(session.simulation().time() == elapsed);
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon");

    REQUIRE(stf::view::apply(session, {.body = 2, .around = 1, .speed = 1.4}));
    const stf::Simulation& simulation = session.simulation();
    // A new start, from where things were, at the date it had become.
    CHECK(simulation.time() == 0.0);
    CHECK(simulation.steps_taken() == 0);
    CHECK(session.display_time() == 0.0);
    CHECK_THAT(simulation.scenario().epoch_jd_tdb, WithinAbs(date, 1e-9));
    CHECK(simulation.scenario().key == "sun-earth-moon");
    CHECK(simulation.scenario().name == "Sun, Earth and Moon, changed");
    CHECK(((simulation.state().position[2] - simulation.state().position[1]) - moon_from_earth).norm() < 1.0e-3);
    CHECK(((simulation.state().velocity[2] - simulation.state().velocity[1]) - 1.4 * moon_speed).norm() < 1.0e-9);
    CHECK((simulation.state().position[0] - now.position[0]).norm() == 0.0); // the Sun is not part of it
    CHECK(session.shown().position[2] == simulation.state().position[2]);
    // Under the same law, with the same step.
    CHECK(simulation.model() == stf::GravityModel::newtonian);
    CHECK(simulation.step_size() == 1800.0);
    // And seen as before.
    CHECK(session.settings().focus_body == 1);
    CHECK(session.camera().yaw == 1.25);
    CHECK(session.camera().distance == 2.0e9);
    CHECK_FALSE(session.settings().show_trails);
    CHECK(session.settings().fabric.depth == 0.3);
    CHECK(session.camera().focus == session.shown().position[1]);
    CHECK_FALSE(session.pacer().paused());

    // It runs on from there; starting over goes back to the change, not to before it.
    session.update(1.0);
    CHECK(session.simulation().time() > 0.5 * stf::constants::day);
    session.restart();
    CHECK(session.simulation().time() == 0.0);
    CHECK(((session.simulation().state().velocity[2] - session.simulation().state().velocity[1]) - 1.4 * moon_speed)
              .norm() < 1.0e-9);
    // A second change does not call it changed twice.
    REQUIRE(stf::view::apply(session, {.body = 2, .around = 1, .mass = 2.0}));
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon, changed");
    CHECK(session.simulation().gm()[2] == 2.0 * stf::constants::de440::gm_moon);

    // A system with another number of bodies is seen afresh.
    Scenario fewer = session.simulation().scenario();
    stf::remove_body(fewer, 2);
    session.change(fewer);
    CHECK(session.simulation().body_count() == 2);
    CHECK(session.settings().focus_body == 0);
    CHECK(session.settings().show_trails);
    CHECK(session.camera().yaw != 1.25);
    CHECK(session.simulation().model() == stf::GravityModel::newtonian);

    // However many changes were made, undoing them goes back to before the first: the
    // scenario as it was built, at its own date.
    const Scenario pristine = *stf::make_scenario("sun-earth-moon");
    REQUIRE(session.changed());
    session.revert();
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon");
    CHECK(session.simulation().scenario().epoch_jd_tdb == pristine.epoch_jd_tdb);
    REQUIRE(session.simulation().body_count() == 3);
    CHECK(session.simulation().state().velocity[2] == pristine.state.velocity[2]);
    CHECK(session.simulation().gm()[2] == pristine.gm[2]);
    session.revert(); // with nothing to undo, nothing happens
    CHECK(session.simulation().body_count() == 3);
    CHECK(session.simulation().state().velocity[2] == pristine.state.velocity[2]);
}

TEST_CASE("with the Sun there, the Moon is lost with less speed than two bodies alone would need",
          "[view][whatif][integration]") {
    // How far the Moon gets from the Earth in so many years, with its speed multiplied.
    struct Outcome {
        Forecast forecast;
        double farthest = 0.0;
        double left_after = -1.0; // [s], when it was first twice as far as the Earth can hold it; -1 if never
    };
    const auto run = [](double factor, double years) {
        const Scenario scenario =
            stf::view::changed(*stf::make_scenario("sun-earth-moon"), {.body = 2, .around = 1, .speed = factor});
        Outcome outcome{.forecast = stf::view::forecast(scenario, 2, 1)};
        stf::Simulation simulation(scenario);
        while (simulation.time() < years * 365.25 * stf::constants::day && outcome.left_after < 0.0) {
            REQUIRE(simulation.step().converged);
            const double apart = (simulation.state().position[2] - simulation.state().position[1]).norm();
            outcome.farthest = std::max(outcome.farthest, apart);
            if (apart > 2.0 * outcome.forecast.reach) {
                outcome.left_after = simulation.time();
            }
        }
        return outcome;
    };

    // 15 % more: it stays, for five years at least, though the Sun lets it range further
    // than the two alone would.
    const Outcome a_little = run(1.15, 5.0);
    CHECK(a_little.forecast.fate == Fate::orbits);
    CHECK(a_little.left_after < 0.0);
    CHECK(a_little.farthest > a_little.forecast.farthest);
    CHECK(a_little.farthest < a_little.forecast.reach);

    // 25 % more: the two alone would keep it, on an orbit that stays inside the distance up
    // to which the Earth holds a satellite, but more than half way out. Within a year the
    // Sun has taken it: 16 % short of the speed of escape.
    const Outcome more = run(1.25, 1.0);
    CHECK(more.forecast.fate == Fate::orbits);
    CHECK(more.forecast.farthest < more.forecast.reach);
    CHECK(more.forecast.farthest > 0.5 * more.forecast.reach);
    CHECK(more.forecast.speed < 0.9 * more.forecast.escape_speed);
    CHECK(more.left_after > 30.0 * stf::constants::day);
    CHECK(more.left_after < 365.25 * stf::constants::day);
}
