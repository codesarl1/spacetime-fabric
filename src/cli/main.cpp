// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf: the engine from the command line, without a window or a GPU. It runs a scenario and
// prints where the bodies are, as a table that other programs read.

#include <Eigen/Core>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "serve.hpp"

import stf.engine;

namespace {

// `stf serve` is there in builds with the automation module (STF_AUTOMATION).
#if defined(STF_HAS_AUTOMATION)
#  define STF_USAGE_OF_SERVE                                                                                           \
      "  serve [<key>]        Lets another program drive a session through the standard input\n"                       \
      "                       and output: JSON-RPC 2.0 and MCP. With --file <path> a scenario\n"                       \
      "                       file; sun-earth-moon unless told. --scenarios-dir <path> is where\n"                     \
      "                       scenarios are kept, and --simd <name> chooses the inner loops.\n"                        \
      "                       See docs/AUTOMATION.md\n"
#else
#  define STF_USAGE_OF_SERVE ""
#endif

constexpr std::string_view usage_text =
    "Usage: stf <command> [options]\n"
    "\n"
    "The engine of Spacetime Fabric without its display: bodies moving under gravity, by\n"
    "Newton's law or by general relativity at first post-Newtonian order.\n"
    "\n"
    "Commands\n"
    "  list                 The scenarios that are built in\n"
    "  scenario <key>       A built-in scenario as text, in the format of scenario files:\n"
    "                       to change and to run with --file\n"
    "  run <key>            Runs a built-in scenario and prints where the bodies are\n"
    "  run --file <path>    The same for a scenario file\n" STF_USAGE_OF_SERVE
    "  credits              Who made the program, the scientific references, and the\n"
    "                       licences of the program and of the open-source code in it\n"
    "\n"
    "Options of run\n"
    "  --for <time>         How long to run; 30d unless given\n"
    "  --every <time>       How often to print; once at the start and once at the end unless\n"
    "                       given. The state is printed after the first step at or past each\n"
    "                       such instant (nothing is interpolated), and at the end\n"
    "  --step <time>        The length of a step; the scenario's own unless given. One too\n"
    "                       long for the system is halved until it is short enough (said\n"
    "                       on the error output)\n"
    "  --model <law>        relativity (the default) or newton\n"
    "  --effects <list>     What the motion takes into account beyond point masses: all\n"
    "                       (the default: those this build has), none, or names separated\n"
    "                       by commas, of those that --version lists (figures: the shapes\n"
    "                       of the Earth and the Sun)\n"
    "  --format <how>       csv (the default) or json (one object a line)\n"
    "  --simd <name>        The implementation of the inner loops: one of those that\n"
    "                       --version lists\n"
    "\n"
    "A time is a number and a unit: s, min, h, d or yr (of 365.25 days); seconds without one.\n"
    "\n"
    "  --version            The version, the implementations of the inner loops, and the\n"
    "                       effects beyond point masses this build has\n"
    "  --help               Show this text\n"
    "\n"
    "What is printed is in SI units, in the scenario's coordinates. A run that had to stop\n"
    "early (two bodies met, or the step is too long for the system) says why on the error\n"
    "output and ends with status 3.\n";

struct RunOptions {
    std::string key;
    std::string file;
    double duration = 30.0 * stf::constants::day;
    std::optional<double> every;
    std::optional<double> step;
    stf::GravityModel model = stf::GravityModel::relativistic;
    stf::Effects effects = stf::Effects::all_built();
    bool json = false;
    std::string simd;
};

// "all", "none", or the keys of effects separated by commas.
std::expected<stf::Effects, std::string> parse_effects(std::string_view text) {
    if (text == "all") {
        return stf::Effects::all_built();
    }
    stf::Effects effects;
    if (text == "none") {
        return effects;
    }
    while (!text.empty()) {
        const std::size_t comma = text.find(',');
        const std::string_view key = text.substr(0, comma);
        const auto effect = stf::find_effect(key);
        if (!effect) {
            return std::unexpected(
                std::format("--effects: there is no effect called '{}' (stf --version lists them)", key));
        }
        if (!stf::built(*effect)) {
            return std::unexpected(
                std::format("--effects: this build does not have '{}' (stf --version lists those it has)", key));
        }
        effects.set(*effect, true);
        text = comma == std::string_view::npos ? std::string_view() : text.substr(comma + 1);
    }
    return effects;
}

// The effects that act in a simulation, for the summary: "figures", or "none".
std::string acting_effects(const stf::Simulation& simulation) {
    std::string keys;
    for (const stf::EffectInfo& info : stf::effect_catalogue()) {
        if (simulation.acting(info.effect)) {
            keys += std::format("{}{}", keys.empty() ? "" : ", ", info.key);
        }
    }
    return keys.empty() ? std::string("none") : keys;
}

// A time such as "30d", "0.5h" or "86400": in seconds.
std::optional<double> parse_time(std::string_view text) {
    double number = 0.0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc()) {
        return std::nullopt;
    }
    const std::string_view unit(end, static_cast<std::size_t>(text.data() + text.size() - end));
    double seconds = 0.0;
    if (unit.empty() || unit == "s") {
        seconds = number;
    } else if (unit == "min") {
        seconds = number * 60.0;
    } else if (unit == "h") {
        seconds = number * 3600.0;
    } else if (unit == "d") {
        seconds = number * stf::constants::day;
    } else if (unit == "yr") {
        seconds = number * stf::constants::julian_year;
    } else {
        return std::nullopt;
    }
    // Checked in seconds: "1e305yr" is a number, but more seconds than a double holds.
    return std::isfinite(seconds) ? std::optional(seconds) : std::nullopt;
}

