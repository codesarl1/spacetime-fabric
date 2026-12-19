// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Helpers the commands share: refusals, numbers and bodies as JSON, the state, the view.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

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

[[noreturn]] void refuse(std::string why) {
    throw Refused{std::move(why)};
}

Json numbers(const Vec3& vector) {
    return Json::array({vector.x(), vector.y(), vector.z()});
}

Vec3 vector_of(const Json& three) {
    return {three[0].get<double>(), three[1].get<double>(), three[2].get<double>()};
}

// A number as JSON has it: what is no number (a period without end, say) is null there.
Json number_or_null(double value) {
    return std::isfinite(value) ? Json(value) : Json(nullptr);
}

// --- Names ------------------------------------------------------------------------------------

// A name or a key given by command has to be one a scenario file holds as it is, so that
// what is given is what a file gives back: one line of text, without '#' (where a comment
// starts in a file) and without blanks at its ends. (Written to a file, a line break in a
// name would be made a blank: nothing could be slipped into a file with it. But the name
// read back would not be the name given.)
void one_line(std::string_view text, std::string_view what) {
    constexpr std::size_t longest = 200;
    if (text.empty()) {
        refuse(std::format("{} is empty", what));
    }
    if (text.size() > longest) {
        refuse(std::format("{} is longer than {} bytes", what, longest));
    }
    for (const char character : text) {
        const auto code = static_cast<unsigned char>(character);
        if (code < 0x20 || code == 0x7f) {
            refuse(std::format("{} has a line break or another control character in it", what));
        }
        if (character == '#') {
            refuse(std::format("{} has a '#' in it, where a comment starts in a scenario file", what));
        }
    }
    if (text.front() == ' ' || text.back() == ' ') {
        refuse(std::format("{} has a blank at its end", what));
    }
}

// --- Bodies by number or by key ----------------------------------------------------------------

std::size_t body_of(const Simulation& simulation, const Json& named) {
    const std::span<const BodyInfo> bodies = simulation.bodies();
    if (named.is_string()) {
        std::string keys;
        for (std::size_t body = 0; body < bodies.size(); ++body) {
            if (bodies[body].key == named.get<std::string_view>()) {
                return body;
            }
            keys += std::format("{}{}", keys.empty() ? "" : ", ", bodies[body].key);
        }
        refuse(std::format("there is no body with the key {}: the bodies are {}", named.dump(), keys));
    }
    const double number = named.get<double>();
    if (!(number >= 0.0 && number < static_cast<double>(bodies.size()))) {
        refuse(std::format("there is no body {}: there are {}, numbered from 0", named.dump(), bodies.size()));
    }
    return static_cast<std::size_t>(number);
}

// The same, or the barycentre ("barycentre"; view::barycenter is its number).
int body_or_barycentre(const Simulation& simulation, const Json& named) {
    if (named.is_string() &&
        (named.get<std::string_view>() == "barycentre" || named.get<std::string_view>() == "barycenter")) {
        return view::barycenter;
    }
    return static_cast<int>(body_of(simulation, named));
}

Json body_or_barycentre(const Simulation& simulation, int body) {
    if (body < 0 || static_cast<std::size_t>(body) >= simulation.body_count()) {
        return "barycentre";
    }
    return simulation.bodies()[static_cast<std::size_t>(body)].key;
}

int body_or_every(const Simulation& simulation, const Json& named) {
    if (named.is_string() && named.get<std::string_view>() == "every") {
        return view::every_body;
    }
    return static_cast<int>(body_of(simulation, named));
}

Json body_or_every(const Simulation& simulation, int body) {
    if (body < 0 || static_cast<std::size_t>(body) >= simulation.body_count()) {
        return "every";
    }
    return simulation.bodies()[static_cast<std::size_t>(body)].key;
}

// The system as it is at this moment, to change and go on from.
Scenario as_it_is(const Simulation& simulation) {
    return continued(simulation.scenario(), simulation.state(), simulation.time());
}

