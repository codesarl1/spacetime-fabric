// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What comes before the window: the lists the program prints, the preferences a run starts
// with, and the session the options ask for.

module;

#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

module stf.app;

import stf.core;
import stf.gfx;
import stf.kernels;
import stf.renderers;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.ui;
import stf.view;

namespace stf::app {

// The rendering libraries of this build (or the one asked for) with what each can draw through.
int list_gpus(const Options& options) {
    bool found = false;
    std::println("{:<9} {:<9} {:<15} {}", "Renderer", "API", "Type", "Device");
    for (const std::string_view name : stf::gfx::renderer_names()) {
        if (!options.renderer_name.empty() && name != options.renderer_name) {
            continue;
        }
        for (const stf::gfx::AdapterInfo& adapter : stf::gfx::list_adapters(name, options.renderer)) {
            std::println("{:<9} {}", name, adapter.description());
            found = true;
        }
    }
    if (!found) {
        std::println("No usable GPU adapter found.");
        return 1;
    }
    return 0;
}

using stf::view::user_directory; // the platform's place for what this user keeps between runs

// Where the user's own scenarios are kept and looked for: the directory asked for, or
// "scenarios" in the per-user place. Empty if there is neither.
std::filesystem::path scenario_directory(const Options& options) {
    if (!options.scenarios_dir.empty()) {
        return options.scenarios_dir;
    }
    const std::filesystem::path user = user_directory();
    return user.empty() ? user : user / "scenarios";
}

// The preferences a run starts with: this build's own choices, changed by what the user's
// file holds, changed by what the command line asks for. An automated run (--frames,
// --run-for) neither reads nor leaves preferences unless it is told where; the kernel set in
// use when this is called counts as the build's.
RunPreferences start_preferences(const Options& options) {
    RunPreferences run;
    run.defaults = {.renderer = std::string(stf::gfx::renderer_names().front()),
                    .kernels = std::string(stf::kernels::active().name),
                    .typeface = std::string(stf::ui::font_names().front())};
    if (!options.preferences.empty()) {
        run.file = options.preferences;
    } else if (!(options.frames || options.run_for)) {
        if (const std::filesystem::path user = user_directory(); !user.empty()) {
            run.file = user / "preferences.ini";
        }
    }

    stf::view::PreferencesRead read{.preferences = run.defaults, .ignored = {}};
    if (!run.file.empty()) {
        read = stf::view::read_preferences(run.file, run.defaults);
    }
    // A file may name what this build does not contain (it was written by another build):
    // that is left out like a line that cannot be understood.
    stf::view::Preferences& kept = read.preferences;
    if (!stf::gfx::has_renderer(kept.renderer)) {
        read.ignored.push_back(std::format("this build has no renderer '{}'", kept.renderer));
        kept.renderer = run.defaults.renderer;
        kept.gpu_api = run.defaults.gpu_api;
    }
    if (stf::kernels::find(kept.kernels) == nullptr) {
        read.ignored.push_back(std::format("this build has no kernels '{}'", kept.kernels));
        kept.kernels = run.defaults.kernels;
    }
    if (std::ranges::find(stf::ui::font_names(), std::string_view(kept.typeface)) == stf::ui::font_names().end()) {
        read.ignored.push_back(std::format("this build has no typeface '{}'", kept.typeface));
        kept.typeface = run.defaults.typeface;
    }
    for (const std::string& what : read.ignored) {
        std::println(stderr, "note: preferences in '{}': {}; left as the program chooses", run.file.string(), what);
    }
    run.from_file = kept.renderer != run.defaults.renderer || kept.gpu_api != run.defaults.gpu_api;

    run.in_use = kept;
    if (!options.renderer_name.empty()) {
        run.in_use.renderer = options.renderer_name;
    }
    if (options.renderer.api != stf::gfx::GpuApi::automatic) {
        run.in_use.gpu_api = options.renderer.api;
    } else if (!options.renderer_name.empty() && options.renderer_name != kept.renderer) {
        run.in_use.gpu_api = stf::gfx::GpuApi::automatic; // the file's is for the library it names
    }
    if (options.shader_math) {
        run.in_use.shader_math = *options.shader_math;
    }
    if (!options.renderer.vsync) {
        run.in_use.vsync = false;
    }
    if (options.frame_limit) {
        run.in_use.frame_limit = *options.frame_limit;
    }
    if (!options.simd.empty()) {
        run.in_use.kernels = options.simd;
    }
    if (!options.font.empty()) {
        run.in_use.typeface = options.font;
    }
    return run;
}

int list_scenarios(const Options& options) {
    bool first = true;
    std::string_view group;
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        if (info.group != group) {
            group = info.group;
            std::println("{}{}", first ? "" : "\n", group);
        }
        std::println("  {:<16} {}{}", info.key, info.name, first ? "  (default)" : "");
        std::println("  {:<16} {}", "", info.description);
        first = false;
    }
    // The user's own, each by the name of its file, which is what --scenario takes.
    const std::filesystem::path directory = scenario_directory(options);
    if (directory.empty()) {
        return 0;
    }
    std::println("\nYour own, in {}", directory.string());
    const std::vector<stf::view::KeptScenario> kept = stf::view::kept_scenarios(directory);
    if (kept.empty()) {
        std::println("  (none yet: the What if panel keeps them there)");
    }
    for (const stf::view::KeptScenario& entry : kept) {
        const std::string name = entry.file.stem().string();
        if (!entry.error.empty()) {
            std::println("  {:<16} cannot be used: {}", name, entry.error);
            continue;
        }
        std::println("  {:<16} {}", name, entry.name);
        if (!entry.description.empty()) {
            std::println("  {:<16} {}", "", entry.description);
        }
    }
    return 0;
}

