// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module stf.scenario;

import stf.core;
import stf.dynamics;

namespace stf {

namespace {

struct BuiltInScenario {
    ScenarioInfo info;
    std::span<const std::string_view> bodies;
    Origin origin;
    double epoch = epochs::j2000; ///< Julian date (TDB) of the start
    std::size_t framed = 0;       ///< see Scenario::framed
};

// The Sun, the planets, the Moon and Pluto with a spacecraft, the bodies the first view takes in
// listed first. Each gives the rest in the usual order.
template <std::size_t first_count>
constexpr std::array<std::string_view, 12> mission(std::array<std::string_view, first_count> first) {
    constexpr std::array<std::string_view, 11> all = {"sun",     "mercury", "venus",  "earth",   "moon", "mars",
                                                      "jupiter", "saturn",  "uranus", "neptune", "pluto"};
    std::array<std::string_view, 12> result{};
    std::size_t n = 0;
    for (const std::string_view key : first) {
        result[n++] = key;
    }
    for (const std::string_view key : all) {
        bool listed = false;
        for (const std::string_view already : first) {
            listed = listed || already == key;
        }
        if (!listed) {
            result[n++] = key;
        }
    }
    return result;
}

constexpr auto voyager_1_at_jupiter = mission<2>({"jupiter", "voyager-1"});
constexpr auto voyager_2_at_saturn = mission<2>({"saturn", "voyager-2"});
constexpr std::array<std::string_view, 13> voyagers_leaving = {"sun",    "voyager-1", "voyager-2", "mercury", "venus",
                                                               "earth",  "moon",      "mars",      "jupiter", "saturn",
                                                               "uranus", "neptune",   "pluto"};
constexpr auto pioneer_10_at_jupiter = mission<2>({"jupiter", "pioneer-10"});
constexpr auto new_horizons_at_pluto = mission<2>({"pluto", "new-horizons"});
constexpr auto cassini_at_the_earth = mission<3>({"earth", "moon", "cassini"});
constexpr auto juno_at_the_earth = mission<3>({"earth", "moon", "juno"});
constexpr auto parker_at_venus = mission<3>({"sun", "venus", "parker-solar-probe"});
constexpr auto mangalyaan_to_mars = mission<2>({"mars", "mangalyaan"});
constexpr auto chandrayaan_1_at_the_moon = mission<2>({"moon", "chandrayaan-1"});
constexpr auto chandrayaan_2_to_the_moon = mission<3>({"earth", "moon", "chandrayaan-2"});
constexpr auto chandrayaan_3_to_the_moon = mission<3>({"earth", "moon", "chandrayaan-3"});
constexpr auto artemis_1_to_the_moon = mission<3>({"earth", "moon", "artemis-1"});

constexpr std::array<std::string_view, 2> earth_moon = {"earth", "moon"};
constexpr std::array<std::string_view, 3> sun_earth_moon = {"sun", "earth", "moon"};
constexpr std::array<std::string_view, 6> inner_planets = {"sun", "mercury", "venus", "earth", "moon", "mars"};
constexpr std::array<std::string_view, 11> solar_system = {"sun",     "mercury", "venus",  "earth",   "moon", "mars",
                                                           "jupiter", "saturn",  "uranus", "neptune", "pluto"};

constexpr std::array<std::string_view, 4> with_ulysses = {"sun", "earth", "jupiter", "ulysses"};

constexpr std::string_view solar = "Solar system";
constexpr std::string_view missions = "Spacecraft";
constexpr std::string_view jpl_missions =
    "Masses: JPL DE440 (Park et al. 2021). Positions and velocities at the start: JPL Horizons; the Sun, the "
    "planets, the Moon and Pluto from the ephemeris DE441, the spacecraft from the trajectory its navigators "
    "worked out from tracking it. The spacecraft has no mass here, and fires no engine: the scenario starts "
    "after the last firing before what it shows.";
constexpr std::string_view jpl = "Masses: JPL DE440 (Park et al. 2021). Positions and velocities at the start: JPL "
                                 "Horizons, ephemeris DE441.";

constexpr std::array built_in = {
    BuiltInScenario{{"earth-moon", "Earth and Moon",
                     "The Earth and the Moon alone, circling their common centre of mass, which lies inside "
                     "the Earth. Without the Sun's pull the Moon's orbit keeps its shape better than the "
                     "real one does.",
                     solar, jpl},
                    earth_moon,
                    Origin::own_barycenter},
    BuiltInScenario{{"sun-earth-moon", "Sun, Earth and Moon",
                     "The Earth and Moon circling each other while both fall around the Sun. The Sun pulls "
                     "on the Moon twice as hard as the Earth does.",
                     solar, jpl},
                    sun_earth_moon,
                    Origin::own_barycenter},
    BuiltInScenario{{"inner-planets", "Inner solar system",
                     "The Sun with Mercury, Venus, the Earth and Moon, and Mars. Mercury's orbit shows the "
                     "relativistic turning of its perihelion.",
                     solar, jpl},
                    inner_planets,
                    Origin::own_barycenter},
    BuiltInScenario{{"solar-system", "Solar system",
                     "The Sun, the eight planets, the Moon and Pluto, placed as the JPL ephemeris has them, "
                     "around the barycentre of the solar system.",
                     solar, jpl},
                    solar_system,
                    Origin::solar_system_barycenter},
    BuiltInScenario{{"ulysses", "Ulysses over the Sun's poles",
                     "The Sun, the Earth and Jupiter with the spacecraft Ulysses, whose orbit Jupiter's pull "
                     "stood almost upright on the plane the planets move in: every 6.2 years it passed over "
                     "both poles of the Sun. Two orbits at right angles, around one well.",
                     missions,
                     "Masses: JPL DE440 (Park et al. 2021). Positions and velocities at the start: JPL Horizons; "
                     "the planets from the ephemeris DE441, Ulysses from the trajectory its navigators at JPL "
                     "worked out from tracking it. The spacecraft has no mass here."},
                    with_ulysses,
                    Origin::own_barycenter},
    BuiltInScenario{{"voyager-1-jupiter", "Voyager 1 past Jupiter",
                     "Voyager 1 a month before it passed Jupiter, 349,000 km from its centre, on 5 March 1979. "
                     "Jupiter's pull turned its course and sent it on faster than it came, towards Saturn: the "
                     "swing-by that every mission to the outer planets has used since. Here it passes within "
                     "a few hundred kilometres of where it did, and two months on it is some 30,000 km from "
                     "where it was.",
                     missions, jpl_missions},
                    voyager_1_at_jupiter,
                    Origin::solar_system_barycenter,
                    2'443'905.5, // 1979-02-01
                    2},
    BuiltInScenario{{"voyager-2-saturn", "Voyager 2 past Saturn",
                     "Voyager 2 eight weeks before it passed Saturn, 161,000 km from its centre, on 26 August "
                     "1981. Saturn's pull bent its path towards Uranus, which it reached in 1986, and Neptune, "
                     "in 1989: it is still the only spacecraft to have visited either. Here it passes Saturn as "
                     "it did, and a month later it is some 50,000 km from where it was.",
                     missions, jpl_missions},
                    voyager_2_at_saturn,
                    Origin::solar_system_barycenter,
                    2'444'786.5, // 1981-07-01
                    2},
    BuiltInScenario{{"voyagers-leaving", "The Voyagers leaving",
                     "Both Voyagers on 1 January 1990, past the last planets they visited, on their way out of "
                     "the solar system. Each is faster than the Sun's pull can ever stop: colour the trails by "
                     "orbital energy and it is above zero. Voyager 1 left the bubble of the solar wind in 2012, "
                     "Voyager 2 in 2018 (the wind is not modelled). Gravity alone takes them to within a few "
                     "million kilometres of where they are 36 years later, some 25 billion kilometres out.",
                     missions, jpl_missions},
                    voyagers_leaving,
                    Origin::solar_system_barycenter,
                    2'447'892.5}, // 1990-01-01
    BuiltInScenario{{"pioneer-10-jupiter", "Pioneer 10 past Jupiter",
                     "Pioneer 10, the first spacecraft to cross the asteroid belt and to visit Jupiter, a month "
                     "before it passed 200,000 km from its centre on 4 December 1973. The swing-by gave it the "
                     "speed to leave the solar system, the first thing made by people to do so. Here it passes "
                     "within a few thousand kilometres of where it did.",
                     missions, jpl_missions},
                    pioneer_10_at_jupiter,
                    Origin::solar_system_barycenter,
                    2'441'987.5, // 1973-11-01
                    2},
    BuiltInScenario{{"new-horizons-pluto", "New Horizons past Pluto",
                     "New Horizons a month before it passed Pluto, 12,500 km above its surface, on 14 July 2015, "
                     "nine and a half years after its launch. Pluto here is Pluto and Charon together: their "
                     "mass at the point they circle, which lies outside Pluto, so the distance shown is from "
                     "that point. A month after, it is within a few thousand kilometres of where it was.",
                     missions, jpl_missions},
                    new_horizons_at_pluto,
                    Origin::solar_system_barycenter,
                    2'457'188.5, // 2015-06-15
                    2},
    BuiltInScenario{
        {"cassini-earth", "Cassini past the Earth",
         "Cassini three days before it passed the Earth, 1,171 km above the surface, on 18 August "
         "1999: the last of its four swing-bys (two of Venus, one of the Earth, one of Jupiter) on "
         "its way to Saturn. Here it passes within 100 km of that height, and a month later it is some 110,000 km "
         "from where it was.",
         missions, jpl_missions},
        cassini_at_the_earth,
        Origin::solar_system_barycenter,
        2'451'405.5, // 1999-08-15
        3},
    BuiltInScenario{{"juno-earth", "Juno past the Earth",
                     "Juno eight days before it passed the Earth, 559 km above the surface, on 9 October 2013, "
                     "two years after its launch: the swing-by gave it the speed to reach Jupiter, around which "
                     "it has flown since 2016. Here it passes within a few tens of kilometres of that "
                     "height, and a month later it is some 45,000 km from where it was.",
                     missions, jpl_missions},
                    juno_at_the_earth,
                    Origin::solar_system_barycenter,
                    2'456'566.5, // 2013-10-01
                    3},
    BuiltInScenario{{"parker-solar-probe", "Parker Solar Probe past Venus to the Sun",
                     "Parker Solar Probe five days before its seventh and last pass of Venus, on 6 November "
                     "2024, which lowered its nearest point to the Sun to 6.9 million kilometres from its centre "
                     "on 24 December 2024: nearer than anything else people have made, and faster, at some "
                     "190 km/s. Here it passes Venus within a few tens of kilometres of the height it did, and comes "
                     "as near the Sun.",
                     missions, jpl_missions},
                    parker_at_venus,
                    Origin::solar_system_barycenter,
                    2'460'615.5, // 2024-11-01
                    3},
    BuiltInScenario{{"mangalyaan-mars", "Mangalyaan to Mars",
                     "India's Mars Orbiter Mission, Mangalyaan, from 15 June 2014, after its last firing on the "
                     "way, to Mars, which it reached on 24 September 2014 and circled for eight years. The firing "
                     "that put it into orbit around Mars is not made here, so it flies past. On the day before "
                     "it arrived it is within a few thousand kilometres of where it was.",
                     missions, jpl_missions},
                    mangalyaan_to_mars,
                    Origin::solar_system_barycenter,
                    2'456'823.5, // 2014-06-15
                    2},
    BuiltInScenario{{"chandrayaan-1-moon", "Chandrayaan-1 around the Moon",
                     "Chandrayaan-1, India's first mission to the Moon, around which it still circles some 200 km "
                     "up, as it was in July 2016. Contact with it was lost in 2009; in 2016 NASA found it again "
                     "with radar. The Moon is a point here: the lumps in its gravity, which slowly change low "
                     "orbits like this one, are not modelled. After a week it is within a few hundred "
                     "kilometres of where it was.",
                     missions, jpl_missions},
                    chandrayaan_1_at_the_moon,
                    Origin::solar_system_barycenter,
                    2'457'572.5, // 2016-07-03
                    2},
    BuiltInScenario{{"chandrayaan-2-moon", "Chandrayaan-2 to the Moon",
                     "Chandrayaan-2 on 14 August 2019, after the firing that sent it from its orbit around the "
                     "Earth towards the Moon. On 20 August another slowed it into orbit around the Moon, where its "
                     "orbiter still circles; that one is not made here, so it swings past the Moon. Just before "
                     "it, it is within a few thousand kilometres of where it was.",
                     missions, jpl_missions},
                    chandrayaan_2_to_the_moon,
                    Origin::solar_system_barycenter,
                    2'458'709.75, // 2019-08-14 06:00
                    3},
    BuiltInScenario{{"chandrayaan-3-moon", "Chandrayaan-3 to the Moon",
                     "Chandrayaan-3 on 1 August 2023, after the firing that sent it from its orbit around the "
                     "Earth towards the Moon. On 5 August another slowed it into orbit around the Moon, and on "
                     "23 August its lander came down near the Moon's south pole, the first to land there. The "
                     "firing is not made here, so it swings past the Moon; just before it, it is within a few "
                     "hundred kilometres of where it was.",
                     missions, jpl_missions},
                    chandrayaan_3_to_the_moon,
                    Origin::solar_system_barycenter,
                    2'460'157.75, // 2023-08-01 06:00
                    3},
    BuiltInScenario{{"artemis-1-moon", "Artemis I to the Moon",
                     "Orion, without a crew, the day after its launch on 16 November 2022, on its way to the "
                     "Moon, which it passed 130 km above the surface on 21 November, firing its engine to go on "
                     "to a wide orbit around it. The firing is not made here, so it swings past; just before it, "
                     "it is within a hundred kilometres of where it was.",
                     missions, jpl_missions},
                    artemis_1_to_the_moon,
                    Origin::solar_system_barycenter,
                    2'459'900.5, // 2022-11-17
                    3},
};

constexpr auto built_in_info = [] {
    std::array<ScenarioInfo, built_in.size()> result{};
    for (std::size_t i = 0; i < built_in.size(); ++i) {
        result[i] = built_in[i].info;
    }
    return result;
}();

} // namespace

// An integration step [s] suited to the fastest orbit in the system.
//
// For every pair of bodies, the period of a circular orbit at their present separation is a
// measure of how fast that pair moves around each other; the step is a fixed fraction of the
// shortest such period, rounded down to a round number. At 500 steps per orbit the order-8
// integrator's truncation error is far below rounding error for planetary orbits. It is not a
// bound: a pair on an eccentric orbit that starts far apart moves much faster at its closest
// (S2 around Sagittarius A*), and the simulation shortens the step there (see
// SimulationOptions::step_resolution).
double suggest_step(std::span<const double> gm, const State& state) {
    constexpr double steps_per_orbit = 500.0;
    constexpr std::array round_steps = {86'400.0, 43'200.0, 21'600.0, 10'800.0, 7'200.0, 3'600.0, 1'800.0, 900.0,
                                        600.0,    300.0,    120.0,    60.0,     30.0,    10.0,    5.0,     1.0};

    double shortest_period = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < state.size(); ++i) {
        for (std::size_t j = i + 1; j < state.size(); ++j) {
            const double mu = gm[i] + gm[j];
            if (mu <= 0.0) {
                continue;
            }
            const double r = (state.position[j] - state.position[i]).norm();
            shortest_period = std::min(shortest_period, 2.0 * std::numbers::pi * std::sqrt(r * r * r / mu));
        }
    }
    if (!std::isfinite(shortest_period)) {
        return 3600.0; // a single body, or massless ones only: nothing orbits
    }

