// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The table of commands: what each says it is and takes, what a host is offered,
// and the rules arguments are held to.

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

TEST_CASE("every command says what it is and what it takes", "[control][commands]") {
    const std::span<const stf::control::CommandInfo> commands = stf::control::commands();
    REQUIRE(commands.size() >= 25);
    std::set<std::string_view> names;
    for (const stf::control::CommandInfo& command : commands) {
        CAPTURE(command.name);
        CHECK(names.insert(command.name).second); // no name twice
        CHECK_FALSE(command.name.empty());
        CHECK(std::ranges::all_of(command.name,
                                  [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }));
        CHECK(command.title.size() > 5);
        CHECK(command.description.size() > 20);
        CHECK(command.description.back() == '.');
        // What it takes is an object, described so that nothing else is taken.
        const Json schema = Json::parse(command.arguments);
        CHECK(schema.at("type") == "object");
        CHECK(schema.at("properties").is_object());
        CHECK(schema.at("additionalProperties") == false);
        // One that writes files changes something.
        CHECK((command.changes || !command.writes_files));
    }
    for (const std::string_view expected : {"scenarios_list",   "scenario_load",   "scenario_text",
                                            "scenario_save",    "scenario_keep",   "scenario_restart",
                                            "scenario_revert",  "state",           "simulation_set",
                                            "simulation_step",  "body_set",        "body_change",
                                            "body_templates",   "body_add",        "body_remove",
                                            "forecast",         "field_at",        "view_get",
                                            "view_set",         "view_look_from",  "view_frame_all",
                                            "picture_describe", "picture_save",    "panel_list",
                                            "panel_show",       "panel_hide",      "quit",
                                            "guide_steps",      "guide_go",        "guide_leave",
                                            "preferences_get",  "preferences_set", "history"}) {
        CAPTURE(expected);
        CHECK(names.contains(expected));
    }
}