// The implementations of the inner loops in this build, and what each runs on here.
int list_simd() {
    std::println("{:<9} {}", "Kernels", "Instructions");
    for (const stf::kernels::KernelSet& set : stf::kernels::available()) {
        std::println("{:<9} {}{}", set.name, set.instructions(),
                     set.name == stf::kernels::active().name ? "  (default)" : "");
    }
    return 0;
}

// The typefaces the interface can be set in, in this build.
int list_fonts() {
    std::println("{:<9} {}", "Typeface", "Name");
    for (const std::string_view name : stf::ui::font_names()) {
        std::println("{:<9} {}{}", name, stf::ui::font_title(name),
                     name == stf::ui::font_names().front() ? "  (default)" : "");
    }
    return 0;
}

// Where the arrangement of the panels is kept between runs: the platform's place for per-user
// settings. Empty if there is none or it cannot be created; the arrangement is then not kept.
std::string layout_file() {
    const std::filesystem::path directory = user_directory();
    if (directory.empty()) {
        return {};
    }
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    return error ? std::string() : (directory / "layout.ini").string();
}

namespace {

// The directory asked for, or "shaders" in the per-user cache; empty if there is neither.
std::filesystem::path shader_cache_asked_for(const Options& options) {
    if (!options.shader_cache.empty()) {
        return options.shader_cache;
    }
    const std::filesystem::path cache = stf::view::cache_directory();
    return cache.empty() ? cache : cache / "shaders";
}

} // namespace

std::filesystem::path shader_cache_directory(const Options& options) {
    if (!options.keep_shaders || (options.shader_cache.empty() && (options.frames || options.run_for))) {
        return {};
    }
    return shader_cache_asked_for(options);
}

int clear_shader_cache(const Options& options) {
    const std::filesystem::path folder = shader_cache_asked_for(options);
    if (folder.empty()) {
        std::println(stderr, "error: this system names no place for a cache; give one with --shader-cache <dir>");
        return 1;
    }
    const stf::gfx::KeptShaders forgotten = stf::gfx::forget_shaders(folder);
    const stf::gfx::KeptShaders left = stf::gfx::kept_shaders(folder);
    std::println("Deleted {} from {}", forgotten.files > 0 ? forgotten.description() : "nothing", folder.string());
    if (left.files > 0) {
        // Another copy of the program has them open: they go when it has done with them.
        std::println(stderr, "error: {} could not be deleted (in use by a running copy of the program?)",
                     left.description());
        return 1;
    }
    return 0;
}

std::expected<void, std::string> write_png(const stf::gfx::Image& image, const std::string& path) {
    if (stbi_write_png(path.c_str(), static_cast<int>(image.width), static_cast<int>(image.height), 4,
                       image.rgba.data(), static_cast<int>(image.width * 4)) == 0) {
        return std::unexpected(std::format("could not write '{}'", path));
    }
    return {};
}

// The scenario the options ask for: a built-in one by its key; else a file by its path; else
// one of the user's own by the name of its file.
std::expected<stf::Scenario, std::string> find_scenario(const Options& options) {
    namespace fs = std::filesystem;
    if (options.scenario.empty()) {
        return stf::make_scenario(stf::scenario_catalogue().front().key);
    }
    auto built_in = stf::make_scenario(options.scenario);
    if (built_in) {
        return built_in;
    }
    std::error_code error;
    const fs::path named(options.scenario);
    if (fs::is_regular_file(named, error)) {
        return stf::read_scenario_file(named);
    }
    if (const fs::path directory = scenario_directory(options); !directory.empty()) {
        const fs::path kept = directory / (options.scenario + std::string(stf::scenario_file_ending));
        if (fs::is_regular_file(kept, error)) {
            return stf::read_scenario_file(kept);
        }
    }
    if (named.has_parent_path() || named.extension() == stf::scenario_file_ending) {
        return std::unexpected(std::format("cannot read the scenario file '{}'", options.scenario));
    }
    return std::unexpected(std::format("{} (see --list-scenarios)", built_in.error()));
}

