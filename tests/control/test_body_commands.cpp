// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands that change the bodies, and what a body would do.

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

TEST_CASE("a body is given another place, motion or mass by command", "[control][commands]") {
    Driven driven;
    driven.call("simulation_step", {{"steps", 4}});
    const stf::State before = driven.session.simulation().state();
    const double date = driven.session.simulation().julian_date();
    CHECK(driven.session.simulation().time() == 4.0 * driven.session.simulation().step_size());

    // By key, in the coordinates of the simulation.
    Json outcome = driven.call(
        "body_set", {{"body", "moon"}, {"position", {1.0e8, 2.0e8, 3.0e7}}, {"velocity", {100.0, -200.0, 5.0}}});
    CHECK(outcome.at("changed") == true);
    // The moment of the change is the epoch of the system from then on; the date goes on.
    CHECK(outcome.at("time") == 0.0);
    CHECK(outcome.at("julian_date") == date);
    CHECK(driven.session.simulation().julian_date() == date);
    CHECK(driven.session.simulation().state().position[1] == Vec3(1.0e8, 2.0e8, 3.0e7));
    CHECK(driven.session.simulation().state().velocity[1] == Vec3(100.0, -200.0, 5.0));
    CHECK(driven.session.simulation().state().position[0] == before.position[0]);
    CHECK(driven.session.changed());

    // By number, counted from another body; what is not given stays.
    driven.call("body_set", {{"body", 1}, {"position", {4.0e8, 0.0, 0.0}}, {"relative_to", "earth"}});
    CHECK(driven.session.simulation().state().position[1] == before.position[0] + Vec3(4.0e8, 0.0, 0.0));
    CHECK(driven.session.simulation().state().velocity[1] == Vec3(100.0, -200.0, 5.0));
    driven.call("body_set", {{"body", 1}, {"velocity", {0.0, 1000.0, 0.0}}, {"relative_to", 0}});
    CHECK(driven.session.simulation().state().velocity[1] == before.velocity[0] + Vec3(0.0, 1000.0, 0.0));

    const double heavier = 3.0 * driven.session.simulation().gm()[1];
    driven.call("body_set", {{"body", "moon"}, {"gm", heavier}});
    CHECK(driven.session.simulation().gm()[1] == heavier);

    // Undone: the scenario as it was loaded, from its start.
    outcome = driven.call("scenario_revert");
    CHECK(outcome.at("changed") == false);
    CHECK(outcome.at("time") == 0.0);
    CHECK(same(driven.session.simulation().state(), stf::make_scenario("earth-moon")->state));
    CHECK(driven.fails("scenario_revert").kind == Failure::Kind::refused);

    // What is refused.
    const auto refused = [&](const Json& arguments, std::string_view why) {
        const Failure failure = driven.fails("body_set", arguments);
        CHECK(failure.kind == Failure::Kind::refused);
        CHECK(failure.message == why);
        CHECK_FALSE(driven.session.changed());
    };
    refused({{"body", "mars"}, {"gm", 1.0}}, "there is no body with the key \"mars\": the bodies are earth, moon");
    refused({{"body", 2}, {"gm", 1.0}}, "there is no body 2: there are 2, numbered from 0");
    refused({{"body", -1}, {"gm", 1.0}}, "there is no body -1: there are 2, numbered from 0");
    refused({{"body", 0}}, "nothing to set was given: position, velocity or gm");
    refused({{"body", 0}, {"position", {0.0, 0.0, 0.0}}, {"relative_to", "venus"}},
            "there is no body with the key \"venus\": the bodies are earth, moon");
    CHECK(driven.fails("body_set", {{"body", 0}, {"gm", -1.0}}).kind == Failure::Kind::bad_arguments);
}