TEST_CASE("what needs a display is offered only by a program that has one", "[control][commands]") {
    Driven headless;
    std::size_t withheld = 0;
    for (const stf::control::CommandInfo& command : stf::control::commands()) {
        CAPTURE(command.name);
        CHECK(stf::control::offered(headless.host, command) == !(command.needs_display || command.needs_guide));
        withheld += (command.needs_display || command.needs_guide) ? 1 : 0;
    }
    CHECK(withheld == 10); // the picture as a file, the panels (3), quitting, the preferences (2), the guide (3)
    const Failure failure = headless.fails("quit");
    CHECK(failure.kind == Failure::Kind::unknown_command);
    CHECK_THAT(failure.message, ContainsSubstring("no command 'quit'"));
    CHECK(headless.fails("picture_save", {{"file", "x.png"}}).kind == Failure::Kind::unknown_command);

    // With a display behind it: each is offered once the host can do it, and does it.
    Driven shown;
    bool quit = false;
    std::string panel;
    std::filesystem::path saved;
    std::uint32_t saved_width = 0;
    std::uint32_t saved_height = 0;
    shown.host.quit = [&] { quit = true; };
    CHECK(shown.call("quit") == Json({{"quitting", true}}));
    CHECK(quit);
    CHECK(shown.fails("panel_show", {{"panel", "Bodies"}}).kind == Failure::Kind::unknown_command);

    static constexpr std::array<std::string_view, 2> panels = {"Bodies", "Fabric"};
    std::set<std::string_view> open = {"Bodies"};
    shown.host.show_panel = [&](std::string_view name) {
        panel = name;
        const auto known = std::ranges::find(panels, name);
        if (known == panels.end()) {
            return false;
        }
        open.insert(*known);
        return true;
    };
    // Without the names of the panels, a refusal has none to list.
    const Failure nameless = shown.fails("panel_show", {{"panel", "Weather"}});
    CHECK(nameless.kind == Failure::Kind::refused);
    CHECK(nameless.message == "there is no panel \"Weather\"");
    CHECK(shown.fails("panel_list").kind == Failure::Kind::unknown_command);
    shown.host.panel_names = [] { return std::span<const std::string_view>(panels); };
    CHECK(shown.call("panel_show", {{"panel", "Fabric"}}) == Json({{"panel", "Fabric"}}));
    CHECK(panel == "Fabric");
    const Failure no_panel = shown.fails("panel_show", {{"panel", "Weather"}});
    CHECK(no_panel.kind == Failure::Kind::refused);
    CHECK(no_panel.message == "there is no panel \"Weather\": there are \"Bodies\", \"Fabric\"");
    CHECK(shown.fails("panel_show").kind == Failure::Kind::bad_arguments);

    // The panels are listed by name; and with whether each is open, where the program says.
    CHECK(shown.call("panel_list") == Json({{"panels", {{{"name", "Bodies"}}, {{"name", "Fabric"}}}}}));
    shown.host.panel_open = [&](std::string_view name) { return open.contains(name); };
    CHECK(shown.call("panel_list") ==
          Json({{"panels", {{{"name", "Bodies"}, {"open", true}}, {{"name", "Fabric"}, {"open", true}}}}}));

    // A panel is closed as it is opened: by its name.
    CHECK(shown.fails("panel_hide", {{"panel", "Bodies"}}).kind == Failure::Kind::unknown_command);
    shown.host.hide_panel = [&](std::string_view name) {
        const auto known = std::ranges::find(panels, name);
        if (known == panels.end()) {
            return false;
        }
        open.erase(*known);
        return true;
    };
    CHECK(shown.call("panel_hide", {{"panel", "Bodies"}}) == Json({{"panel", "Bodies"}}));
    CHECK(shown.call("panel_list") ==
          Json({{"panels", {{{"name", "Bodies"}, {"open", false}}, {{"name", "Fabric"}, {"open", true}}}}}));
    CHECK(open == std::set<std::string_view>{"Fabric"});
    const Failure none_to_hide = shown.fails("panel_hide", {{"panel", "Weather"}});
    CHECK(none_to_hide.kind == Failure::Kind::refused);
    CHECK(none_to_hide.message == "there is no panel \"Weather\": there are \"Bodies\", \"Fabric\"");
    CHECK(shown.fails("panel_hide").kind == Failure::Kind::bad_arguments);
    CHECK(open == std::set<std::string_view>{"Fabric"});

    shown.host.width = 640;
    shown.host.height = 360;
    shown.host.save_picture = [&](const std::filesystem::path& file, std::uint32_t width,
                                  std::uint32_t height) -> std::expected<void, std::string> {
        if (width > 4096) {
            return std::unexpected("that is wider than this GPU draws");
        }
        saved = file;
        saved_width = width;
        saved_height = height;
        return {};
    };
    CHECK(shown.call("picture_save", {{"file", "out.png"}}) ==
          Json({{"file", "out.png"}, {"of", "scene"}, {"width", 640}, {"height", 360}}));
    CHECK(saved == "out.png");
    CHECK(saved_width == 640);
    CHECK(saved_height == 360);
    shown.call("picture_save", {{"file", "big.png"}, {"width", 1920}, {"height", 1080}});
    CHECK(saved_width == 1920);
    CHECK(saved_height == 1080);
    // What the host cannot do is the host's to say.
    const Failure too_wide = shown.fails("picture_save", {{"file", "wide.png"}, {"width", 8192}});
    CHECK(too_wide.kind == Failure::Kind::refused);
    CHECK(too_wide.message == "that is wider than this GPU draws");
    // What no GPU is sure to draw is not asked of the host at all: the renderers draw a picture
    // 8192 pixels a side at most, and a larger one would come out squeezed.
    CHECK(shown.fails("picture_save", {{"file", "wider.png"}, {"width", 8193}}).kind == Failure::Kind::bad_arguments);
    // A picture is only ever written to a PNG file, and over a file that is there only when
    // told to: the host is not even asked otherwise.
    const Scratch scratch("picture");
    for (const std::string_view name : {"out.jpg", "profile", ".png", "run.png.sh"}) {
        const Failure not_png = shown.fails("picture_save", {{"file", (scratch.path / name).string()}});
        CHECK(not_png.kind == Failure::Kind::refused);
        CHECK(not_png.message == std::format("a picture is written to a file whose name ends in .png; got '{}'",
                                             (scratch.path / name).string()));
    }
    const std::filesystem::path there = scratch.path / "there.png";
    std::ofstream(there) << "kept";
    for (const Json& arguments :
         {Json({{"file", there.string()}}), Json({{"file", there.string()}, {"replace", false}})}) {
        const Failure over = shown.fails("picture_save", arguments);
        CHECK(over.kind == Failure::Kind::refused);
        CHECK(over.message ==
              std::format("there is a file '{}' already; say \"replace\": true to write over it", there.string()));
    }
    CHECK(saved == "big.png");
    CHECK(shown.call("picture_save", {{"file", there.string()}, {"replace", true}}).at("file") ==
          there.generic_string());
    CHECK(saved == there);
    // (The guide and the preferences are the host's in the same way: test_host.cpp.)
    for (const stf::control::CommandInfo& command : stf::control::commands()) {
        CAPTURE(command.name);
        CHECK(stf::control::offered(shown.host, command) ==
              !(command.needs_guide || command.name.starts_with("preferences_")));
    }
}

