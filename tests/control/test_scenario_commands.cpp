// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands about scenarios.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "commands_support.hpp"
#include "support.hpp"

import stf.control;
import stf.engine;
import stf.gfx;
import stf.view;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::control::Failure;
using stf::testing::Driven;
using stf::testing::Json;
using stf::testing::Scratch;
using stf::testing::vector;
using namespace stf::testing::commands;

TEST_CASE("the scenarios are listed, the built-in ones and one's own", "[control][commands]") {
    Driven driven;
    Json list = driven.call("scenarios_list");
    const std::span<const stf::ScenarioInfo> catalogue = stf::scenario_catalogue();
    REQUIRE(list.at("built_in").size() == catalogue.size());
    for (std::size_t i = 0; i < catalogue.size(); ++i) {
        CHECK(list["built_in"][i].at("key").get<std::string>() == catalogue[i].key);
        CHECK(list["built_in"][i].at("name").get<std::string>() == catalogue[i].name);
        CHECK(list["built_in"][i].at("group").get<std::string>() == catalogue[i].group);
        CHECK(list["built_in"][i].at("description").get<std::string>() == catalogue[i].description);
    }
    // Nowhere to keep any: none kept, and nothing can be.
    CHECK(list.at("kept").empty());
    CHECK(list.at("kept_in").is_null());
    const Failure nowhere = driven.fails("scenario_keep", {{"name", "Mine"}});
    CHECK(nowhere.kind == Failure::Kind::refused);
    CHECK_THAT(nowhere.message, ContainsSubstring("nowhere to keep scenarios"));

    const Scratch scratch("kept");
    driven.host.scenario_directory = scratch.path;
    CHECK(driven.call("scenarios_list").at("kept").empty());
    // A name is one line, as a scenario file holds it: nothing is kept under another.
    for (const std::string_view name : {"", "two\nlines", "a # b", " before", "after "}) {
        const Failure not_a_name = driven.fails("scenario_keep", {{"name", name}});
        CHECK(not_a_name.kind == Failure::Kind::refused);
        CHECK_THAT(not_a_name.message, ContainsSubstring("the name "));
    }
    CHECK(std::filesystem::is_empty(scratch.path));
    driven.call("simulation_step", {{"steps", 3}});
    const Json kept = driven.call("scenario_keep", {{"name", "My Moon, later"}});
    CHECK(kept.at("key") == "my-moon-later");
    const std::filesystem::path file = kept.at("file").get<std::string>();
    CHECK(file == stf::view::kept_file("My Moon, later", scratch.path));
    REQUIRE(std::filesystem::is_regular_file(file));
    list = driven.call("scenarios_list");
    REQUIRE(list.at("kept").size() == 1);
    CHECK(list["kept"][0].at("name") == "My Moon, later");
    CHECK(list["kept"][0].at("file") == file.generic_string());
    CHECK(list.at("kept_in") == scratch.path.generic_string());
    // A second of that name is refused unless it is to take the first one's place.
    const Failure taken = driven.fails("scenario_keep", {{"name", "My Moon, later"}});
    CHECK(taken.kind == Failure::Kind::refused);
    CHECK_THAT(taken.message, ContainsSubstring("kept under that name already"));
    driven.call("scenario_keep", {{"name", "My Moon, later"}, {"replace", true}});
    CHECK(driven.call("scenarios_list").at("kept").size() == 1);

    // What was kept is the system as it was then, and loads by its name.
    const stf::State then = driven.session.simulation().state();
    driven.call("simulation_step", {{"steps", 5}});
    const Json loaded = driven.call("scenario_load", {{"key", "my-moon-later"}});
    CHECK(loaded.at("name") == "My Moon, later");
    CHECK(same(driven.session.simulation().state(), then));

    // A file among them that is no scenario is listed too, with what is wrong with it.
    const std::filesystem::path broken = scratch.path / "broken.stf";
    std::ofstream(broken) << "this is no scenario\n";
    list = driven.call("scenarios_list");
    REQUIRE(list.at("kept").size() == 2);
    for (const Json& one : list["kept"]) {
        if (one.at("file") == file.generic_string()) {
            CHECK_FALSE(one.contains("error"));
        } else {
            CHECK(one.at("file") == broken.generic_string());
            REQUIRE(one.contains("error"));
            CHECK_FALSE(one.at("error").get<std::string>().empty());
        }
    }
}

