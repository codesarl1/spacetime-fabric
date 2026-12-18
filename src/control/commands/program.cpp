// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands that only a program with the guide, a display or preferences can do: the
// guide, how the program runs, its pictures, its panels, and quitting.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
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

namespace {

// --- The guide ---------------------------------------------------------------------------------

// The two bodies the guide is told with, or a refusal where the system has no two.
view::GuideFacts facts_for_guide(const view::Session& session) {
    const view::GuideFacts facts = view::guide_facts(session);
    if (facts.big < 0) {
        refuse("the guide is told with two bodies, one going round the other, and this system has no two");
    }
    return facts;
}

// --- How the program runs ----------------------------------------------------------------------

Json preferences_of(const view::Preferences& preferences) {
    return {{"renderer", preferences.renderer},
            {"gpu_api", gfx::to_string(preferences.gpu_api)},
            {"shader_arithmetic", gfx::to_string(preferences.shader_math)},
            {"vsync", preferences.vsync},
            {"frame_limit", preferences.frame_limit},
            {"kernels", preferences.kernels},
            {"typeface", preferences.typeface}};
}

// Refuses for a panel there is none of, with those there are.
[[noreturn]] void no_panel(const Host& host, std::string_view name) {
    std::string names;
    if (host.panel_names) {
        for (const std::string_view one : host.panel_names()) {
            names += std::format("{}\"{}\"", names.empty() ? "" : ", ", one);
        }
    }
    refuse(std::format("there is no panel \"{}\"{}", name,
                       names.empty() ? std::string() : std::format(": there are {}", names)));
}

} // namespace

Json guide_steps(Host& host, const Json&) {
    const view::GuideFacts facts = facts_for_guide(*host.session);
    const std::span<const view::GuideStep> steps = view::guide_steps();
    Json list = Json::array();
    for (std::size_t i = 0; i < steps.size(); ++i) {
        list.push_back({{"step", i + 1}, {"title", steps[i].title}, {"text", view::fill(steps[i].text, facts)}});
    }
    return {
        {"introduction", view::guide_introduction()},
        {"told_with", Json::array({host.session->simulation().bodies()[static_cast<std::size_t>(facts.big)].key,
                                   host.session->simulation().bodies()[static_cast<std::size_t>(facts.small)].key})},
        {"steps", std::move(list)},
        {"at", host.guide->running() ? Json(host.guide->step() + 1) : Json(nullptr)}};
}

Json guide_go(Host& host, const Json& arguments) {
    const view::GuideFacts facts = facts_for_guide(*host.session);
    const std::span<const view::GuideStep> steps = view::guide_steps();
    const auto step = arguments["step"].get<std::size_t>();
    if (step > steps.size()) {
        refuse(std::format("the guide has {} steps; there is no step {}", steps.size(), step));
    }
    host.guide->start(*host.session, step - 1); // (already running, it goes to the step)
    return {{"step", step},
            {"of", steps.size()},
            {"title", steps[step - 1].title},
            {"text", view::fill(steps[step - 1].text, facts)},
            {"fabric", word_of(forms, host.session->settings().fabric.form)}};
}

Json guide_leave(Host& host, const Json&) {
    if (!host.guide->running()) {
        refuse("the guide is not running: there is nothing to leave");
    }
    host.guide->leave(*host.session);
    return {{"left", true}};
}

Json preferences_get(Host& host, const Json&) {
    Json result = {{"in_use", preferences_of(host.preferences())}};
    if (host.preference_choices) {
        const PreferenceChoices choices = host.preference_choices();
        Json arithmetic = Json::array();
        for (const gfx::ShaderMath math : gfx::all_shader_math()) {
            arithmetic.push_back(gfx::to_string(math));
        }
        result["choices"] = {{"renderer", choices.renderers},
                             {"gpu_api", choices.gpu_apis},
                             {"shader_arithmetic", std::move(arithmetic)},
                             {"kernels", choices.kernels},
                             {"typeface", choices.typefaces}};
    }
    return result;
}