// The session the options ask for, or what is wrong with them.
std::expected<stf::view::Session, std::string> make_session(const Options& options) {
    auto scenario = find_scenario(options);
    if (!scenario) {
        return std::unexpected(scenario.error());
    }
    stf::view::Session session(std::move(*scenario));

    for (const Options::WhatIf& change : options.what_ifs) {
        const stf::Scenario& current = session.simulation().scenario();
        const int body = stf::view::find_body_index(current, change.body);
        const int around = stf::view::find_body_index(current, change.around);
        for (const auto& [index, name] : {std::pair{body, &change.body}, std::pair{around, &change.around}}) {
            if (index == stf::view::barycenter) {
                return std::unexpected(std::format("scenario '{}' has no body '{}'", current.key, *name));
            }
        }
        stf::view::apply(
            session,
            {.body = body, .around = around, .speed = change.speed, .distance = change.distance, .mass = change.mass});
    }

    if (!options.focus.empty()) {
        const int body = stf::view::find_body_index(session.simulation().scenario(), options.focus);
        if (body == stf::view::barycenter && options.focus != "barycenter" && options.focus != "barycentre") {
            return std::unexpected(
                std::format("scenario '{}' has no body '{}'", session.simulation().scenario().key, options.focus));
        }
        session.focus_on(body);
        session.frame_all();
    }
    if (options.body_scale) {
        session.settings().body_scale = *options.body_scale;
    }
    if (!options.cut.empty()) {
        std::array<int, 3> bodies = {-1, -1, -1};
        for (std::size_t i = 0; i < options.cut.size(); ++i) {
            bodies[i] = stf::view::find_body_index(session.simulation().scenario(), options.cut[i]);
            if (bodies[i] == stf::view::barycenter) {
                return std::unexpected(
                    std::format("scenario '{}' has no body '{}'", session.simulation().scenario().key, options.cut[i]));
            }
        }
        session.settings().section = {.shown = true, .body_a = bodies[0], .body_b = bodies[1], .without = bodies[2]};
    }
    if (!options.trail_color.empty()) {
        stf::view::ViewSettings& settings = session.settings();
        settings.trail_color = stf::view::trail_quantity(options.trail_color[0])->color;
        for (std::size_t i = 1; i < options.trail_color.size(); ++i) {
            const std::string& key = options.trail_color[i];
            const int body = stf::view::find_body_index(session.simulation().scenario(), key);
            if (body == stf::view::barycenter && !(i == 1 && (key == "barycentre" || key == "barycenter"))) {
                return std::unexpected(
                    std::format("scenario '{}' has no body '{}'", session.simulation().scenario().key, key));
            }
            (i == 1 ? settings.trail_measured_from : settings.trail_colored) = body;
        }
    }
    if (options.zoom) {
        session.camera().zoom(1.0 / *options.zoom);
    }
    if (options.look_from == "above") {
        session.look_from(stf::view::Outlook::above);
    } else if (options.look_from == "side") {
        session.look_from(stf::view::Outlook::side);
    } else if (options.look_from == "isometric") {
        session.look_from(stf::view::Outlook::isometric);
    } else if (options.look_from == "oblique") {
        session.look_from(stf::view::Outlook::oblique);
    }
    if (options.orthographic) {
        session.camera().orthographic = true;
    }
    if (options.pitch) {
        session.camera().pitch = *options.pitch * 3.141592653589793 / 180.0;
    }
    stf::view::FabricSettings& fabric = session.settings().fabric;
    if (options.fabric == "off") {
        fabric.form = stf::view::FabricForm::none;
    } else if (options.fabric == "lattice") {
        fabric.form = stf::view::FabricForm::lattice;
    } else if (options.fabric == "shells") {
        fabric.form = stf::view::FabricForm::shells;
    } else if (!options.fabric.empty()) {
        fabric.form = stf::view::FabricForm::sheet;
        fabric.transform = options.fabric == "linear" ? stf::DepthTransform::linear : stf::DepthTransform::logarithmic;
    }
    if (!options.flat_grid) {
        fabric.show_flat_grid = false;
    }
    if (options.cut_shells) {
        fabric.shell_cut = true;
    }
    if (!options.lattice_color.empty()) {
        fabric.lattice_color = options.lattice_color == "slowing" ? stf::view::LatticeColor::clock_slowing
                                                                  : stf::view::LatticeColor::curvature;
    }
    if (!options.field.empty()) {
        fabric.frame = options.field == "local" ? stf::view::FieldFrame::local : stf::view::FieldFrame::barycentric;
    }
    if (options.pan) {
        // Along the plane of the sheet, if one is shown: a picture is composed to know it by.
        // Looking to the right of the body is the picture going left; above it, going down.
        constexpr double tall = 1000.0;
        session.compose(1000, 1000);
        session.pan(-(*options.pan)[0] * tall, (*options.pan)[1] * tall, tall);
    }
    if (options.time_warp) {
        session.pacer().set_time_warp(*options.time_warp);
    }
    session.pacer().set_paused(options.paused);
    if (!options.frames) {
        // Interactive: the physics gets at most this much of each frame, so that the picture
        // stays smooth; a time warp it cannot keep up with then runs slower than asked. An
        // automated run has no such limit, so that its result does not depend on the machine.
        session.pacer().set_step_budget(0.010);
    }
    return session;
}

} // namespace stf::app