TEST_CASE("arguments are held to what a command says it takes", "[control][commands]") {
    Driven driven;
    const stf::view::ViewSettings before = driven.session.settings();
    const auto bad = [&](std::string_view command, const Json& arguments, std::string_view why) {
        const Failure failure = driven.fails(command, arguments);
        CHECK(failure.kind == Failure::Kind::bad_arguments);
        CHECK(failure.message == why);
    };
    bad("view_set", {{"fabric", {{"depth", 2}}}}, "fabric.depth has to be at most 1; got 2");
    bad("view_set", {{"fabric", {{"depth", -0.5}}}}, "fabric.depth has to be at least 0; got -0.5");
    bad("view_set", {{"fabric", {{"form", "foam"}}}},
        "fabric.form has to be one of \"none\", \"sheet\", \"lattice\", \"shells\"; got \"foam\"");
    bad("view_set", {{"fabric", {{"shell_count", 2.5}}}}, "fabric.shell_count has to be a whole number; got 2.5");
    bad("view_set", {{"fabric", {{"shell_count", 13}}}}, "fabric.shell_count has to be at most 12; got 13");
    bad("view_set", {{"fabric", {{"plane_bodies", Json::array({0})}}}},
        "fabric.plane_bodies has to have at least 2 in it; it has 1");
    bad("view_set", {{"fabric", {{"plane_bodies", Json::array({0, 1, 0})}}}},
        "fabric.plane_bodies has to have at most 2 in it; it has 3");
    bad("view_set", {{"show_trails", "yes"}}, "show_trails has to be true or false; got \"yes\"");
    bad("view_set", {{"focus", 1.5}}, "focus has to be a whole number or a text; got 1.5");
    bad("view_set", {{"fabric", 3}}, "fabric has to be an object; got 3");
    bad("view_set", {{"fabric", {{"colour", "red"}}}},
        "fabric has nothing called 'colour': what is taken is form, field, plane, plane_bodies, flatten, transform, "
        "dynamic_range, "
        "depth, auto_range, detail, show_grid, show_flat_grid, opacity, lattice_extent, lattice_strength, "
        "lattice_color, "
        "lattice_opacity, shell_extent, shell_count, shell_cut, shell_opacity");
    bad("state", {{"verbose", true}}, "the arguments have nothing called 'verbose': nothing is taken");
    bad("body_remove", Json::object(), "the arguments need 'body'");
    bad("simulation_set", {{"step", 0}}, "step has to be more than 0; got 0");
    bad("field_at", {{"points", Json::array({Json::array({1.0, 2.0})})}},
        "points[0] has to have at least 3 in it; it has 2");
    bad("field_at", {{"points", Json::array({Json::array({1.0, 2.0, "3"})})}},
        "points[0][2] has to be a number; got \"3\"");
    bad("field_at", {{"points", Json::array()}}, "points has to have at least 1 in it; it has 0");
    bad("simulation_step", {{"steps", 0}}, "steps has to be at least 1; got 0");
    // A whole number written with a point is one all the same.
    CHECK(driven.call("simulation_step", {{"steps", 2.0}}).at("steps") == 2);
    // Nothing of what was refused was done.
    CHECK(driven.session.settings().fabric == before.fabric);
    CHECK(driven.session.settings().show_trails == before.show_trails);
    CHECK(driven.session.settings().focus_body == before.focus_body);

    // What is no JSON, and what is no object.
    const auto not_json = stf::control::run(driven.host, "state", "{nonsense");
    REQUIRE_FALSE(not_json.has_value());
    CHECK(not_json.error().kind == Failure::Kind::bad_arguments);
    CHECK(not_json.error().message == "the arguments are not JSON");
    const auto no_object = stf::control::run(driven.host, "state", "[1, 2]");
    REQUIRE_FALSE(no_object.has_value());
    CHECK(no_object.error().message == "the arguments have to be an object; got [1,2]");
    // No arguments at all are none.
    CHECK(stf::control::run(driven.host, "state").has_value());
    CHECK(stf::control::run(driven.host, "state", "  \n").has_value());
    const auto unknown = stf::control::run(driven.host, "teleport", "{}");
    REQUIRE_FALSE(unknown.has_value());
    CHECK(unknown.error().kind == Failure::Kind::unknown_command);
    CHECK(unknown.error().message == "there is no command 'teleport'");
}

