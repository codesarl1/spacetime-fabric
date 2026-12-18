// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Tests of the commands that the program around the session does a part of: the guide it
// keeps, how it runs, and its window as a picture.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "support.hpp"

import stf.control;
import stf.engine;
import stf.gfx;
import stf.view;

using stf::control::Failure;
using stf::testing::Driven;
using stf::testing::Json;

namespace {

bool offers(const Driven& driven, std::string_view name) {
    for (const stf::control::CommandInfo& command : stf::control::commands()) {
        if (command.name == name) {
            return stf::control::offered(driven.host, command);
        }
    }
    FAIL("there is no command " << name);
    return false;
}

} // namespace

TEST_CASE("the guide is gone through by command, and each scene is the guide's own", "[control][commands][guide]") {
    // A program that keeps no guide offers none of it.
    Driven without("sun-earth-moon");
    for (const std::string_view name : {"guide_steps", "guide_go", "guide_leave"}) {
        CAPTURE(name);
        CHECK_FALSE(offers(without, name));
        CHECK(without.fails(name).kind == Failure::Kind::unknown_command);
    }

    Driven driven("sun-earth-moon");
    stf::view::Guide guide;
    driven.host.guide = &guide;
    for (const std::string_view name : {"guide_steps", "guide_go", "guide_leave"}) {
        CHECK(offers(driven, name));
    }
    const Json before = driven.call("view_get");

    // The steps, with this system's numbers in their texts.
    const std::span<const stf::view::GuideStep> steps = stf::view::guide_steps();
    const stf::view::GuideFacts facts = stf::view::guide_facts(driven.session);
    REQUIRE(facts.big >= 0);
    const Json told = driven.call("guide_steps");
    CHECK(told.at("introduction").get<std::string>() == stf::view::guide_introduction());
    CHECK(told.at("told_with") ==
          Json::array({driven.session.simulation().bodies()[static_cast<std::size_t>(facts.big)].key,
                       driven.session.simulation().bodies()[static_cast<std::size_t>(facts.small)].key}));
    CHECK(told.at("at").is_null()); // it is not running
    REQUIRE(told.at("steps").size() == steps.size());
    for (std::size_t i = 0; i < steps.size(); ++i) {
        CAPTURE(i);
        const Json& step = told.at("steps")[i];
        CHECK(step.at("step") == i + 1);
        CHECK(step.at("title").get<std::string>() == steps[i].title);
        CHECK(step.at("text") == stf::view::fill(steps[i].text, facts));
        CHECK(step.at("text").get<std::string>().find('{') == std::string::npos); // every number is filled in
    }
    CHECK_FALSE(guide.running()); // asking what there is starts nothing
    CHECK(driven.call("view_get") == before);

    // Each step, in an order of its own: the view is what the guide sets in a session that
    // has gone the same way (a scene keeps what the one before left it of the camera), and
    // the answer is the step's title and text.
    Driven twin("sun-earth-moon");
    stf::view::Guide its_guide;
    for (const std::size_t step :
         {std::size_t{2}, std::size_t{1}, std::size_t{4}, std::size_t{3}, steps.size(), std::size_t{5}}) {
        CAPTURE(step);
        its_guide.start(twin.session, step - 1);

        const Json went = driven.call("guide_go", {{"step", step}});
        CHECK(guide.running());
        CHECK(guide.step() == step - 1);
        CHECK(went.at("step") == step);
        CHECK(went.at("of") == steps.size());
        CHECK(went.at("title").get<std::string>() == steps[step - 1].title);
        CHECK(went.at("text") == stf::view::fill(steps[step - 1].text, facts));
        const Json view = driven.call("view_get");
        CHECK(view == twin.call("view_get"));
        CHECK(went.at("fabric") == view.at("fabric").at("form"));
        CHECK(driven.call("guide_steps").at("at") == step);
    }
    // The scenes differ: going to a step does something.
    driven.call("guide_go", {{"step", 1}});
    const Json first = driven.call("view_get");
    CHECK(first != before);
    driven.call("guide_go", {{"step", 4}});
    CHECK(driven.call("view_get") != first);

    // There is no step past the last, and none before the first; the guide stays where it is.
    const Failure beyond = driven.fails("guide_go", {{"step", steps.size() + 1}});
    CHECK(beyond.kind == Failure::Kind::refused);
    CHECK(beyond.message == std::format("the guide has {} steps; there is no step {}", steps.size(), steps.size() + 1));
    CHECK(driven.fails("guide_go", {{"step", 0}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("guide_go").kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("guide_go", {{"step", "first"}}).kind == Failure::Kind::bad_arguments);
    CHECK(guide.running());
    CHECK(guide.step() == 3);

    // Left, the view is the one from before it started; and it cannot be left twice.
    CHECK(driven.call("guide_leave") == Json({{"left", true}}));
    CHECK_FALSE(guide.running());
    CHECK(driven.call("view_get") == before);
    CHECK(driven.call("guide_steps").at("at").is_null());
    const Failure twice = driven.fails("guide_leave");
    CHECK(twice.kind == Failure::Kind::refused);
    CHECK(twice.message == "the guide is not running: there is nothing to leave");
    CHECK(driven.call("view_get") == before);

    // It is told with two bodies: a system of one has nothing to tell it with, and says so.
    driven.call("body_remove", {{"body", "moon"}});
    driven.call("body_remove", {{"body", "earth"}});
    for (const Json& asked : {Json({{"command", "guide_steps"}, {"with", Json::object()}}),
                              Json({{"command", "guide_go"}, {"with", {{"step", 1}}}})}) {
        const Failure alone = driven.fails(asked.at("command").get<std::string>(), asked.at("with"));
        CHECK(alone.kind == Failure::Kind::refused);
        CHECK(alone.message ==
              "the guide is told with two bodies, one going round the other, and this system has no two");
    }
    CHECK_FALSE(guide.running());
}

TEST_CASE("how the program runs is told and asked for by command", "[control][commands][preferences]") {
    using stf::view::Preferences;
    Driven driven;
    CHECK_FALSE(offers(driven, "preferences_get"));
    CHECK_FALSE(offers(driven, "preferences_set"));
    CHECK(driven.fails("preferences_get").kind == Failure::Kind::unknown_command);
    CHECK(driven.fails("preferences_set", {{"vsync", false}}).kind == Failure::Kind::unknown_command);

    const Preferences in_use{.renderer = "dawn",
                             .gpu_api = stf::gfx::GpuApi::metal,
                             .shader_math = stf::gfx::ShaderMath::exact,
                             .vsync = true,
                             .frame_limit = 0,
                             .kernels = "eigen",
                             .typeface = "plex"};
    const Json in_use_told = {{"renderer", "dawn"}, {"gpu_api", "metal"}, {"shader_arithmetic", "exact"},
                              {"vsync", true},      {"frame_limit", 0},   {"kernels", "eigen"},
                              {"typeface", "plex"}};
    std::vector<Preferences> asked;
    driven.host.preferences = [&] { return in_use; };

    // A program may say how it runs without letting it be changed.
    CHECK(offers(driven, "preferences_get"));
    CHECK_FALSE(offers(driven, "preferences_set"));
    CHECK(driven.call("preferences_get") == Json({{"in_use", in_use_told}}));
    CHECK(driven.fails("preferences_set", {{"vsync", false}}).kind == Failure::Kind::unknown_command);

    driven.host.set_preferences = [&](const Preferences& wanted) { asked.push_back(wanted); };
    CHECK(offers(driven, "preferences_set"));

    // Where the program does not say what there is to choose from, a name is passed on as
    // it is: the program finds out.
    driven.call("preferences_set", {{"renderer", "glide"}, {"kernels", "abacus"}, {"typeface", "runes"}});
    REQUIRE(asked.size() == 1);
    Preferences expected = in_use;
    expected.renderer = "glide";
    expected.kernels = "abacus";
    expected.typeface = "runes";
    CHECK(asked.back() == expected);

    driven.host.preference_choices = [] {
        return stf::control::PreferenceChoices{.renderers = {"dawn", "bgfx"},
                                               .gpu_apis = {"auto", "metal"},
                                               .kernels = {"scalar", "eigen", "highway"},
                                               .typefaces = {"plex", "classic"}};
    };
    const Json shown = driven.call("preferences_get");
    CHECK(shown.at("in_use") == in_use_told);
    CHECK(shown.at("choices") == Json({{"renderer", {"dawn", "bgfx"}},
                                       {"gpu_api", {"auto", "metal"}},
                                       {"shader_arithmetic", {"exact", "geometry", "fast"}},
                                       {"kernels", {"scalar", "eigen", "highway"}},
                                       {"typeface", {"plex", "classic"}}}));
    CHECK(asked.size() == 1); // reading asks for nothing

    // Everything at once.
    const Json all = {{"renderer", "bgfx"},   {"gpu_api", "auto"},  {"shader_arithmetic", "geometry"},
                      {"vsync", false},       {"frame_limit", 120}, {"kernels", "highway"},
                      {"typeface", "classic"}};
    const Json done = driven.call("preferences_set", all);
    REQUIRE(asked.size() == 2);
    CHECK(asked.back() == Preferences{.renderer = "bgfx",
                                      .gpu_api = stf::gfx::GpuApi::automatic,
                                      .shader_math = stf::gfx::ShaderMath::exact_geometry,
                                      .vsync = false,
                                      .frame_limit = 120,
                                      .kernels = "highway",
                                      .typeface = "classic"});
    CHECK(done.at("asked_for") == all);
    CHECK(done.at("note").get<std::string>().find("preferences_get") != std::string::npos);

    // One thing at a time: the rest is as it is in use.
    const auto one = [&](const Json& given) {
        const std::size_t so_far = asked.size();
        driven.call("preferences_set", given);
        REQUIRE(asked.size() == so_far + 1);
        return asked.back();
    };
    expected = in_use;
    expected.renderer = "bgfx";
    CHECK(one({{"renderer", "bgfx"}}) == expected);
    expected = in_use;
    expected.gpu_api = stf::gfx::GpuApi::automatic;
    CHECK(one({{"gpu_api", "auto"}}) == expected);
    CHECK(one({{"gpu_api", "metal"}}) == in_use);
    expected = in_use;
    expected.shader_math = stf::gfx::ShaderMath::fast;
    CHECK(one({{"shader_arithmetic", "fast"}}) == expected);
    expected = in_use;
    expected.vsync = false;
    CHECK(one({{"vsync", false}}) == expected);
    CHECK(one({{"vsync", true}}) == in_use);
    expected = in_use;
    expected.frame_limit = 60;
    CHECK(one({{"frame_limit", 60}}) == expected);
    CHECK(one({{"frame_limit", 0}}) == in_use);
    expected = in_use;
    expected.kernels = "scalar";
    CHECK(one({{"kernels", "scalar"}}) == expected);
    expected = in_use;
    expected.typeface = "classic";
    CHECK(one({{"typeface", "classic"}}) == expected);
    // Another rendering library may have a graphics interface this one has not: which, the
    // program finds out when it goes over to it.
    expected = in_use;
    expected.renderer = "bgfx";
    expected.gpu_api = stf::gfx::GpuApi::vulkan;
    CHECK(one({{"renderer", "bgfx"}, {"gpu_api", "vulkan"}}) == expected);

    // What there is none of is refused, with what there is, and nothing is asked for.
    const std::size_t so_far = asked.size();
    const auto refused = [&](const Json& given, std::string_view why) {
        CAPTURE(given.dump());
        const Failure failure = driven.fails("preferences_set", given);
        CHECK(failure.kind == Failure::Kind::refused);
        CHECK(failure.message == why);
    };
    refused({{"renderer", "glide"}}, R"(there is no rendering library "glide": there are "dawn", "bgfx")");
    refused({{"kernels", "abacus"}},
            R"(there is no set of inner loops "abacus": there are "scalar", "eigen", "highway")");
    refused({{"typeface", "runes"}}, R"(there is no typeface "runes": there are "plex", "classic")");
    refused({{"gpu_api", "glide"}}, R"(there is no graphics interface "glide")");
    refused({{"gpu_api", "vulkan"}}, R"(dawn cannot draw through "vulkan" here: there are "auto", "metal")");
    refused({{"renderer", "dawn"}, {"gpu_api", "vulkan"}},
            R"(dawn cannot draw through "vulkan" here: there are "auto", "metal")");
    refused({{"shader_arithmetic", "sloppy"}}, R"(there is no shader arithmetic "sloppy")");
    // One thing wrong among several: none of it is asked for.
    refused({{"vsync", false}, {"typeface", "runes"}}, R"(there is no typeface "runes": there are "plex", "classic")");
    refused(Json::object(), "nothing to set was given: see what preferences_get shows");
    CHECK(driven.fails("preferences_set", {{"vsync", "no"}}).kind == Failure::Kind::bad_arguments);
    for (const Json& limit : {Json(-1), Json(1001), Json(2.5), Json("sixty")}) {
        CAPTURE(limit.dump());
        CHECK(driven.fails("preferences_set", {{"frame_limit", limit}}).kind == Failure::Kind::bad_arguments);
    }
    CHECK(driven.fails("preferences_set", {{"renderer", 3}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("preferences_set", {{"colour", "blue"}}).kind == Failure::Kind::bad_arguments);
    CHECK(asked.size() == so_far);

    // Where there is nothing to choose from, that is said.
    driven.host.preference_choices = [] { return stf::control::PreferenceChoices{}; };
    refused({{"typeface", "plex"}}, R"(there is no typeface "plex": there is none to choose)");
    CHECK(asked.size() == so_far);
}

TEST_CASE("the window is saved as a picture where there is one", "[control][commands]") {
    Driven shown;
    std::filesystem::path scene;
    std::filesystem::path window;
    shown.host.save_picture = [&](const std::filesystem::path& file, std::uint32_t,
                                  std::uint32_t) -> std::expected<void, std::string> {
        scene = file;
        return {};
    };

    // A program that draws pictures need not have a window.
    const Failure none = shown.fails("picture_save", {{"file", "w.png"}, {"of", "window"}});
    CHECK(none.kind == Failure::Kind::refused);
    CHECK(none.message ==
          "this program has no window to make a picture of: the picture of the scene is the one there is");
    CHECK(scene.empty());

    shown.host.save_window =
        [&](const std::filesystem::path& file) -> std::expected<stf::control::PictureSize, std::string> {
        if (file.filename() == "minimised.png") {
            return std::unexpected("the window cannot be drawn to right now");
        }
        window = file;
        return stf::control::PictureSize{.width = 2880, .height = 1800};
    };
    // The size told is the one the window has.
    CHECK(shown.call("picture_save", {{"file", "w.png"}, {"of", "window"}}) ==
          Json({{"file", "w.png"}, {"of", "window"}, {"width", 2880}, {"height", 1800}}));
    CHECK(window == "w.png");
    CHECK(scene.empty());

    // The scene is the picture unless told, and when told.
    CHECK(shown.call("picture_save", {{"file", "a.png"}}).at("of") == "scene");
    CHECK(scene == "a.png");
    CHECK(shown.call("picture_save", {{"file", "b.png"}, {"of", "scene"}, {"width", 320}, {"height", 200}}) ==
          Json({{"file", "b.png"}, {"of", "scene"}, {"width", 320}, {"height", 200}}));
    CHECK(scene == "b.png");
    CHECK(window == "w.png");

    // The window has the size it has.
    for (const std::string_view size : {"width", "height"}) {
        const Failure sized = shown.fails("picture_save", {{"file", "c.png"}, {"of", "window"}, {size, 800}});
        CHECK(sized.kind == Failure::Kind::refused);
        CHECK(sized.message == "the window has the size it has: width and height are for the picture of the scene");
    }
    // What the program cannot do just now is the program's to say.
    const Failure minimised = shown.fails("picture_save", {{"file", "minimised.png"}, {"of", "window"}});
    CHECK(minimised.kind == Failure::Kind::refused);
    CHECK(minimised.message == "the window cannot be drawn to right now");
    // The same rules for the file as for the scene, before the program is asked.
    const Failure not_png = shown.fails("picture_save", {{"file", "w.jpg"}, {"of", "window"}});
    CHECK(not_png.kind == Failure::Kind::refused);
    CHECK(not_png.message == "a picture is written to a file whose name ends in .png; got 'w.jpg'");
    CHECK(shown.fails("picture_save", {{"file", "d.png"}, {"of", "screen"}}).kind == Failure::Kind::bad_arguments);
    CHECK(window == "w.png");
    CHECK(scene == "b.png");
}