TEST_CASE("what if: a body's speed, distance or mass changed by command is the session's change",
          "[control][commands]") {
    Driven driven("sun-earth-moon");
    Driven twin("sun-earth-moon");
    driven.call("simulation_step", {{"steps", 2}});
    twin.call("simulation_step", {{"steps", 2}});

    Json outcome = driven.call("body_change", {{"body", "moon"}, {"speed", 1.5}});
    REQUIRE(stf::view::apply(twin.session, {.body = 2, .around = 1, .speed = 1.5})); // around what it orbits: the Earth
    CHECK(outcome.at("around") == "earth");
    CHECK(outcome.at("changed") == true);
    CHECK(same(driven.session.simulation().state(), twin.session.simulation().state()));

    outcome = driven.call("body_change", {{"body", 1}, {"around", 0}, {"distance", 0.5}, {"mass", 10.0}});
    REQUIRE(stf::view::apply(twin.session, {.body = 1, .around = 0, .distance = 0.5, .mass = 10.0}));
    CHECK(outcome.at("around") == "sun");
    CHECK(same(driven.session.simulation().state(), twin.session.simulation().state()));
    CHECK(driven.session.simulation().gm()[1] == twin.session.simulation().gm()[1]);

    const Failure nothing = driven.fails("body_change", {{"body", "moon"}});
    CHECK(nothing.kind == Failure::Kind::refused);
    CHECK_THAT(nothing.message, ContainsSubstring("nothing to change"));
    CHECK_THAT(driven.fails("body_change", {{"body", "moon"}, {"around", "moon"}, {"speed", 2.0}}).message,
               ContainsSubstring("not from itself"));
    CHECK(driven.fails("body_change", {{"body", "moon"}, {"distance", 0.0}}).kind == Failure::Kind::bad_arguments);
    CHECK(same(driven.session.simulation().state(), twin.session.simulation().state()));
}

TEST_CASE("what a body would do around another is told as the session tells it", "[control][commands]") {
    Driven driven("sun-earth-moon");
    const stf::Scenario& scenario = driven.session.simulation().scenario();
    Json told = driven.call("forecast", {{"body", "moon"}});
    stf::view::Forecast expected = stf::view::forecast(scenario, 2, 1);
    CHECK(told.at("body") == "moon");
    CHECK(told.at("around") == "earth");
    CHECK(told.at("fate") == "orbits");
    CHECK(told.at("in_words") == stf::view::describe(expected, scenario, 2, 1));
    CHECK(told.at("distance") == expected.distance);
    CHECK(told.at("speed") == expected.speed);
    CHECK(told.at("circular_speed") == expected.circular_speed);
    CHECK(told.at("escape_speed") == expected.escape_speed);
    CHECK(told.at("touching") == expected.touching);
    CHECK(told.at("nearest") == expected.nearest);
    CHECK(told.at("farthest") == expected.farthest);
    CHECK(told.at("period") == expected.period);
    CHECK(told.at("until_impact").is_null());
    CHECK_THAT(told.at("period").get<double>(), WithinRel(27.3 * 86400.0, 0.05));

    // Half as fast again, the Moon leaves: no farthest point and no period, which JSON writes as null.
    driven.call("body_change", {{"body", "moon"}, {"speed", 1.5}});
    told = driven.call("forecast", {{"body", "moon"}, {"around", "earth"}});
    CHECK(told.at("fate") == "escapes");
    CHECK(told.at("farthest").is_null());
    CHECK(told.at("period").is_null());
    // Stopped, it falls: and when it arrives is told.
    driven.call("scenario_revert");
    driven.call("body_change", {{"body", "moon"}, {"speed", 0.0}});
    told = driven.call("forecast", {{"body", 2}, {"around", 1}});
    expected = stf::view::forecast(driven.session.simulation().scenario(), 2, 1);
    CHECK(told.at("fate") == "hits");
    REQUIRE(expected.until_impact.has_value());
    CHECK(told.at("until_impact") == *expected.until_impact);

    CHECK_THAT(driven.fails("forecast", {{"body", 1}, {"around", 1}}).message,
               ContainsSubstring("not of it and itself"));
    CHECK(driven.fails("forecast").kind == Failure::Kind::bad_arguments);
}

