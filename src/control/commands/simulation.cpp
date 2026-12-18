// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands about how the simulation runs: its state, its settings, its steps.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <vector>

module stf.control;

import :commands;
import :detail;
import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

namespace stf::control::detail {

Json state(Host& host, const Json&) {
    return state_of(*host.session);
}

Json simulation_set(Host& host, const Json& arguments) {
    if (arguments.empty()) {
        refuse("nothing to set was given: law, beta, gamma, effects, step, paused or pace");
    }
    view::Session& session = *host.session;
    Simulation& simulation = session.simulation();
    if (const auto law = arguments.find("law"); law != arguments.end()) {
        simulation.set_model(choice_of(laws, *law));
    }
    if (arguments.contains("beta") || arguments.contains("gamma")) {
        PpnParameters ppn = simulation.ppn();
        ppn.beta = arguments.value("beta", ppn.beta);
        ppn.gamma = arguments.value("gamma", ppn.gamma);
        simulation.set_ppn(ppn);
    }
    if (const auto asked = arguments.find("effects"); asked != arguments.end()) {
        Effects effects = simulation.effects();
        for (const auto& [key, on] : asked->items()) {
            const std::optional<Effect> effect = find_effect(key); // (the schema has only those there are)
            if (!effect) {
                refuse(std::format("there is no effect called \"{}\"", key));
            }
            if (on.get<bool>() && !built(*effect)) {
                refuse(std::format("this build does not have the effect \"{}\" (the CMake option STF_EFFECTS)", key));
            }
            effects.set(*effect, on.get<bool>());
        }
        simulation.set_effects(effects);
    }
    if (const auto step = arguments.find("step"); step != arguments.end()) {
        simulation.set_step_size(step->get<double>());
    }
    if (const auto paused = arguments.find("paused"); paused != arguments.end()) {
        session.pacer().set_paused(paused->get<bool>());
    }
    if (const auto pace = arguments.find("pace"); pace != arguments.end()) {
        session.pacer().set_time_warp(pace->get<double>());
    }
    return {{"law", word_of(laws, simulation.model())}, {"beta", simulation.ppn().beta},
            {"gamma", simulation.ppn().gamma},          {"effects", effects_of(simulation)},
            {"step", simulation.step_size()},           {"paused", session.pacer().paused()},
            {"pace", session.pacer().time_warp()}};
}

Json simulation_step(Host& host, const Json& arguments) {
    if (arguments.contains("steps") && arguments.contains("seconds")) {
        refuse("how far to go is given in one way: as steps, or as seconds of simulated time");
    }
    view::Session& session = *host.session;
    Simulation& simulation = session.simulation();
    const int direction = arguments.value("backwards", false) ? -1 : 1;
    const double started = simulation.time();
    // As many steps as asked for; or, for a time, as many as it takes to get that far (a
    // step ends where it ends: the last one may pass the instant asked for).
    constexpr std::int64_t most = 1'000'000;
    std::int64_t wanted = arguments.value("steps", std::int64_t{1});
    std::optional<double> until;
    if (const auto seconds = arguments.find("seconds"); seconds != arguments.end()) {
        until = seconds->get<double>();
        wanted = most;
    }
    // An allowance for rounding where the steps add up to the time asked for: a billionth of
    // a step, and never more than that of the time itself.
    const double slack = 1.0e-9 * std::min(simulation.step_size(), until.value_or(simulation.step_size()));
    std::int64_t taken = 0;
    bool converged = true;
    while (taken < wanted && (!until || std::abs(simulation.time() - started) < *until - slack)) {
        if (!simulation.step(direction).converged) {
            converged = false;
            break;
        }
        ++taken;
    }
    // What is on display is where the simulation is.
    session.pacer().synchronise(simulation);
    session.update(0.0);
    Json result = {{"steps", taken},
                   {"time", simulation.time()},
                   {"julian_date", simulation.julian_date()},
                   {"went", simulation.time() - started},
                   {"stopped_early",
                    !converged || (until && taken == most && std::abs(simulation.time() - started) < *until - slack)},
                   {"impact", impact_of(simulation)}};
    if (!converged && !simulation.impact()) {
        result["why"] = "a step did not converge: it is too long for this system (see simulation_set, step)";
    } else if (!converged) {
        result["why"] = "two bodies have met: the simulation stops where they touch";
    } else if (result["stopped_early"].get<bool>()) {
        result["why"] = std::format("that is more than {} steps: call again to go on", most);
    }
    return result;
}

Json history(Host& host, const Json& arguments) {
    const Simulation& simulation = host.session->simulation();
    const History& recorded = simulation.history();
    // Every `every`th sample, and the newest always, so that a long past can be had briefly.
    const auto every = static_cast<std::size_t>(arguments.value("every", 1));
    std::vector<std::size_t> samples;
    for (std::size_t k = 0; k < recorded.size(); k += every) {
        samples.push_back(k);
    }
    if (!recorded.empty() && samples.back() != recorded.size() - 1) {
        samples.push_back(recorded.size() - 1);
    }
    Json times = Json::array();
    for (const std::size_t k : samples) {
        times.push_back(recorded.time(k));
    }
    Json series = Json::array();
    std::vector<double> values;
    for (const Json& asked : arguments.at("series")) {
        const view::TrailColor quantity = choice_of(trail_colors, asked.at("quantity"));
        if (quantity == view::TrailColor::body) {
            refuse("\"body\" is a colour, not a quantity: ask for distance, speed, radial_speed, acceleration, "
                   "kinetic_energy, potential_energy, orbital_energy, eccentricity or clock_slowing");
        }
        const std::size_t body = body_of(simulation, asked.at("body"));
        const int from = asked.contains("from") ? body_or_barycentre(simulation, asked.at("from")) : view::barycenter;
        view::quantity_series(recorded, simulation.gm(), quantity, body, from, values);
        Json picked = Json::array();
        for (const std::size_t k : samples) {
            picked.push_back(std::isfinite(values[k]) ? Json(values[k]) : Json(nullptr));
        }
        const view::TrailQuantity& about = view::trail_quantity(quantity);
        series.push_back({{"quantity", word_of(trail_colors, quantity)},
                          {"body", simulation.bodies()[body].key},
                          {"from", about.from_a_body ? body_or_barycentre(simulation, from) : Json(nullptr)},
                          {"unit", about.unit},
                          {"values", std::move(picked)}});
    }
    return {{"time", std::move(times)}, {"series", std::move(series)}};
}

} // namespace stf::control::detail