TEST_CASE("a scenario is loaded by its key, from a file, or from text", "[control][commands]") {
    Driven driven;
    driven.session.settings().fabric.form = stf::view::FabricForm::shells;
    const Json loaded = driven.call("scenario_load", {{"key", "sun-earth-moon"}});
    CHECK(loaded.at("scenario") == "sun-earth-moon");
    CHECK(loaded.at("changed") == false);
    CHECK(loaded.at("time") == 0.0);
    CHECK(loaded.at("bodies") == Json::array({"sun", "earth", "moon"}));
    CHECK(driven.session.simulation().body_count() == 3);
    // The view is the scenario's own again.
    CHECK(driven.session.settings().fabric.form ==
          stf::view::default_settings(*stf::make_scenario("sun-earth-moon")).fabric.form);

    CHECK(driven.call("scenario_load", {{"text", two_rocks}}).at("bodies") == Json::array({"a", "b"}));
    CHECK(driven.session.simulation().scenario().name == "Two rocks");

    const Scratch scratch("load");
    const std::filesystem::path file = scratch.path / "rocks.stf";
    std::ofstream(file) << two_rocks;
    driven.call("scenario_load", {{"key", "earth-moon"}});
    CHECK(driven.call("scenario_load", {{"file", file.string()}}).at("name") == "Two rocks");

    // What cannot be loaded leaves what is there.
    const auto refused = [&](const Json& arguments, std::string_view why) {
        const Failure failure = driven.fails("scenario_load", arguments);
        CHECK(failure.kind == Failure::Kind::refused);
        CHECK_THAT(failure.message, ContainsSubstring(std::string(why)));
        CHECK(driven.session.simulation().scenario().name == "Two rocks");
    };
    refused({{"key", "nowhere"}}, "nowhere");
    // A key is a name: it is looked for among the scenarios kept, and nowhere else.
    const std::filesystem::path kept_in = scratch.path / "kept";
    std::filesystem::create_directories(kept_in);
    driven.host.scenario_directory = kept_in;
    refused({{"key", "../rocks"}}, "../rocks"); // (the file is there: scratch/rocks.stf)
    refused({{"key", (scratch.path / "rocks").string()}}, "rocks");
    std::filesystem::copy_file(file, kept_in / "pebbles.stf");
    // A file kept under the key of a built-in scenario does not stand in for it.
    std::filesystem::copy_file(file, kept_in / "earth-moon.stf");
    CHECK(driven.call("scenario_load", {{"key", "earth-moon"}}).at("name") == stf::make_scenario("earth-moon")->name);
    CHECK(driven.call("scenario_load", {{"key", "pebbles"}}).at("name") == "Two rocks");
    driven.host.scenario_directory.clear();
    refused({{"key", "pebbles"}}, "pebbles");
    refused({{"file", (scratch.path / "missing.stf").string()}}, "missing.stf");
    refused({{"text", "name = Nothing in it\n"}}, "bod");
    refused(Json::object(), "one way");
    refused({{"key", "earth-moon"}, {"text", two_rocks}}, "one way");
}