TEST_CASE("bodies are put in and taken out by command", "[control][commands]") {
    Driven driven;
    Driven twin;
    const Json templates = driven.call("body_templates").at("templates");
    const std::span<const stf::view::BodyTemplate> expected = stf::view::body_templates();
    REQUIRE(templates.size() == expected.size());
    REQUIRE(expected.size() >= 4);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(templates[i].at("like").get<std::string>() == expected[i].name);
        CHECK(templates[i].at("note").get<std::string>() == expected[i].note);
        CHECK(templates[i].at("gm") == expected[i].gm);
        CHECK(templates[i].at("radius") == expected[i].radius);
    }

    // One of the kinds on offer, on a circle around the Earth: what "Add a body" does.
    const std::string like(expected[2].name);
    Json outcome = driven.call(
        "body_add", {{"like", like}, {"around", "earth"}, {"distance", 9.0e8}, {"bearing", 1.0}, {"name", "Visitor"}});
    REQUIRE(
        stf::view::add(twin.session, {.kind = 2, .name = "Visitor", .around = 0, .distance = 9.0e8, .bearing = 1.0}));
    CHECK(outcome.at("number") == 2);
    CHECK(outcome.at("added") == twin.session.simulation().bodies()[2].key);
    CHECK(outcome.at("bodies").size() == 3);
    CHECK(driven.session.simulation().bodies()[2].name == "Visitor");
    CHECK(driven.session.simulation().gm()[2] == expected[2].gm);
    CHECK(same(driven.session.simulation().state(), twin.session.simulation().state()));
    // Without a distance: a suitable one; without a name: the template's.
    outcome = driven.call("body_add", {{"like", std::string(expected[0].name)}, {"around", 0}});
    REQUIRE(
        stf::view::add(twin.session, {.kind = 0,
                                      .name = {},
                                      .around = 0,
                                      .distance = stf::view::suggest_distance(twin.session.simulation().scenario(), 0),
                                      .bearing = 0.0}));
    CHECK(same(driven.session.simulation().state(), twin.session.simulation().state()));
    CHECK(driven.session.simulation().bodies()[3].name == twin.session.simulation().bodies()[3].name);

    // One by its own numbers, counted from the Moon.
    const Vec3 moon = driven.session.simulation().state().position[1];
    const Vec3 moon_velocity = driven.session.simulation().state().velocity[1];
    outcome = driven.call("body_add", {{"name", "Lunar Relay 2"},
                                       {"kind", "spacecraft"},
                                       {"gm", 0.0},
                                       {"radius", 2.0},
                                       {"color", {0.25, 0.5, 0.75}},
                                       {"position", {5.0e6, 0.0, 0.0}},
                                       {"velocity", {0.0, 900.0, 0.0}},
                                       {"relative_to", "moon"}});
    CHECK(outcome.at("added") == "lunar-relay-2");
    CHECK(outcome.at("number") == 4);
    const stf::Simulation& simulation = driven.session.simulation();
    CHECK(simulation.bodies()[4].name == "Lunar Relay 2");
    CHECK(simulation.bodies()[4].kind == stf::BodyKind::spacecraft);
    CHECK(simulation.bodies()[4].radius == 2.0);
    CHECK(simulation.bodies()[4].color == std::array<float, 3>{0.25F, 0.5F, 0.75F});
    CHECK(simulation.state().position[4] == moon + Vec3(5.0e6, 0.0, 0.0));
    CHECK(simulation.state().velocity[4] == moon_velocity + Vec3(0.0, 900.0, 0.0));
    // A black hole without a radius has its horizon's; with a key of its own, that key.
    outcome = driven.call("body_add", {{"name", "Hole"},
                                       {"key", "bh"},
                                       {"kind", "black-hole"},
                                       {"gm", 1.0e20},
                                       {"position", {0.0, 0.0, 1.0e11}},
                                       {"velocity", {0.0, 0.0, 0.0}}});
    CHECK(outcome.at("added") == "bh");
    CHECK(driven.session.simulation().bodies()[5].radius == stf::horizon_radius(1.0e20));
    CHECK(driven.session.simulation().gm()[5] == 1.0e20);

    // Taken out, by key and by number.
    outcome = driven.call("body_remove", {{"body", "bh"}});
    CHECK(outcome.at("removed") == "bh");
    CHECK(outcome.at("bodies").size() == 5);
    CHECK(driven.call("body_remove", {{"body", 4}}).at("removed") == "lunar-relay-2");
    CHECK(same(driven.session.simulation().state(), twin.session.simulation().state()));

    // What is refused.
    const std::size_t count = driven.session.simulation().body_count();
    const auto refused = [&](const Json& arguments, std::string_view why) {
        const Failure failure = driven.fails("body_add", arguments);
        CHECK(failure.kind == Failure::Kind::refused);
        CHECK_THAT(failure.message, ContainsSubstring(std::string(why)));
        CHECK(driven.session.simulation().body_count() == count);
    };
    refused({{"like", "Dragon"}, {"around", 0}}, "there is no template \"Dragon\": there are \"");
    refused({{"like", like}}, "say which (around)");
    refused({{"like", like}, {"around", 0}, {"gm", 1.0}}, "'gm' goes with a body given by its own numbers");
    refused({{"like", like}, {"around", "pluto"}}, "no body with the key \"pluto\"");
    refused({{"name", "Half"}, {"gm", 1.0}, {"position", {0.0, 0.0, 0.0}}}, "'velocity' is missing");
    for (const char* centre : {"barycentre", "barycenter"}) { // those name the centre of mass
        refused({{"name", "Centre"},
                 {"key", centre},
                 {"gm", 1.0},
                 {"position", {0.0, 0.0, 0.0}},
                 {"velocity", {0.0, 0.0, 0.0}}},
                "names the centre of mass of all the bodies");
    }
    refused(
        {{"name", "All"}, {"key", "every"}, {"gm", 1.0}, {"position", {0.0, 0.0, 0.0}}, {"velocity", {0.0, 0.0, 0.0}}},
        "\"every\" names all the bodies");
    // A key made from a name is never one of those words either.
    const Json every = driven.call(
        "body_add", {{"name", "Every"}, {"gm", 1.0}, {"position", {2.0e9, 0.0, 0.0}}, {"velocity", {0.0, 0.0, 0.0}}});
    CHECK(every.at("added") == "every-2");
    driven.call("body_remove", {{"body", "every-2"}});
    refused(
        {{"name", "Odd"}, {"gm", 1.0}, {"position", {0.0, 0.0, 0.0}}, {"velocity", {0.0, 0.0, 0.0}}, {"bearing", 1.0}},
        "'bearing' goes with 'like'");
    CHECK(driven.fails("body_add", {{"name", "Odd"}, {"kind", "comet"}}).kind == Failure::Kind::bad_arguments);
    // A name or a key is one that a scenario file holds as it is: what is given is what a
    // file gives back.
    const Json numbers = {{"gm", 1.0}, {"position", {1.0e9, 0.0, 0.0}}, {"velocity", {0.0, 0.0, 0.0}}};
    const auto with = [&](std::string_view what, const std::string& text) {
        Json arguments = numbers;
        arguments["name"] = "Sound";
        arguments[std::string(what)] = text;
        return arguments;
    };
    for (const std::string_view what : {"name", "key"}) {
        const std::string the = std::format("the {} ", what);
        refused(with(what, ""), the + "is empty");
        refused(with(what, "two\nlines"), the + "has a line break or another control character in it");
        refused(with(what, "a\ttab"), the + "has a line break or another control character in it");
        refused(with(what, "bell\x07"), the + "has a line break or another control character in it");
        refused(with(what, "del\x7f"), the + "has a line break or another control character in it");
        refused(with(what, "a # b"), the + "has a '#' in it");
        refused(with(what, " before"), the + "has a blank at its end");
        refused(with(what, "after "), the + "has a blank at its end");
        refused(with(what, std::string(201, 'x')), the + "is longer than 200 bytes");
    }
    refused({{"like", like}, {"around", 0}, {"name", "two\nlines"}}, "the name has a line break");
    // What is not refused: blanks inside, letters beyond ASCII, 200 bytes.
    outcome = driven.call("body_add", with("name", "\xc3\x89toile du soir"));
    CHECK(driven.session.simulation().bodies()[count].name == "\xc3\x89toile du soir");
    driven.call("body_remove", {{"body", count}});
    outcome = driven.call("body_add", with("key", std::string(200, 'k')));
    CHECK(outcome.at("added") == std::string(200, 'k'));
    driven.call("body_remove", {{"body", count}});
    CHECK(driven.session.simulation().body_count() == count);
    CHECK(driven.fails("body_remove", {{"body", "pluto"}}).kind == Failure::Kind::refused);
    // The last body stays.
    for (std::size_t left = count; left > 1; --left) {
        driven.call("body_remove", {{"body", 0}});
    }
    const Failure last = driven.fails("body_remove", {{"body", 0}});
    CHECK(last.kind == Failure::Kind::refused);
    CHECK_THAT(last.message, ContainsSubstring("last body"));
}
