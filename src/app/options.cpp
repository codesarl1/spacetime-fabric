// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The command line of spacetime_fabric: its options, and the text that describes them.

module;

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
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

#if defined(STF_HAS_AUTOMATION)
#  define STF_USAGE_OF_SERVE                                                                                           \
      "  --serve            Let another program drive this one: its messages (JSON-RPC 2.0, MCP)\n"                    \
      "                     come in on the standard input, one a line, and the answers go out on\n"                    \
      "                     the standard output. Whatever else there is to say goes to the error\n"                    \
      "                     output, and the program ends when the input does (docs/AUTOMATION.md)\n"                   \
      "\n"
#else
#  define STF_USAGE_OF_SERVE ""
#endif

constexpr std::string_view usage_text =
    "Usage: spacetime_fabric [options]\n"
    "\n"
    "Options take their value as --name=value or --name value.\n"
    "\n"
    "  --scenario <name>  Start with this scenario: a built-in one or one of your own, by its\n"
    "                     name in --list-scenarios, or a scenario file (see docs/USER_GUIDE.md)\n"
    "  --list-scenarios   List the built-in scenarios and your own, then exit\n"
    "  --scenarios-dir <dir>  Keep and look for scenarios of your own in this directory\n"
    "                     instead of the one for this user\n"
    "  --time-warp <x>    Simulated seconds per real second (negative: backwards)\n"
    "  --paused           Start paused\n"
    "  --focus <body>     Follow this body, e.g. earth, or the barycentre\n"
    "  --body-scale <x>   Draw bodies x times their true size\n"
    "  --zoom <x>         Start x times closer than the view of everything (below 1: farther)\n"
    "  --pitch <deg>      Start looking from this many degrees above the plane (-90 to 90)\n"
    "  --look-from <where>  Start with one of the standard views: oblique (in perspective, from\n"
    "                     30 degrees up), or orthographic from above, from the side (the sheet\n"
    "                     edge-on) or isometric\n"
    "  --orthographic     Start with a parallel projection instead of perspective: things are\n"
    "                     the same size however far away, and lengths can be measured off\n"
    "  --pan <x>,<y>      Start looking this far to the right of and above the body followed,\n"
    "                     in heights of the picture\n"
    "\n"
    "  --panel <name>     Bring this panel's tab to the front: simulation, physics, view,\n"
    "                     fabric, diagnostics, bodies, performance, cross-section, guide or\n"
    "                     what-if (may be repeated)\n"
    "  --what-if <body>,<from>,<speed>[,<distance>[,<mass>]]\n"
    "                     Change a body before the start, as the What if panel does: its speed\n"
    "                     and its distance counted from the body <from>, and its mass, each\n"
    "                     as a multiple of what it is. moon,earth,0 stops the Moon beside the\n"
    "                     Earth; moon,earth,1.5 sends it away (may be repeated)\n"
    "  --cut <a>,<b>[,<c>]  Show the sheet in profile along the line from body a through body\n"
    "                     b, in the Cross-section panel; with c, compared with the sheet as\n"
    "                     it would be without body c\n"
    "  --trail-color <what>[,<from>[,<body>]]  Colour the trails by a quantity: distance,\n"
    "                     speed, radial_speed, acceleration, kinetic_energy, potential_energy,\n"
    "                     orbital_energy, eccentricity or clock_slowing (or body, their own\n"
    "                     colours);\n"
    "                     measured from the body <from> (or barycentre), and only <body>'s\n"
    "                     trail if given. distance,earth,moon colours the Moon's orbit by\n"
    "                     its distance from the Earth\n"
    "  --guide <step>     Start in the guide to what the sheet is, at this step (1 to 6)\n"
    "  --font <name>      Set the interface in this typeface (see --list-fonts)\n"
    "  --list-fonts       List the typefaces this build has, then exit\n"
    "\n"
    "  --fabric <how>     How the fabric is drawn: as a sheet with log (logarithmic) or linear\n"
    "                     (true proportion) depth, as shells (the surfaces in space on which\n"
    "                     clocks run equally slow), as a lattice in three dimensions, or off\n"
    "  --cut-shells       Leave out what of the shells is above the sheet's plane, to see inside\n"
    "  --field <which>    What it shows: local (the sheet: the field as found falling with the\n"
    "                     body followed; the lattice: bodies in and near it) or whole (the\n"
    "                     field of every body)\n"
    "  --lattice-color <what>  What the lattice's lines are bright by: curvature (the tidal\n"
    "                     field) or slowing (of clocks)\n"
    "  --no-flat-grid     Leave out the faint flat grid drawn with the sheet to compare it\n"
    "                     with: the sheet as it would lie with no well in it\n"
    "\n"
    "  --simd <name>      Use this implementation of the inner loops: scalar, eigen, or\n"
    "                     another one this build contains (see --list-simd)\n"
    "  --list-simd        List the implementations this build contains and the processor\n"
    "                     instructions each uses on this machine, then exit\n"
    "\n"
    "  --renderer <name>  Draw with this rendering library: dawn or bgfx, if this build contains\n"
    "                     it (see --list-gpu)\n"
    "  --list-gpu         List the rendering libraries in this build and the GPU adapters each\n"
    "                     can use, then exit\n"
    "  --gpu-api <name>   Use one API: metal, d3d12, d3d11, vulkan, opengl, opengles\n"
    "  --gpu-software     Use a CPU (software) adapter\n"
    "  --no-vsync         Do not wait for the display between frames\n"
    "  --frame-limit <n>  Draw at most n pictures a second (1 to 1000), with or without\n"
    "                     --no-vsync; 0 for no limit\n"
    "  --shader-math <how>  How the GPU carries out the arithmetic of the shaders: exact (as\n"
    "                     written, everywhere), geometry (as written where things are placed,\n"
    "                     as it likes where they are coloured: nearly as fast as fast) or fast\n"
    "                     (as it likes: the sheet is then drawn less exactly)\n"
    "  --fast-shader-math The same as --shader-math fast\n"
    "  --shader-cache <dir>  Keep the shaders Dawn compiles for the GPU in this directory, so\n"
    "                     that later starts need not compile them again (by default in the\n"
    "                     per-user cache; an automated run keeps none unless given one)\n"
    "  --no-shader-cache  Keep no compiled shaders: compile them anew at every start\n"
    "  --clear-shader-cache  Delete the compiled shaders kept from earlier starts (in the\n"
    "                     per-user cache, or in the --shader-cache directory), then exit\n"
    "  --preferences <file>  Remember what is chosen in the Preferences panel in this file\n"
    "                     instead of the one for this user, and start with what it holds.\n"
    "                     Options given here count for this run and come first\n"
    "\n" STF_USAGE_OF_SERVE "  --frames <n>       Render n frames of 1/60 s each, then exit\n"
    "  --run-for <s>      Run in real time for s seconds, then exit\n"
    "  --screenshot <f>   Write the last frame to the PNG file f, then exit\n"
    "                     (30 frames unless --frames says otherwise)\n"
    "  --renew-renderer <n>  After n frames, replace the renderer by a new one, as choosing\n"
    "                     another GPU API in the Performance panel does (for automated tests)\n"
    "  --switch-renderer <n>  After n frames, go over to the next rendering library this build\n"
    "                     contains, as choosing it in the Performance panel does\n"
    "  --version          Print the version, then exit\n"
    "  --credits          Print who made the program, the scientific references, and the\n"
    "                     licences of the program and of the open-source code in it, then exit\n"
    "  --help             Show this text\n";