int usage_error(std::string_view message) {
    std::println(stderr, "error: {}", message);
    std::println(stderr, "(stf --help shows what there is)");
    return 2;
}

// A text as JSON writes it.
std::string json_string(std::string_view text) {
    std::string result = "\"";
    for (const char character : text) {
        switch (character) {
        case '"':
            result += "\\\"";
            break;
        case '\\':
            result += "\\\\";
            break;
        default:
            if (static_cast<unsigned char>(character) < 0x20) {
                result += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(character)));
            } else {
                result += character;
            }
        }
    }
    result += '"';
    return result;
}

// A field of a CSV table: quoted if it has anything in it that would end it.
std::string csv_field(std::string_view text) {
    if (text.find_first_of(",\"\n\r") == std::string_view::npos) {
        return std::string(text);
    }
    std::string result = "\"";
    for (const char character : text) {
        result += character;
        if (character == '"') {
            result += '"';
        }
    }
    result += '"';
    return result;
}

int list_scenarios() {
    std::string_view group;
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        if (info.group != group) {
            group = info.group;
            std::println("{}", group);
        }
        std::println("  {:<18} {}", info.key, info.name);
    }
    return 0;
}

int print_version() {
    std::println("stf {}", stf::version());
    std::string sets;
    for (const stf::kernels::KernelSet& set : stf::kernels::available()) {
        sets += std::format("{}{}{}", sets.empty() ? "" : ", ", set.name,
                            set.name == stf::kernels::active().name ? " (in use)" : "");
    }
    std::println("inner loops: {}", sets);
    std::string effects;
    for (const stf::EffectInfo& info : stf::effect_catalogue()) {
        if (info.built) {
            effects += std::format("{}{} ({})", effects.empty() ? "" : ", ", info.key, info.name);
        }
    }
    std::println("effects beyond point masses: {}", effects.empty() ? std::string("none") : effects);
    std::println("Copyright (c) 2026 Jaydeep Saravaiya. Mozilla Public License 2.0: https://mozilla.org/MPL/2.0/");
    std::println("Written with Claude, an AI model by Anthropic. Credits and licences: stf credits");
    return 0;
}

int print_scenario(std::string_view key) {
    const auto scenario = stf::make_scenario(key);
    if (!scenario) {
        std::println(stderr, "error: {}", scenario.error());
        return 1;
    }
    std::print("{}", stf::format_scenario(*scenario));
    return 0;
}

void print_state(const stf::Simulation& simulation, bool json) {
    const stf::State& state = simulation.state();
    const std::span<const stf::BodyInfo> bodies = simulation.bodies();
    if (json) {
        std::string line =
            std::format("{{\"time\":{},\"julian_date\":{},\"bodies\":[", simulation.time(), simulation.julian_date());
        for (std::size_t body = 0; body < bodies.size(); ++body) {
            const stf::Vec3 r = state.position[body];
            const stf::Vec3 v = state.velocity[body];
            line +=
                std::format("{}{{\"key\":{},\"position\":[{},{},{}],\"velocity\":[{},{},{}]}}", body == 0 ? "" : ",",
                            json_string(bodies[body].key), r.x(), r.y(), r.z(), v.x(), v.y(), v.z());
        }
        std::println("{}]}}", line);
        return;
    }
    for (std::size_t body = 0; body < bodies.size(); ++body) {
        const stf::Vec3 r = state.position[body];
        const stf::Vec3 v = state.velocity[body];
        std::println("{},{},{},{},{},{},{},{},{}", simulation.time(), simulation.julian_date(),
                     csv_field(bodies[body].key), r.x(), r.y(), r.z(), v.x(), v.y(), v.z());
    }
}