TEST_CASE("the rules arguments are held to, one at a time", "[control][commands][schema]") {
    const auto wrong = [](const Json& value, const Json& schema) {
        return stf::control::wrong_with_arguments(value.dump(), schema.dump());
    };
    const auto fine = [&](const Json& value, const Json& schema) {
        const std::optional<std::string> what = wrong(value, schema);
        INFO(value.dump() << " against " << schema.dump() << ": " << what.value_or("fine"));
        return !what.has_value();
    };
    // An object that takes `v`, of that type or under those rules, and nothing else.
    const auto with = [](const Json& rules) {
        return Json({{"type", "object"}, {"properties", {{"v", rules}}}, {"additionalProperties", false}});
    };
    const auto typed = [&](const Json& type) { return with({{"type", type}}); };

    // What a value is.
    CHECK(fine({{"v", 3}}, typed("integer")));
    CHECK(fine({{"v", 3.0}}, typed("integer"))); // a whole number, however it is written
    CHECK(fine({{"v", -9007199254740992.0}}, typed("integer")));
    CHECK(wrong({{"v", 3.5}}, typed("integer")) == "v has to be a whole number; got 3.5");
    CHECK(wrong({{"v", 1.0e300}}, typed("integer")) ==
          "v has to be a whole number; got 1e+300"); // more than is counted exactly
    CHECK(wrong({{"v", true}}, typed("integer")) == "v has to be a whole number; got true");
    CHECK(fine({{"v", 3}}, typed("number")));
    CHECK(fine({{"v", 3.5}}, typed("number")));
    CHECK(wrong({{"v", "3"}}, typed("number")) == "v has to be a number; got \"3\"");
    CHECK(wrong({{"v", false}}, typed("number")) == "v has to be a number; got false");
    CHECK(fine({{"v", false}}, typed("boolean")));
    CHECK(wrong({{"v", 1}}, typed("boolean")) == "v has to be true or false; got 1");
    CHECK(fine({{"v", "1"}}, typed("string")));
    CHECK(wrong({{"v", 1}}, typed("string")) == "v has to be a text; got 1");
    CHECK(fine({{"v", Json::array()}}, typed("array")));
    CHECK(wrong({{"v", Json::object()}}, typed("array")) == "v has to be a list; got {}");
    CHECK(fine({{"v", Json::object()}}, typed("object")));
    CHECK(wrong({{"v", Json::array()}}, typed("object")) == "v has to be an object; got []");
    CHECK(wrong({{"v", nullptr}}, typed("string")) == "v has to be a text; got null");
    // One of several: the first, the last, or one between.
    const Json several = Json::array({"integer", "string", "boolean"});
    CHECK(fine({{"v", 1}}, typed(several)));
    CHECK(fine({{"v", "a"}}, typed(several)));
    CHECK(fine({{"v", false}}, typed(several)));
    CHECK(wrong({{"v", 1.5}}, typed(several)) == "v has to be a whole number, a text or true or false; got 1.5");
    // A value too long to show is shown short.
    const std::optional<std::string> lengthy = wrong({{"v", std::string(500, 'x')}}, typed("number"));
    REQUIRE(lengthy.has_value());
    CHECK(*lengthy == "v has to be a number; got \"" + std::string(56, 'x') + "...");

    // The arguments as a whole.
    CHECK(wrong(Json::array(), typed("number")) == "the arguments have to be an object; got []");
    CHECK(wrong({{"w", 1}}, typed("number")) == "the arguments have nothing called 'w': what is taken is v");
    CHECK(wrong({{"w", 1}},
                Json({{"type", "object"}, {"properties", Json::object()}, {"additionalProperties", false}})) ==
          "the arguments have nothing called 'w': nothing is taken");
    Json needed = typed("number");
    needed["properties"]["u"] = {{"type", "number"}};
    needed["required"] = {"u", "v"};
    CHECK(wrong({{"u", 1}}, needed) == "the arguments need 'v'");
    CHECK(wrong({{"v", 1}}, needed) == "the arguments need 'u'");
    CHECK(wrong({{"u", 1}, {"w", 2}, {"v", 3}}, needed) ==
          "the arguments have nothing called 'w': what is taken is v, u");
    CHECK(fine({{"u", 1}, {"v", 2}}, needed));
    // Unless a schema says otherwise, what it does not name is let be.
    CHECK(fine({{"w", "anything"}}, Json({{"type", "object"}, {"properties", {{"v", {{"type", "number"}}}}}})));
    CHECK(fine({{"w", "anything"}}, Json({{"type", "object"}, {"additionalProperties", true}})));

    // Bounds.
    CHECK(fine({{"v", 2}}, with({{"minimum", 2}})));
    CHECK(wrong({{"v", 1.999}}, with({{"minimum", 2}})) == "v has to be at least 2; got 1.999");
    CHECK(fine({{"v", 5}}, with({{"maximum", 5}})));
    CHECK(wrong({{"v", 5.001}}, with({{"maximum", 5}})) == "v has to be at most 5; got 5.001");
    CHECK(fine({{"v", 1.0e-300}}, with({{"exclusiveMinimum", 0}})));
    CHECK(wrong({{"v", 0}}, with({{"exclusiveMinimum", 0}})) == "v has to be more than 0; got 0");
    CHECK(wrong({{"v", -1}}, with({{"exclusiveMinimum", 0}})) == "v has to be more than 0; got -1");
    CHECK(fine({{"v", "not a number"}}, with({{"minimum", 2}}))); // bounds are for numbers
    // Choices.
    const Json choice = with({{"enum", {"a", "b", 3}}});
    CHECK(fine({{"v", "a"}}, choice));
    CHECK(fine({{"v", 3}}, choice));
    CHECK(wrong({{"v", "c"}}, choice) == "v has to be one of \"a\", \"b\", 3; got \"c\"");

    // Lists: how many, and each of them.
    const Json list =
        with({{"type", "array"}, {"items", {{"type", "number"}, {"maximum", 9}}}, {"minItems", 2}, {"maxItems", 3}});
    CHECK(fine({{"v", {1, 2}}}, list));
    CHECK(fine({{"v", {1, 2, 3}}}, list));
    CHECK(wrong({{"v", Json::array({1})}}, list) == "v has to have at least 2 in it; it has 1");
    CHECK(wrong({{"v", {1, 2, 3, 4}}}, list) == "v has to have at most 3 in it; it has 4");
    CHECK(wrong({{"v", {"x", 2}}}, list) == "v[0] has to be a number; got \"x\"");
    CHECK(wrong({{"v", {1, 2, "x"}}}, list) == "v[2] has to be a number; got \"x\"");
    CHECK(wrong({{"v", {1, 10}}}, list) == "v[1] has to be at most 9; got 10");
    // What is inside is called by the way to it.
    const Json inside = with(
        {{"type", "object"},
         {"properties",
          {{"w", {{"type", "array"}, {"items", {{"type", "object"}, {"properties", {{"x", {{"maximum", 1}}}}}}}}}}},
         {"additionalProperties", false}});
    CHECK(fine({{"v", {{"w", Json::array({{{"x", 1}}})}}}}, inside));
    CHECK(wrong({{"v", {{"w", Json::array({{{"x", 1}}, {{"x", 2}}})}}}}, inside) ==
          "v.w[1].x has to be at most 1; got 2");
    CHECK(wrong({{"v", {{"y", 1}}}}, inside) == "v has nothing called 'y': what is taken is w");

    // What is no JSON is said to be none.
    CHECK(stf::control::wrong_with_arguments("{", "{}") == "the arguments are not JSON");
    CHECK(stf::control::wrong_with_arguments("{}", "{") == "the schema is not JSON");
    CHECK_FALSE(stf::control::wrong_with_arguments("{}", "{}").has_value());

    // A schema that asks for what nothing is held to is itself what is wrong: wherever in
    // it that is.
    const auto unsupported = [](const Json& schema) {
        return stf::control::wrong_with_arguments("{}", schema.dump()).value_or("fine");
    };
    CHECK(unsupported(3) == "the schema is not an object");
    CHECK(unsupported({{"pattern", "^a"}}) == "the schema uses 'pattern', which nothing is held to");
    CHECK(unsupported(with({{"type", "string"}, {"format", "date"}})) ==
          "the schema.v uses 'format', which nothing is held to");
    CHECK(unsupported(with({{"type", "array"}, {"items", {{"type", "array"}, {"items", {{"multipleOf", 2}}}}}})) ==
          "the schema.v[][] uses 'multipleOf', which nothing is held to");
    CHECK(unsupported({{"type", "text"}}) == "the schema has a type that is none: \"text\"");
    CHECK(unsupported({{"type", 5}}) == "the schema has a type that is none: 5");
    CHECK(unsupported({{"type", Json::array()}}) == "the schema has a type that is none: []");
    CHECK(unsupported({{"type", {"number", "text"}}}) == "the schema has a type that is none: [\"number\",\"text\"]");
    CHECK(unsupported({{"additionalProperties", {{"type", "number"}}}}) ==
          "the schema says what else an object may hold other than by true or false");
    for (const std::string_view bound : {"minimum", "maximum", "exclusiveMinimum"}) {
        CHECK(unsupported({{std::string(bound), "1"}}) == std::format("the schema has a {} that is no number", bound));
        CHECK(unsupported({{std::string(bound), 1.5}}) == "fine");
    }
    for (const std::string_view count : {"minItems", "maxItems"}) {
        CHECK(unsupported({{std::string(count), -1}}) == std::format("the schema has a {} that is no count", count));
        CHECK(unsupported({{std::string(count), 1.5}}) == std::format("the schema has a {} that is no count", count));
        CHECK(unsupported({{std::string(count), 2}}) == "fine");
    }
    CHECK(unsupported({{"enum", Json::array()}}) == "the schema has an enum that lists nothing");
    CHECK(unsupported({{"enum", "a"}}) == "the schema has an enum that lists nothing");
    CHECK(unsupported({{"required", "v"}}) == "the schema has a 'required' that is no list");
    CHECK(unsupported({{"required", {"v"}}}) == "the schema requires \"v\", which it does not describe");
    CHECK(unsupported({{"required", {"v"}}, {"properties", {{"w", Json::object()}}}}) ==
          "the schema requires \"v\", which it does not describe");
    CHECK(unsupported({{"required", {3}}, {"properties", {{"w", Json::object()}}}}) ==
          "the schema requires 3, which it does not describe");
    CHECK(unsupported({{"properties", Json::array()}}) == "the schema has 'properties' that are no object");
    CHECK(unsupported({{"title", "T"}, {"description", "D"}, {"default", 1}}) == "fine");

    // The schema of every command is one arguments can be held to, and takes nothing it
    // does not name.
    for (const stf::control::CommandInfo& command : stf::control::commands()) {
        CAPTURE(command.name);
        CHECK_FALSE(stf::control::wrong_with_arguments("{}", command.arguments).value_or("").starts_with("the schema"));
        const std::optional<std::string> stray =
            stf::control::wrong_with_arguments(R"({"no_such_thing":1})", command.arguments);
        REQUIRE(stray.has_value());
        CHECK_THAT(*stray,
                   ContainsSubstring("nothing called 'no_such_thing'") || ContainsSubstring("the arguments need"));
    }
}