    const double wanted = shortest_period / steps_per_orbit;
    if (!(wanted > 0.0)) {
        return round_steps.back(); // two bodies at the same place, or nearly: none would do
    }
    if (wanted >= 2.0 * constants::day) {
        // Stars that take decades to go round each other: 1, 2 or 5 times a power of ten days.
        const double days = wanted / constants::day;
        const double decade = std::pow(10.0, std::floor(std::log10(days)));
        const double leading = days / decade;
        return (leading >= 5.0 ? 5.0 : leading >= 2.0 ? 2.0 : 1.0) * decade * constants::day;
    }
    for (const double step : round_steps) {
        if (step <= wanted) {
            return step;
        }
    }
    return wanted;
}

std::string_view scenario_group(std::string_view key) {
    for (const ScenarioInfo& info : scenario_catalogue()) {
        if (info.key == key) {
            return info.group;
        }
    }
    return {};
}

double suggest_pace(const Scenario& scenario) {
    constexpr double seconds_an_orbit = 25.0;
    const std::size_t count =
        scenario.framed > 0 ? std::min(scenario.framed, scenario.state.size()) : scenario.state.size();
    double shortest_period = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            const double mu = scenario.gm[i] + scenario.gm[j];
            const double apart = (scenario.state.position[j] - scenario.state.position[i]).norm();
            if (!(mu > 0.0) || !(apart > 0.0)) {
                continue;
            }
            // The size of the orbit the two are on, if they hold each other; else how far apart they are.
            const double speed = (scenario.state.velocity[j] - scenario.state.velocity[i]).norm();
            const double energy = 0.5 * speed * speed - mu / apart;
            if (energy >= 0.0 && (scenario.gm[i] == 0.0 || scenario.gm[j] == 0.0) && speed > 0.0) {
                // A spacecraft flying past: the time it takes to come as far as it is.
                shortest_period = std::min(shortest_period, apart / speed);
                continue;
            }
            const double size = energy < 0.0 ? -0.5 * mu / energy : apart;
            shortest_period = std::min(shortest_period, 2.0 * std::numbers::pi * std::sqrt(size * size * size / mu));
        }
    }
    if (!std::isfinite(shortest_period)) {
        return constants::day;
    }
    // The round pace nearest to it, as a ratio.
    constexpr double day = constants::day;
    constexpr double year = constants::julian_year;
    constexpr std::array round_paces = {
        1.0,        2.0,         5.0,     10.0,       30.0,       60.0,        120.0,      300.0,     600.0,
        1'800.0,    3'600.0,     7'200.0, 21'600.0,   43'200.0,   day,         2.0 * day,  5.0 * day, 10.0 * day,
        30.0 * day, 100.0 * day, year,    2.0 * year, 5.0 * year, 10.0 * year, 20.0 * year};
    const double wanted = shortest_period / seconds_an_orbit;
    double pace = round_paces.front();
    for (const double round : round_paces) {
        if (std::abs(std::log(round / wanted)) < std::abs(std::log(pace / wanted))) {
            pace = round;
        }
    }
    return pace;
}