// --- What is given back ------------------------------------------------------------------------

Json impact_of(const Simulation& simulation) {
    const std::optional<Impact>& impact = simulation.impact();
    if (!impact) {
        return nullptr;
    }
    return {{"first", simulation.bodies()[impact->first].key},
            {"second", simulation.bodies()[impact->second].key},
            {"time", impact->time},
            {"distance", impact->distance},
            {"in_words", view::describe(*impact, simulation.scenario())}};
}

Json effects_of(const Simulation& simulation) {
    Json effects = Json::object();
    for (const EffectInfo& info : effect_catalogue()) {
        if (info.built) {
            effects[std::string(info.key)] = simulation.effects().has(info.effect);
        }
    }
    return effects;
}

Json state_of(const view::Session& session) {
    const Simulation& simulation = session.simulation();
    const Scenario& scenario = simulation.scenario();
    const State& state = simulation.state();
    Json bodies = Json::array();
    for (std::size_t body = 0; body < simulation.body_count(); ++body) {
        const BodyInfo& info = simulation.bodies()[body];
        bodies.push_back({{"number", body},
                          {"key", info.key},
                          {"name", info.name},
                          {"kind", word_of(kinds, info.kind)},
                          {"gm", simulation.gm()[body]},
                          {"radius", info.radius},
                          {"position", numbers(state.position[body])},
                          {"velocity", numbers(state.velocity[body])},
                          {"clock_rate", body < simulation.clock_rates().size() ? simulation.clock_rates()[body] : 0.0},
                          {"clock_lag", body < simulation.clock_lags().size() ? simulation.clock_lags()[body] : 0.0}});
    }
    const Diagnostics diagnostics = simulation.diagnostics();
    const Invariants invariants = simulation.invariants();
    Json acting = Json::array();
    for (const EffectInfo& info : effect_catalogue()) {
        if (simulation.acting(info.effect)) {
            acting.push_back(info.key);
        }
    }
    return {{"scenario",
             {{"key", scenario.key},
              {"name", scenario.name},
              {"description", scenario.description},
              {"changed", session.changed()}}},
            {"time", simulation.time()},
            {"julian_date", simulation.julian_date()},
            {"law", word_of(laws, simulation.model())},
            {"beta", simulation.ppn().beta},
            {"gamma", simulation.ppn().gamma},
            {"step", simulation.step_size()},
            {"effects", effects_of(simulation)},
            {"effects_acting", acting},
            {"steps_taken", simulation.steps_taken()},
            {"paused", session.pacer().paused()},
            {"pace", session.pacer().time_warp()},
            {"bodies", std::move(bodies)},
            {"conserved",
             {{"energy_error", diagnostics.energy_error},
              {"momentum_error", diagnostics.momentum_error},
              {"angular_momentum_error", diagnostics.angular_momentum_error},
              {"barycentre_drift", diagnostics.barycenter_drift},
              {"barycentre", numbers(invariants.barycenter())},
              {"barycentre_velocity", numbers(invariants.barycenter_velocity())}}},
            {"impact", impact_of(simulation)}};
}

// A short account of the system, for the commands that change it.
Json outcome_of(const view::Session& session) {
    const Simulation& simulation = session.simulation();
    Json keys = Json::array();
    for (const BodyInfo& body : simulation.bodies()) {
        keys.push_back(body.key);
    }
    return {{"scenario", simulation.scenario().key},
            {"name", simulation.scenario().name},
            {"changed", session.changed()},
            {"time", simulation.time()},
            {"julian_date", simulation.julian_date()},
            {"bodies", std::move(keys)}};
}

Json camera_of(const gfx::OrbitCamera& camera) {
    return {{"focus", numbers(camera.focus)}, {"distance", camera.distance},         {"yaw", camera.yaw},
            {"pitch", camera.pitch},          {"orthographic", camera.orthographic}, {"eye", numbers(camera.eye())}};
}