template <typename Number>
std::optional<Number> parse_number(std::string_view text) {
    Number value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    if constexpr (std::is_floating_point_v<Number>) {
        if (!std::isfinite(value)) {
            return std::nullopt; // "nan", "inf" and numbers too large for a double are no answer
        }
    }
    return value;
}

std::expected<Options, std::string> parse_arguments(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];

        // Options with a value: "--name=value" or "--name value".
        std::string_view value;
        const auto takes_value = [&](std::string_view name) -> std::expected<bool, std::string> {
            if (argument == name) {
                if (i + 1 >= argc) {
                    return std::unexpected(std::format("{} needs a value", name));
                }
                value = argv[++i];
                return true;
            }
            if (argument.starts_with(name) && argument.substr(name.size()).starts_with('=')) {
                value = argument.substr(name.size() + 1);
                return true;
            }
            return false;
        };
        const auto is = [&](std::string_view name) -> std::expected<bool, std::string> {
            auto matched = takes_value(name);
            if (matched && *matched && value.empty()) {
                return std::unexpected(std::format("{} needs a value", name));
            }
            return matched;
        };

        if (argument == "--list-gpu") {
            options.list_gpu = true;
        } else if (argument == "--list-scenarios") {
            options.list_scenarios = true;
        } else if (argument == "--list-simd") {
            options.list_simd = true;
        } else if (argument == "--gpu-software") {
            options.renderer.software = true;
        } else if (argument == "--no-vsync") {
            options.renderer.vsync = false;
        } else if (argument == "--no-flat-grid") {
            options.flat_grid = false;
        } else if (argument == "--cut-shells") {
            options.cut_shells = true;
        } else if (argument == "--clear-shader-cache") {
            options.clear_shader_cache = true;
        } else if (argument == "--no-shader-cache") {
            options.keep_shaders = false;
        } else if (const auto cache = is("--shader-cache"); !cache || *cache) {
            if (!cache) {
                return std::unexpected(cache.error());
            }
            options.shader_cache = value;
        } else if (argument == "--fast-shader-math") {
            options.shader_math = stf::gfx::ShaderMath::fast;
        } else if (const auto math = is("--shader-math"); !math || *math) {
            const auto parsed = math ? stf::gfx::parse_shader_math(value) : std::nullopt;
            if (!parsed) {
                return std::unexpected(std::format("--shader-math needs exact, geometry or fast, got '{}'", value));
            }
            options.shader_math = *parsed;
        } else if (const auto preferences = is("--preferences"); !preferences || *preferences) {
            if (!preferences) {
                return std::unexpected(preferences.error());
            }
            options.preferences = value;
        } else if (argument == "--paused") {
            options.paused = true;
#if defined(STF_HAS_AUTOMATION)
        } else if (argument == "--serve") {
            options.serve = true;
#endif
        } else if (const auto scenario = is("--scenario"); !scenario || *scenario) {
            if (!scenario) {
                return std::unexpected(scenario.error());
            }
            options.scenario = value;
        } else if (const auto scenarios = is("--scenarios-dir"); !scenarios || *scenarios) {
            if (!scenarios) {
                return std::unexpected(scenarios.error());
            }
            options.scenarios_dir = value;
        } else if (const auto focus = is("--focus"); !focus || *focus) {
            if (!focus) {
                return std::unexpected(focus.error());
            }
            options.focus = value;
        } else if (const auto screenshot = is("--screenshot"); !screenshot || *screenshot) {
            if (!screenshot) {
                return std::unexpected("--screenshot needs a file name");
            }
            options.screenshot = value;
        } else if (const auto api = is("--gpu-api"); !api || *api) {
            if (!api) {
                return std::unexpected(api.error());
            }
            const auto parsed = stf::gfx::parse_gpu_api(value);
            if (!parsed) {
                return std::unexpected(std::format("unknown GPU API '{}'", value));
            }
            options.renderer.api = *parsed;
        } else if (const auto renderer = is("--renderer"); !renderer || *renderer) {
            if (!renderer || !stf::gfx::has_renderer(value)) {
                std::string built_in;
                for (const std::string_view name : stf::gfx::renderer_names()) {
                    built_in += std::format("{}{}", built_in.empty() ? "" : ", ", name);
                }
                return std::unexpected(std::format("--renderer needs one of {}; got '{}'", built_in, value));
            }
            options.renderer_name = value;
        } else if (const auto frames = is("--frames"); !frames || *frames) {
            const auto parsed = frames ? parse_number<int>(value) : std::nullopt;
            if (!parsed || *parsed <= 0) {
                return std::unexpected(std::format("--frames needs a positive integer, got '{}'", value));
            }
            options.frames = *parsed;
        } else if (const auto limit = is("--frame-limit"); !limit || *limit) {
            const auto parsed = limit ? parse_number<int>(value) : std::nullopt;
            if (!parsed || *parsed < 0 || *parsed > stf::view::most_frames_a_second) {
                return std::unexpected(std::format("--frame-limit needs a whole number of pictures a second from 0 "
                                                   "(no limit) to {}, got '{}'",
                                                   stf::view::most_frames_a_second, value));
            }
            options.frame_limit = *parsed;
        } else if (const auto run_for = is("--run-for"); !run_for || *run_for) {
            const auto parsed = run_for ? parse_number<double>(value) : std::nullopt;
            if (!parsed || *parsed <= 0.0) {
                return std::unexpected(std::format("--run-for needs a positive number of seconds, got '{}'", value));
            }
            options.run_for = *parsed;
        } else if (const auto warp = is("--time-warp"); !warp || *warp) {
            const auto parsed = warp ? parse_number<double>(value) : std::nullopt;
            if (!parsed) {
                return std::unexpected(std::format("--time-warp needs a number, got '{}'", value));
            }
            options.time_warp = *parsed;
        } else if (const auto scale = is("--body-scale"); !scale || *scale) {
            const auto parsed = scale ? parse_number<double>(value) : std::nullopt;
            if (!parsed || *parsed <= 0.0) {
                return std::unexpected(std::format("--body-scale needs a positive number, got '{}'", value));
            }
            options.body_scale = *parsed;
        } else if (const auto zoom = is("--zoom"); !zoom || *zoom) {
            const auto parsed = zoom ? parse_number<double>(value) : std::nullopt;
            if (!parsed || *parsed <= 0.0) {
                return std::unexpected(std::format("--zoom needs a positive number, got '{}'", value));
            }
            options.zoom = *parsed;
        } else if (const auto pitch = is("--pitch"); !pitch || *pitch) {
            const auto parsed = pitch ? parse_number<double>(value) : std::nullopt;
            if (!parsed || std::abs(*parsed) > 90.0) {
                return std::unexpected(
                    std::format("--pitch needs a number of degrees from -90 to 90, got '{}'", value));
            }
            options.pitch = *parsed;
        } else if (argument == "--orthographic") {
            options.orthographic = true;
        } else if (const auto look = is("--look-from"); !look || *look) {
            if (!look || (value != "oblique" && value != "above" && value != "side" && value != "isometric")) {
                return std::unexpected(
                    std::format("--look-from needs oblique, above, side or isometric, got '{}'", value));
            }
            options.look_from = value;
        } else if (const auto pan = is("--pan"); !pan || *pan) {
            const std::size_t comma = value.find(',');
            const auto right =
                pan && comma != std::string_view::npos ? parse_number<double>(value.substr(0, comma)) : std::nullopt;
            const auto up = right ? parse_number<double>(value.substr(comma + 1)) : std::nullopt;
            if (!right || !up) {
                return std::unexpected(std::format("--pan needs two numbers as x,y, got '{}'", value));
            }
            options.pan = std::array<double, 2>{*right, *up};
        } else if (const auto fabric = is("--fabric"); !fabric || *fabric) {
            if (!fabric ||
                (value != "off" && value != "log" && value != "linear" && value != "shells" && value != "lattice")) {
                return std::unexpected(
                    std::format("--fabric needs off, log, linear, shells or lattice, got '{}'", value));
            }
            options.fabric = value;
        } else if (const auto color = is("--lattice-color"); !color || *color) {
            if (!color || (value != "curvature" && value != "slowing")) {
                return std::unexpected(std::format("--lattice-color needs curvature or slowing, got '{}'", value));
            }
            options.lattice_color = value;
        } else if (const auto field = is("--field"); !field || *field) {
            if (!field || (value != "local" && value != "whole")) {
                return std::unexpected(std::format("--field needs local or whole, got '{}'", value));
            }
            options.field = value;
        } else if (const auto panel = is("--panel"); !panel || *panel) {
            const auto names = stf::ui::Workspace::panel_names();
            const auto same = [&](std::string_view name) { return stf::ui::Workspace::same_panel_name(name, value); };
            if (!panel || std::ranges::none_of(names, same)) {
                return std::unexpected(std::format("--panel needs the name of a panel, got '{}'", value));
            }
            options.panels.emplace_back(value);
        } else if (const auto what_if = is("--what-if"); !what_if || *what_if) {
            std::vector<std::string_view> parts;
            for (std::string_view rest = value; what_if;) {
                const std::size_t comma = rest.find(',');
                parts.push_back(rest.substr(0, comma));
                if (comma == std::string_view::npos) {
                    break;
                }
                rest.remove_prefix(comma + 1);
            }
            Options::WhatIf change;
            bool understood = parts.size() >= 3 && parts.size() <= 5 && !parts[0].empty() && !parts[1].empty() &&
                              parts[0] != parts[1];
            if (understood) {
                change.body = parts[0];
                change.around = parts[1];
                const std::array<double*, 3> factors = {&change.speed, &change.distance, &change.mass};
                for (std::size_t part = 2; part < parts.size(); ++part) {
                    const auto factor = parse_number<double>(parts[part]);
                    understood = understood && factor && std::isfinite(*factor);
                    *factors[part - 2] = factor.value_or(1.0);
                }
                understood = understood && change.distance > 0.0 && change.mass >= 0.0;
            }
            if (!understood) {
                return std::unexpected(std::format("--what-if needs two different bodies and up to three factors, as "
                                                   "body,from,speed[,distance[,mass]]; got '{}'",
                                                   value));
            }
            options.what_ifs.push_back(std::move(change));
        } else if (const auto cut = is("--cut"); !cut || *cut) {
            std::vector<std::string> keys;
            for (std::string_view rest = value; cut;) {
                const std::size_t comma = rest.find(',');
                keys.emplace_back(rest.substr(0, comma));
                if (comma == std::string_view::npos) {
                    break;
                }
                rest.remove_prefix(comma + 1);
            }
            if (keys.size() < 2 || keys.size() > 3 || std::ranges::any_of(keys, &std::string::empty)) {
                return std::unexpected(std::format("--cut needs two or three bodies as a,b or a,b,c, got '{}'", value));
            }
            options.cut = std::move(keys);
        } else if (const auto trail = is("--trail-color"); !trail || *trail) {
            std::vector<std::string> parts;
            for (std::string_view rest = value; trail;) {
                const std::size_t comma = rest.find(',');
                parts.emplace_back(rest.substr(0, comma));
                if (comma == std::string_view::npos) {
                    break;
                }
                rest.remove_prefix(comma + 1);
            }
            if (!trail || parts.size() > 3 || std::ranges::any_of(parts, &std::string::empty) ||
                stf::view::trail_quantity(parts[0]) == nullptr) {
                return std::unexpected(std::format(
                    "--trail-color needs a quantity (distance, speed, radial_speed, acceleration, kinetic_energy, "
                    "potential_energy, orbital_energy, eccentricity, clock_slowing or body), then the body it is "
                    "measured from "
                    "and the body whose trail, got '{}'",
                    value));
            }
            options.trail_color = std::move(parts);
        } else if (const auto guide = is("--guide"); !guide || *guide) {
            const auto step = guide ? parse_number<int>(value) : std::nullopt;
            if (!step || *step < 1 || *step > static_cast<int>(stf::view::guide_steps().size())) {
                return std::unexpected(
                    std::format("--guide needs a step from 1 to {}, got '{}'", stf::view::guide_steps().size(), value));
            }
            options.guide = step;
        } else if (const auto font = is("--font"); !font || *font) {
            if (!font || std::ranges::find(stf::ui::font_names(), value) == stf::ui::font_names().end()) {
                std::string built_in;
                for (const std::string_view name : stf::ui::font_names()) {
                    built_in += std::format("{}{}", built_in.empty() ? "" : ", ", name);
                }
                return std::unexpected(std::format("--font needs one of {}; got '{}'", built_in, value));
            }
            options.font = value;
        } else if (argument == "--list-fonts") {
            options.list_fonts = true;
        } else if (const auto simd = is("--simd"); !simd || *simd) {
            if (!simd || stf::kernels::find(value) == nullptr) {
                std::string built_in;
                for (const stf::kernels::KernelSet& set : stf::kernels::available()) {
                    built_in += std::format("{}{}", built_in.empty() ? "" : ", ", set.name);
                }
                return std::unexpected(std::format("--simd needs one of {}; got '{}'", built_in, value));
            }
            options.simd = value;
        } else if (const auto renew = is("--renew-renderer"); !renew || *renew) {
            const auto parsed = renew ? parse_number<int>(value) : std::nullopt;
            if (!parsed || *parsed < 1) {
                return std::unexpected(std::format("--renew-renderer needs a positive integer, got '{}'", value));
            }
            options.renew_renderer = *parsed;
        } else if (const auto change = is("--switch-renderer"); !change || *change) {
            const auto parsed = change ? parse_number<int>(value) : std::nullopt;
            if (!parsed || *parsed < 1) {
                return std::unexpected(std::format("--switch-renderer needs a positive integer, got '{}'", value));
            }
            options.switch_renderer = *parsed;
        } else {
            return std::unexpected(std::format("unknown option '{}'", argument));
        }
    }
    if (!options.screenshot.empty() && !options.frames && !options.run_for) {
        options.frames = 30; // enough for the interface to settle
    }
    return options;
}

std::string_view usage() {
    return usage_text;
}

} // namespace stf::app