std::span<const ScenarioInfo> scenario_catalogue() noexcept {
    static const std::vector<ScenarioInfo> all = [] {
        std::vector<ScenarioInfo> list(built_in_info.begin(), built_in_info.end());
        const std::span<const ScenarioInfo> systems = detail::systems_catalogue();
        list.insert(list.end(), systems.begin(), systems.end());
        return list;
    }();
    return all;
}

std::expected<Scenario, std::string> make_scenario(std::span<const std::string_view> body_keys, double epoch_jd_tdb,
                                                   Origin origin) {
    if (body_keys.empty()) {
        return std::unexpected("a scenario needs at least one body");
    }

    Scenario scenario;
    scenario.key = "custom";
    scenario.name = "Custom";
    scenario.epoch_jd_tdb = epoch_jd_tdb;

    for (const std::string_view key : body_keys) {
        const BodyInfo* body = find_body(key);
        if (body == nullptr) {
            return std::unexpected(std::format("unknown body '{}'", key));
        }
        const auto same_key = [&](const BodyInfo& other) { return other.key == key; };
        if (std::ranges::any_of(scenario.bodies, same_key)) {
            return std::unexpected(std::format("body '{}' is listed twice", key));
        }
        const EphemerisRecord* record = reference_ephemeris(key)->at(epoch_jd_tdb);
        if (record == nullptr) {
            return std::unexpected(
                std::format("the built-in ephemeris has no state of '{}' at JD {:.6f} (TDB)", key, epoch_jd_tdb));
        }
        scenario.bodies.push_back(*body);
        scenario.gm.push_back(body->gm);
        scenario.state.add(record->position, record->velocity);
    }

    if (origin == Origin::own_barycenter) {
        move_to_barycenter(scenario.gm, scenario.state);
    }
    scenario.suggested_step = suggest_step(scenario.gm, scenario.state);
    return scenario;
}

std::expected<Scenario, std::string> make_scenario(std::string_view key) {
    for (const BuiltInScenario& definition : built_in) {
        if (definition.info.key != key) {
            continue;
        }
        auto scenario = make_scenario(definition.bodies, definition.epoch, definition.origin);
        if (scenario) {
            scenario->framed = definition.framed;
            scenario->key = std::string(definition.info.key);
            scenario->name = std::string(definition.info.name);
            scenario->description = std::string(definition.info.description);
            scenario->source = std::string(definition.info.source);
        }
        return scenario;
    }
    if (std::optional<Scenario> system = detail::make_system(key)) {
        return std::move(*system);
    }

    std::string known;
    for (const ScenarioInfo& info : scenario_catalogue()) {
        known += known.empty() ? "" : ", ";
        known += info.key;
    }
    return std::unexpected(std::format("unknown scenario '{}'; the built-in scenarios are: {}", key, known));
}

} // namespace stf
