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
};

constexpr std::array<std::string_view, 2> earth_moon = {"earth", "moon"};
constexpr std::array<std::string_view, 3> sun_earth_moon = {"sun", "earth", "moon"};
constexpr std::array<std::string_view, 6> inner_planets = {"sun", "mercury", "venus", "earth", "moon", "mars"};
constexpr std::array<std::string_view, 11> solar_system = {"sun",     "mercury", "venus",  "earth",   "moon", "mars",
                                                           "jupiter", "saturn",  "uranus", "neptune", "pluto"};

constexpr std::array<std::string_view, 4> with_ulysses = {"sun", "earth", "jupiter", "ulysses"};

constexpr std::string_view solar = "Solar system";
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
                     solar,
                     "Masses: JPL DE440 (Park et al. 2021). Positions and velocities at the start: JPL Horizons; "
                     "the planets from the ephemeris DE441, Ulysses from the trajectory its navigators at JPL "
                     "worked out from tracking it. The spacecraft has no mass here."},
                    with_ulysses,
                    Origin::own_barycenter},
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
            const double energy =
                0.5 * (scenario.state.velocity[j] - scenario.state.velocity[i]).squaredNorm() - mu / apart;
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
        auto scenario = make_scenario(definition.bodies, epochs::j2000, definition.origin);
        if (scenario) {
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
