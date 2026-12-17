// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands about scenarios: list, load, write out, keep, start again.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <expected>
#include <filesystem>
#include <format>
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

Json scenarios_list(Host& host, const Json&) {
    Json built_in = Json::array();
    for (const ScenarioInfo& info : scenario_catalogue()) {
        built_in.push_back(
            {{"key", info.key}, {"name", info.name}, {"group", info.group}, {"description", info.description}});
    }
    Json kept = Json::array();
    if (!host.scenario_directory.empty()) {
        for (const view::KeptScenario& one : view::kept_scenarios(host.scenario_directory)) {
            Json entry = {{"key", one.key},
                          {"name", one.name},
                          {"description", one.description},
                          {"file", one.file.generic_string()}};
            if (!one.error.empty()) {
                entry["error"] = one.error;
            }
            kept.push_back(std::move(entry));
        }
    }
    return {
        {"built_in", std::move(built_in)},
        {"kept", std::move(kept)},
        {"kept_in", host.scenario_directory.empty() ? Json(nullptr) : Json(host.scenario_directory.generic_string())}};
}

Json scenario_load(Host& host, const Json& arguments) {
    const int given = static_cast<int>(arguments.contains("key")) + static_cast<int>(arguments.contains("file")) +
                      static_cast<int>(arguments.contains("text"));
    if (given != 1) {
        refuse("a scenario is given in one way: by its key, as a file, or as text");
    }
    std::expected<Scenario, std::string> scenario = std::unexpected(std::string());
    if (const auto key = arguments.find("key"); key != arguments.end()) {
        scenario = make_scenario(key->get<std::string_view>());
        // One of the user's own, kept under that name.
        // (A key is a name and no path: one with a way out of the directory in it names nothing.)
        const std::filesystem::path name(key->get<std::string>() + std::string(scenario_file_ending));
        if (!scenario && !host.scenario_directory.empty() && name == name.filename()) {
            const std::filesystem::path kept = host.scenario_directory / name;
            std::error_code error;
            if (std::filesystem::is_regular_file(kept, error)) {
                scenario = read_scenario_file(kept);
            }
        }
    } else if (const auto file = arguments.find("file"); file != arguments.end()) {
        scenario = read_scenario_file(std::filesystem::path(file->get<std::string>()));
    } else {
        scenario = parse_scenario(arguments["text"].get<std::string_view>());
    }
    if (!scenario) {
        refuse(scenario.error());
    }
    host.session->load(std::move(*scenario));
    return outcome_of(*host.session);
}

Json scenario_text(Host& host, const Json&) {
    return {{"text", format_scenario(as_it_is(host.session->simulation()))}};
}

Json scenario_save(Host& host, const Json& arguments) {
    const std::filesystem::path file(arguments["file"].get<std::string>());
    may_write(file, scenario_file_ending, "a scenario", arguments);
    const auto written = write_scenario_file(as_it_is(host.session->simulation()), file);
    if (!written) {
        refuse(written.error());
    }
    return {{"file", file.generic_string()}};
}

Json scenario_keep(Host& host, const Json& arguments) {
    if (host.scenario_directory.empty()) {
        refuse("there is nowhere to keep scenarios: this program was given no directory for them");
    }
    const std::string name = arguments["name"].get<std::string>();
    one_line(name, "the name");
    const std::filesystem::path file = view::kept_file(name, host.scenario_directory);
    std::error_code error;
    if (std::filesystem::exists(file, error) && !arguments.value("replace", false)) {
        refuse(std::format(
            "a scenario is kept under that name already ({}); say \"replace\": true to put this one in its place",
            file.string()));
    }
    const auto kept = view::keep(*host.session, name, host.scenario_directory);
    if (!kept) {
        refuse(kept.error());
    }
    return {{"file", kept->generic_string()}, {"key", kept->stem().string()}};
}

Json scenario_restart(Host& host, const Json&) {
    host.session->restart();
    return outcome_of(*host.session);
}

Json scenario_revert(Host& host, const Json&) {
    if (!host.session->changed()) {
        refuse("the system has not been changed since it was loaded: there is nothing to go back to");
    }
    host.session->revert();
    return outcome_of(*host.session);
}

} // namespace stf::control::detail