int run(const RunOptions& options) {
    if (!options.simd.empty() && !stf::kernels::set_active(options.simd)) {
        return usage_error(
            std::format("this build has no inner loops called '{}' (stf --version lists them)", options.simd));
    }
    auto scenario = options.file.empty() ? stf::make_scenario(options.key)
                                         : stf::read_scenario_file(std::filesystem::path(options.file));
    if (!scenario) {
        std::println(stderr, "error: {}", scenario.error());
        return 1;
    }
    stf::Simulation simulation(
        std::move(*scenario), {.model = options.model, .effects = options.effects, .step = options.step.value_or(0.0)});

    if (!options.json) {
        std::println("time_s,julian_date_tdb,body,x_m,y_m,z_m,vx_m_per_s,vy_m_per_s,vz_m_per_s");
    }
    print_state(simulation, options.json);

    // A step ends where it ends: the state is printed after the first one at or past each
    // instant asked for. (Rounding: a step that ends a billionth of itself short of an
    // instant has reached it; of the run, if the step asked for is longer than that.)
    const double slack = 1.0e-9 * std::min(simulation.step_size(), options.duration);
    const double every = options.every.value_or(options.duration);
    double next = every;
    double printed_at = simulation.time();
    bool stopped = false;
    while (simulation.time() < options.duration - slack) {
        if (!simulation.step(1).converged) {
            stopped = true;
            break;
        }
        if (simulation.time() >= next - slack) {
            print_state(simulation, options.json);
            printed_at = simulation.time();
            // The next instant after this one. (Not by adding `every` until past it: for an
            // `every` far shorter than a step that would take for ever, or, below the
            // rounding of the time, never end.)
            next = std::max(next, every * (std::floor((simulation.time() + slack) / every) + 1.0));
        }
    }
    // The end of the run, or where it stopped early, is printed too, if it was not already.
    if (simulation.time() != printed_at) {
        print_state(simulation, options.json);
    }
    std::fflush(stdout);

    const stf::Diagnostics diagnostics = simulation.diagnostics();
    std::println(stderr,
                 "{} step{}, {} simulated ({} law, effects: {}, inner loops: {}); the energy changed by {:.1e} of "
                 "its size",
                 simulation.steps_taken(), simulation.steps_taken() == 1 ? "" : "s",
                 stf::format_duration(simulation.time()),
                 options.model == stf::GravityModel::relativistic ? "relativity's" : "Newton's",
                 acting_effects(simulation), stf::kernels::active().name, diagnostics.energy_error);
    // A step too long for the system is halved by the engine (see Simulation::next_step_size):
    // said, since the step asked for would otherwise seem to change nothing.
    if (simulation.steps_taken() > 0 && simulation.last_step_size() != simulation.step_size()) {
        std::println(stderr, "the steps were shortened: {} is too long for this system as it was (the last was {})",
                     stf::format_duration(simulation.step_size()), stf::format_duration(simulation.last_step_size()));
    }
    if (stopped) {
        if (const auto& impact = simulation.impact()) {
            std::println(stderr, "stopped: {} and {} have met, {} after the start",
                         simulation.bodies()[impact->first].name, simulation.bodies()[impact->second].name,
                         stf::format_duration(impact->time));
        } else {
            std::println(stderr, "stopped: a step could not be taken; it is too long for this system (see --step), "
                                 "or two bodies are at the same place");
        }
        return 3;
    }
    return 0;
}

