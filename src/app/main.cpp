// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// spacetime_fabric: the application. Its parts are in the module stf.app.

#include <cstdio>
#include <print>
#include <string_view>
#include <utility>

import stf.app;
import stf.core;
import stf.kernels;

int main(int argc, char** argv) {
    using namespace stf::app;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            std::print("{}", usage());
            return 0;
        }
        if (argument == "--version") {
            std::println("spacetime_fabric {}", stf::version());
            std::println(
                "Copyright (c) 2026 Jaydeep Saravaiya. Mozilla Public License 2.0: https://mozilla.org/MPL/2.0/");
            std::println("Written with Claude, an AI model by Anthropic. Credits and licences: --credits");
            return 0;
        }
        if (argument == "--credits") {
            std::print("{}", stf::credits_document());
            return 0;
        }
    }

    const auto options = parse_arguments(argc, argv);
    if (!options) {
        std::println(stderr, "error: {}\n", options.error());
        std::print(stderr, "{}", usage());
        return 2;
    }
    if (options->list_gpu) {
        return list_gpus(*options);
    }
    if (options->list_scenarios) {
        return list_scenarios(*options);
    }
    if (options->list_simd) {
        return list_simd();
    }
    if (options->list_fonts) {
        return list_fonts();
    }
    if (options->clear_shader_cache) {
        return clear_shader_cache(*options);
    }

    RunPreferences preferences = start_preferences(*options);
    stf::kernels::set_active(preferences.in_use.kernels);
    auto session = make_session(*options);
    if (!session) {
        std::println(stderr, "error: {}", session.error());
        return 2;
    }
    return run(*options, *session, std::move(preferences));
}