Json view_of(const view::Session& session) {
    const Simulation& simulation = session.simulation();
    const view::ViewSettings& settings = session.settings();
    const view::FabricSettings& fabric = settings.fabric;
    const view::SectionSettings& section = settings.section;
    const auto body = [&](int number) -> Json {
        if (number < 0 || static_cast<std::size_t>(number) >= simulation.body_count()) {
            return nullptr;
        }
        return simulation.bodies()[static_cast<std::size_t>(number)].key;
    };
    return {{"focus", body_or_barycentre(simulation, settings.focus_body)},
            {"focus_offset", numbers(settings.focus_offset)},
            {"body_scale", settings.body_scale},
            {"min_body_pixels", settings.min_body_pixels},
            {"show_trails", settings.show_trails},
            {"trail_frame", body_or_barycentre(simulation, settings.trail_frame)},
            {"trail_fade", settings.trail_fade},
            {"trail_color", word_of(trail_colors, settings.trail_color)},
            {"trail_measured_from", body_or_barycentre(simulation, settings.trail_measured_from)},
            {"trail_colored", body_or_every(simulation, settings.trail_colored)},
            {"line_width", settings.line_width},
            {"fabric",
             {{"form", word_of(forms, fabric.form)},
              {"field", word_of(fields, fabric.frame)},
              {"plane", word_of(planes, fabric.plane)},
              {"plane_bodies", Json::array({body(fabric.plane_body_a), body(fabric.plane_body_b)})},
              {"flatten", fabric.flatten},
              {"transform", word_of(transforms, fabric.transform)},
              {"dynamic_range", fabric.dynamic_range},
              {"depth", fabric.depth},
              {"auto_range", fabric.auto_range},
              {"detail", fabric.detail},
              {"show_grid", fabric.show_grid},
              {"show_flat_grid", fabric.show_flat_grid},
              {"opacity", fabric.opacity},
              {"lattice_extent", fabric.lattice_extent},
              {"lattice_strength", fabric.lattice_strength},
              {"lattice_color", word_of(lattice_colors, fabric.lattice_color)},
              {"lattice_opacity", fabric.lattice_opacity},
              {"shell_extent", fabric.shell_extent},
              {"shell_count", fabric.shell_count},
              {"shell_cut", fabric.shell_cut},
              {"shell_opacity", fabric.shell_opacity}}},
            {"section",
             {{"shown", section.shown},
              {"from", body(section.body_a)},
              {"through", body(section.body_b)},
              {"without", body(section.without)}}},
            {"camera", camera_of(session.camera())}};
}

// A file a command is to write: refused unless its name ends as files of that kind do, and
// unless there is none of that name yet or the caller says to write over it.
//
// A command that wrote whatever name it was given could be made to write a script: what a
// scenario is called and described as is the caller's own text, and a caller may be a
// language model reading text that someone else wrote for it. A file ending in .stf or
// .png is run by nothing.
std::filesystem::path file_argument(const Json& arguments, std::string_view key) {
    const auto& name = arguments.at(std::string(key)).get_ref<const std::string&>();
    if (std::ranges::any_of(name, [](char character) {
            const auto code = static_cast<unsigned char>(character);
            return code < 0x20U || code == 0x7FU;
        })) {
        refuse(std::format("a file's name has no control characters in it (a NUL, a line break and the like); got {}",
                           Json(name).dump()));
    }
    return {std::u8string(name.begin(), name.end())};
}

void may_write(const std::filesystem::path& file, std::string_view ending, std::string_view what,
               const Json& arguments) {
    if (file.extension() != std::filesystem::path(ending)) {
        refuse(std::format("{} is written to a file whose name ends in {}; got '{}'", what, ending, file.string()));
    }
    std::error_code error;
    if (std::filesystem::exists(file, error) && !arguments.value("replace", false)) {
        refuse(std::format("there is a file '{}' already; say \"replace\": true to write over it", file.string()));
    }
}

} // namespace stf::control::detail