TEST_CASE("the system is written out by command and comes back from what was written", "[control][commands]") {
    Driven driven("alpha-centauri");
    driven.call("simulation_step", {{"steps", 6}});
    const stf::Simulation& simulation = driven.session.simulation();
    const std::string expected =
        stf::format_scenario(stf::continued(simulation.scenario(), simulation.state(), simulation.time()));
    CHECK(driven.call("scenario_text").at("text") == expected);
    // A file is known by its own name, not as the built-in scenario it was saved from.
    const auto as_saved = [](std::string text) {
        const std::string built_in = "\nscenario = alpha-centauri\n";
        const auto at = text.find(built_in);
        REQUIRE(at != std::string::npos);
        return text.replace(at, built_in.size(), "\nscenario = centauri\n");
    };

    const Scratch scratch("save");
    const std::filesystem::path file = scratch.path / "deep" / "centauri.stf";
    CHECK(driven.call("scenario_save", {{"file", file.string()}}) == Json({{"file", file.generic_string()}}));
    const auto read = stf::read_scenario_file(file);
    REQUIRE(read.has_value());
    CHECK(stf::format_scenario(*read) == as_saved(expected));
    const stf::State then = simulation.state();

    // Restarted, the scenario is at its beginning; loaded from the text, where it was written.
    const Json restarted = driven.call("scenario_restart");
    CHECK(restarted.at("time") == 0.0);
    CHECK(same(driven.session.simulation().state(), stf::make_scenario("alpha-centauri")->state));
    driven.call("scenario_load", {{"text", expected}});
    CHECK(same(driven.session.simulation().state(), then));

    CHECK(driven.fails("scenario_save").kind == Failure::Kind::bad_arguments);
    // A scenario is only ever written to a scenario file, and over a file that is there only
    // when told to.
    for (const std::string_view name : {"profile.sh", "centauri", ".stf", "centauri.stf.command"}) {
        const Failure not_ours = driven.fails("scenario_save", {{"file", (scratch.path / name).string()}});
        CHECK(not_ours.kind == Failure::Kind::refused);
        CHECK(not_ours.message == std::format("a scenario is written to a file whose name ends in .stf; got '{}'",
                                              (scratch.path / name).string()));
        CHECK_FALSE(std::filesystem::exists(scratch.path / name));
    }
    // Nor to a name that the system would end early: "x.sh<NUL>.stf" would be written as x.sh.
    for (const std::string_view tail : {std::string_view("evil.sh\0.stf", 12), std::string_view("two\nlines.stf")}) {
        const std::string name = (scratch.path / std::string(tail)).string();
        const Failure control = driven.fails("scenario_save", {{"file", name}});
        CHECK(control.kind == Failure::Kind::refused);
        CHECK_THAT(control.message, ContainsSubstring("a file's name has no control characters in it"));
        CHECK(driven.fails("scenario_load", {{"file", name}}).kind == Failure::Kind::refused);
    }
    CHECK_FALSE(std::filesystem::exists(scratch.path / "evil.sh"));
    // And only an ordinary file is read: a directory (as a pipe would be) is not.
    const Failure not_a_file = driven.fails("scenario_load", {{"file", scratch.path.string()}});
    CHECK(not_a_file.kind == Failure::Kind::refused);
    CHECK_THAT(not_a_file.message, ContainsSubstring("is not a file that can be read as a scenario"));
    driven.call("simulation_step", {{"steps", 2}});
    const Failure over = driven.fails("scenario_save", {{"file", file.string()}});
    CHECK(over.kind == Failure::Kind::refused);
    CHECK(over.message ==
          std::format("there is a file '{}' already; say \"replace\": true to write over it", file.string()));
    CHECK(stf::format_scenario(*stf::read_scenario_file(file)) == as_saved(expected));
    driven.call("scenario_save", {{"file", file.string()}, {"replace", true}});
    CHECK(stf::format_scenario(*stf::read_scenario_file(file)) ==
          as_saved(driven.call("scenario_text").at("text").get<std::string>()));
    CHECK(stf::format_scenario(*stf::read_scenario_file(file)) != as_saved(expected));
    const Failure nowhere = driven.fails("scenario_save", {{"file", (file / "under-a-file.stf").string()}});
    CHECK(nowhere.kind == Failure::Kind::refused);
}
