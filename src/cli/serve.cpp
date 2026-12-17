// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf serve: a session driven by another program.
//
// Messages come in on the standard input, one a line, and the answers go out on the standard
// output, one a line: JSON-RPC 2.0, and the Model Context Protocol on top of it (its "stdio"
// transport), so that a language model's client can start this program and use it as it
// is. Nothing else is written to the standard output; what there is to say to a person goes
// to the error output. The program ends when the input does.
//
// There is no window and no clock here: time moves when a command moves it.

#include <Eigen/Core>

#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "serve.hpp"

import stf.control;
import stf.engine;
import stf.view;

namespace stf::cli {

namespace {

int asked_wrongly(std::string_view message) {
    std::println(stderr, "error: {}", message);
    std::println(stderr, "(stf --help shows what there is)");
    return 2;
}

} // namespace

int serve(std::span<const std::string_view> arguments) {
    std::string key;
    std::string file;
    std::filesystem::path scenarios = view::user_directory();
    if (!scenarios.empty()) {
        scenarios /= "scenarios";
    }
    std::string simd;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string_view argument = arguments[i];
        const auto value = [&]() -> std::optional<std::string_view> {
            if (i + 1 < arguments.size()) {
                return arguments[++i];
            }
            return std::nullopt;
        };
        if (argument == "--file") {
            const auto path = value();
            if (!path) {
                return asked_wrongly("--file needs the path of a scenario file");
            }
            file = *path;
        } else if (argument == "--scenarios-dir") {
            const auto path = value();
            if (!path) {
                return asked_wrongly("--scenarios-dir needs a directory");
            }
            scenarios = *path;
        } else if (argument == "--simd") {
            const auto name = value();
            if (!name) {
                return asked_wrongly("--simd needs a name (see stf --version)");
            }
            simd = *name;
        } else if (argument.starts_with("--")) {
            return asked_wrongly(std::format("unknown option '{}'", argument));
        } else if (!key.empty()) {
            return asked_wrongly(std::format("serve takes one scenario; got '{}' and '{}'", key, argument));
        } else {
            key = argument;
        }
    }
    if (!key.empty() && !file.empty()) {
        return asked_wrongly("serve takes a built-in scenario or a file, not both");
    }
    if (!simd.empty() && !kernels::set_active(simd)) {
        return asked_wrongly(std::format("this build has no inner loops called '{}' (stf --version lists them)", simd));
    }
    std::expected<Scenario, std::string> scenario =
        file.empty() ? make_scenario(key.empty() ? std::string_view("sun-earth-moon") : std::string_view(key))
                     : read_scenario_file(std::filesystem::path(file));
    if (!scenario) {
        std::println(stderr, "error: {}", scenario.error());
        return 1;
    }

    view::Session session(std::move(*scenario));
    session.pacer().set_paused(true); // nothing moves time here but simulation_step
    control::Host host;
    host.session = &session;
    host.scenario_directory = scenarios;
    view::Guide guide; // its scenes are views of the session: it takes no window to go through them
    host.guide = &guide;
    control::Server server(host);
    std::println(stderr,
                 "stf {}: serving {} on the standard input and output (JSON-RPC 2.0; MCP {} and earlier); ends when "
                 "the input does",
                 version(), session.simulation().scenario().name, control::mcp_revisions().front());
    control::serve_lines(server, std::cin, std::cout);
    return 0;
}

} // namespace stf::cli