Json preferences_set(Host& host, const Json& arguments) {
    if (arguments.empty()) {
        refuse("nothing to set was given: see what preferences_get shows");
    }
    view::Preferences wanted = host.preferences();
    const PreferenceChoices choices = host.preference_choices ? host.preference_choices() : PreferenceChoices{};
    // The names there are of something, for a refusal: 'are "dawn", "bgfx"'.
    const auto listed = [](const std::vector<std::string>& among) {
        std::string list;
        for (const std::string& one : among) {
            list += std::format("{}\"{}\"", list.empty() ? "are " : ", ", one);
        }
        return list.empty() ? std::string("is none to choose") : list;
    };
    // One of the names there are, where the program says which there are.
    const auto named = [&](std::string_view key, std::string_view what,
                           const std::vector<std::string>& among) -> std::optional<std::string> {
        const auto given = arguments.find(key);
        if (given == arguments.end()) {
            return std::nullopt;
        }
        std::string name = given->get<std::string>();
        if (host.preference_choices && std::ranges::find(among, name) == among.end()) {
            refuse(std::format("there is no {} {}: there {}", what, given->dump(), listed(among)));
        }
        return name;
    };
    const std::string renderer_in_use = wanted.renderer;
    if (const auto renderer = named("renderer", "rendering library", choices.renderers)) {
        wanted.renderer = *renderer;
    }
    if (const auto api = arguments.find("gpu_api"); api != arguments.end()) {
        const std::string name = api->get<std::string>();
        const std::optional<gfx::GpuApi> known = name == gfx::to_string(gfx::GpuApi::automatic)
                                                     ? std::optional(gfx::GpuApi::automatic)
                                                     : gfx::parse_gpu_api(name);
        if (!known) {
            refuse(std::format("there is no graphics interface {}", api->dump()));
        }
        // What another rendering library can draw through is not known here: the program
        // takes what that one has, if it has not this. The one in use is known.
        if (host.preference_choices && wanted.renderer == renderer_in_use &&
            std::ranges::find(choices.gpu_apis, name) == choices.gpu_apis.end()) {
            refuse(std::format("{} cannot draw through {} here: there {}", wanted.renderer, api->dump(),
                               listed(choices.gpu_apis)));
        }
        wanted.gpu_api = *known;
    }
    if (const auto arithmetic = arguments.find("shader_arithmetic"); arithmetic != arguments.end()) {
        const std::optional<gfx::ShaderMath> known = gfx::parse_shader_math(arithmetic->get<std::string_view>());
        if (!known) {
            refuse(std::format("there is no shader arithmetic {}", arithmetic->dump()));
        }
        wanted.shader_math = *known;
    }
    wanted.vsync = arguments.value("vsync", wanted.vsync);
    wanted.frame_limit = arguments.value("frame_limit", wanted.frame_limit); // within bounds: the schema holds it
    if (const auto kernels = named("kernels", "set of inner loops", choices.kernels)) {
        wanted.kernels = *kernels;
    }
    if (const auto typeface = named("typeface", "typeface", choices.typefaces)) {
        wanted.typeface = *typeface;
    }
    host.set_preferences(wanted);
    return {{"asked_for", preferences_of(wanted)},
            {"note", "in use from the next frame on, as far as it can be had: preferences_get says what is"}};
}

Json picture_save(Host& host, const Json& arguments) {
    const std::filesystem::path file(arguments["file"].get<std::string>());
    may_write(file, ".png", "a picture", arguments);
    if (arguments.value("of", std::string("scene")) == "window") {
        if (!host.save_window) {
            refuse("this program has no window to make a picture of: the picture of the scene is the one there is");
        }
        if (arguments.contains("width") || arguments.contains("height")) {
            refuse("the window has the size it has: width and height are for the picture of the scene");
        }
        const auto saved = host.save_window(file);
        if (!saved) {
            refuse(saved.error());
        }
        return {{"file", file.generic_string()}, {"of", "window"}, {"width", saved->width}, {"height", saved->height}};
    }
    const std::uint32_t width = arguments.value("width", host.width);
    const std::uint32_t height = arguments.value("height", host.height);
    const auto saved = host.save_picture(file, width, height);
    if (!saved) {
        refuse(saved.error());
    }
    return {{"file", file.generic_string()}, {"of", "scene"}, {"width", width}, {"height", height}};
}

Json panel_list(Host& host, const Json&) {
    Json panels = Json::array();
    for (const std::string_view name : host.panel_names()) {
        Json panel = {{"name", name}};
        if (host.panel_open) {
            panel["open"] = host.panel_open(name);
        }
        panels.push_back(std::move(panel));
    }
    return {{"panels", std::move(panels)}};
}

Json panel_show(Host& host, const Json& arguments) {
    const std::string_view name = arguments["panel"].get<std::string_view>();
    if (!host.show_panel(name)) {
        no_panel(host, name);
    }
    return {{"panel", name}};
}

Json panel_hide(Host& host, const Json& arguments) {
    const std::string_view name = arguments["panel"].get<std::string_view>();
    if (!host.hide_panel(name)) {
        no_panel(host, name);
    }
    return {{"panel", name}};
}

Json quit(Host& host, const Json&) {
    host.quit();
    return {{"quitting", true}};
}

} // namespace stf::control::detail