TEST_CASE("the limits of the settings are the same for a program as for a person", "[control][commands]") {
    // The sliders of the interface go by stf::view::limits; what the commands take is held
    // to their schemas. Here: the schemas say the same limits.
    const auto takes = [](std::string_view name) {
        for (const stf::control::CommandInfo& command : stf::control::commands()) {
            if (command.name == name) {
                return Json::parse(command.arguments).at("properties");
            }
        }
        FAIL("there is no command " << name);
        return Json();
    };
    const auto held = [](const Json& rules, std::string_view setting, stf::view::Range range) {
        CAPTURE(setting);
        REQUIRE(rules.contains(setting));
        CHECK(rules.at(setting).at("minimum") == range.least);
        CHECK(rules.at(setting).at("maximum") == range.most);
    };
    namespace limits = stf::view::limits;

    const Json view = takes("view_set");
    held(view, "body_scale", limits::body_scale);
    held(view, "min_body_pixels", limits::min_body_pixels);
    held(view, "trail_fade", limits::trail_fade);
    held(view, "line_width", limits::line_width);
    const Json fabric = view.at("fabric").at("properties");
    held(fabric, "dynamic_range", limits::dynamic_range);
    held(fabric, "depth", limits::depth);
    held(fabric, "detail", limits::detail);
    held(fabric, "opacity", limits::opacity);
    held(fabric, "lattice_opacity", limits::opacity);
    held(fabric, "shell_opacity", limits::opacity);
    held(fabric, "lattice_extent", limits::lattice_extent);
    held(fabric, "lattice_strength", limits::lattice_strength);
    held(fabric, "shell_extent", limits::shell_extent);
    held(fabric, "shell_count", limits::shell_count);

    const Json simulation = takes("simulation_set");
    held(simulation, "beta", limits::ppn);
    held(simulation, "gamma", limits::ppn);
    // The pace goes either way, as fast as the slider goes; a program may also ask for
    // less than a second a second, which the slider does not reach down to.
    CHECK(simulation.at("pace").at("maximum") == limits::time_warp.most);
    CHECK(simulation.at("pace").at("minimum") == -limits::time_warp.most);

    // And the limits are kept: one step outside is refused, the limit itself is taken.
    Driven driven("sun-earth-moon");
    driven.call("view_set", {{"body_scale", limits::body_scale.most},
                             {"fabric", {{"shell_count", static_cast<int>(limits::shell_count.most)}}}});
    CHECK(driven.session.settings().body_scale == limits::body_scale.most);
    CHECK(driven.session.settings().fabric.shell_count == static_cast<int>(limits::shell_count.most));
    CHECK(driven.fails("view_set", {{"body_scale", limits::body_scale.most + 1.0}}).kind ==
          Failure::Kind::bad_arguments);
    CHECK(driven.fails("view_set", {{"fabric", {{"shell_count", static_cast<int>(limits::shell_count.most) + 1}}}})
              .kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("view_set", {{"fabric", {{"lattice_extent", limits::lattice_extent.least / 2.0}}}}).kind ==
          Failure::Kind::bad_arguments);
    CHECK(driven.fails("simulation_set", {{"beta", limits::ppn.most + 0.5}}).kind == Failure::Kind::bad_arguments);
}