std::expected<RunOptions, std::string> parse_run(std::span<const std::string_view> arguments) {
    RunOptions options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string_view argument = arguments[i];
        const auto value = [&]() -> std::optional<std::string_view> {
            if (i + 1 < arguments.size()) {
                return arguments[++i];
            }
            return std::nullopt;
        };
        const auto time = [&](std::optional<std::string_view> text,
                              bool more_than_zero) -> std::expected<double, std::string> {
            if (!text) {
                return std::unexpected(std::format("{} needs a time, like 30d or 3600", argument));
            }
            const std::optional<double> seconds = parse_time(*text);
            if (!seconds || *seconds < 0.0 || (more_than_zero && *seconds == 0.0)) {
                return std::unexpected(std::format("{} needs a time, like 30d or 3600; got '{}'", argument, *text));
            }
            return *seconds;
        };
        if (argument == "--file") {
            const auto path = value();
            if (!path) {
                return std::unexpected("--file needs the path of a scenario file");
            }
            options.file = *path;
        } else if (argument == "--for") {
            const auto seconds = time(value(), false);
            if (!seconds) {
                return std::unexpected(seconds.error());
            }
            options.duration = *seconds;
        } else if (argument == "--every") {
            const auto seconds = time(value(), true);
            if (!seconds) {
                return std::unexpected(seconds.error());
            }
            options.every = *seconds;
        } else if (argument == "--step") {
            const auto seconds = time(value(), true);
            if (!seconds) {
                return std::unexpected(seconds.error());
            }
            options.step = *seconds;
        } else if (argument == "--model") {
            const auto law = value();
            if (law == "relativity") {
                options.model = stf::GravityModel::relativistic;
            } else if (law == "newton") {
                options.model = stf::GravityModel::newtonian;
            } else {
                return std::unexpected(std::format("--model needs relativity or newton; got '{}'", law.value_or("")));
            }
        } else if (argument == "--effects") {
            const auto list = value();
            if (!list) {
                return std::unexpected("--effects needs all, none or the names of effects");
            }
            auto effects = parse_effects(*list);
            if (!effects) {
                return std::unexpected(effects.error());
            }
            options.effects = *effects;
        } else if (argument == "--format") {
            const auto how = value();
            if (how == "csv" || how == "json") {
                options.json = how == "json";
            } else {
                return std::unexpected(std::format("--format needs csv or json; got '{}'", how.value_or("")));
            }
        } else if (argument == "--simd") {
            const auto name = value();
            if (!name) {
                return std::unexpected("--simd needs a name (see stf --version)");
            }
            options.simd = *name;
        } else if (argument.starts_with("-")) {
            return std::unexpected(std::format("unknown option '{}'", argument));
        } else if (options.key.empty()) {
            options.key = argument;
        } else {
            return std::unexpected(
                std::format("one scenario at a time: '{}' and '{}' were given", options.key, argument));
        }
    }
    if (options.key.empty() == options.file.empty()) {
        return std::unexpected(options.key.empty() ? "run needs a scenario: its key, or --file and a path"
                                                   : "run takes a built-in scenario or a file, not both");
    }
    return options;
}

int run_command(int argc, char** argv) {
    std::vector<std::string_view> arguments;
    for (int i = 1; i < argc; ++i) {
        arguments.emplace_back(argv[i]);
    }
    if (arguments.empty()) {
        return usage_error("no command was given");
    }
    const std::string_view command = arguments.front();
    const std::span<const std::string_view> rest = std::span(arguments).subspan(1);
    if (command == "--help" || command == "-h" || command == "help") {
        std::print("{}", usage_text);
        return 0;
    }
    if (command == "--version") {
        return print_version();
    }
    if (command == "credits" || command == "--credits") {
        if (!rest.empty()) {
            return usage_error(std::format("credits takes nothing more; got '{}'", rest.front()));
        }
        std::print("{}", stf::credits_document());
        return 0;
    }
    if (command == "list") {
        if (!rest.empty()) {
            return usage_error(std::format("list takes nothing more; got '{}'", rest.front()));
        }
        return list_scenarios();
    }
    if (command == "scenario") {
        if (rest.size() != 1) {
            return usage_error("scenario needs the key of one built-in scenario (see stf list)");
        }
        return print_scenario(rest.front());
    }
#if defined(STF_HAS_AUTOMATION)
    if (command == "serve") {
        return stf::cli::serve(rest);
    }
#endif
    if (command == "run") {
        const auto options = parse_run(rest);
        if (!options) {
            return usage_error(options.error());
        }
        return run(*options);
    }
    return usage_error(std::format("unknown command '{}'", command));
}

} // namespace

int main(int argc, char** argv) {
    // What cannot be done at all (no memory left for a system that large, say) ends the
    // program with its reason, as a usage error does.
    try {
        return run_command(argc, argv);
    } catch (const std::exception& error) {
        std::println(stderr, "error: {}", error.what());
        return 1;
    }
}
