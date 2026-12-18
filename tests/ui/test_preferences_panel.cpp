// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The Preferences panel.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h> // looking at the panels Dear ImGui has laid out

#include "workspace_support.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.renderers;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.ui;
import stf.view;

using Catch::Matchers::WithinRel;

using stf::ui::Workspace;
using stf::view::Session;
using namespace stf::testing::panels;

TEST_CASE("the Preferences panel asks for what is chosen in it and changes nothing itself",
          "[ui][gpu][window][preferences]") {
    using stf::gfx::GpuApi;
    using stf::gfx::ShaderMath;
    using stf::view::Preferences;
    Application application;
    Session session = session_of("earth-moon");
    application.frames(session, 4);
    Workspace& workspace = application.workspace;

    // What is in use, as the panel finds it: the names are the running program's.
    const std::string kernels_in_use(stf::kernels::active().name);
    const std::string typeface_in_use(stf::ui::current_font());
    Preferences in_use;
    in_use.renderer = STF_TEST_RENDERER;
    in_use.kernels = kernels_in_use;
    in_use.typeface = typeface_in_use;

    // It is reached from the Performance panel, which only says what is in use.
    REQUIRE(workspace.show_panel("Performance"));
    application.frames(session, 3);
    REQUIRE(in_front("Performance"));
    press("Performance", "performance>Preferences...");
    application.frames(session, 3);
    REQUIRE(in_front("Preferences"));
    check_laid_out("Preferences");
    CHECK_FALSE(workspace.take_preferences().has_value()); // nothing was chosen yet

    const auto pick = [&](const char* chooser, std::string_view entry) {
        press("Preferences", std::string("preferences>") + chooser);
        application.frames(session, 2);
        press("##Combo_00", entry); // Dear ImGui's name for the first list that is open
        application.frames(session, 2);
    };

    // The arithmetic of the shaders: all else stays as it is in use, and it is asked once.
    pick("Shader arithmetic", "Exact geometry");
    auto wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    Preferences expected = in_use;
    expected.shader_math = ShaderMath::exact_geometry;
    CHECK(*wanted == expected);
    CHECK_FALSE(workspace.take_preferences().has_value());
    pick("Shader arithmetic", "Fast");
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(wanted->shader_math == ShaderMath::fast);
    // What is in use already is not asked for.
    pick("Shader arithmetic", "Exact");
    CHECK_FALSE(workspace.take_preferences().has_value());
    application.preferences.shader_math = ShaderMath::fast; // the application has answered
    application.frames(session, 2);
    pick("Shader arithmetic", "Fast");
    CHECK_FALSE(workspace.take_preferences().has_value());
    pick("Shader arithmetic", "Exact");
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(wanted->shader_math == ShaderMath::exact);
    application.preferences.shader_math = ShaderMath::exact;
    application.frames(session, 2);

    // The inner loops: asked for, and not changed by the panel.
    REQUIRE(stf::kernels::available().size() >= 2);
    const std::string other_kernels(
        stf::kernels::available()[kernels_in_use == stf::kernels::available()[0].name ? 1 : 0].name);
    pick("Kernels", other_kernels);
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    expected = in_use;
    expected.kernels = other_kernels;
    CHECK(*wanted == expected);
    CHECK(stf::kernels::active().name == kernels_in_use);

    // The typeface, by what it is called, where the build has more than one (with one, the
    // "other" is that one).
    const auto fonts = stf::ui::font_names();
    const std::string_view other_typeface = fonts.size() >= 2 ? fonts[typeface_in_use == fonts[0] ? 1 : 0] : fonts[0];
    if (fonts.size() >= 2) {
        pick("Typeface", stf::ui::font_title(other_typeface));
        wanted = workspace.take_preferences();
        REQUIRE(wanted.has_value());
        expected = in_use;
        expected.typeface = std::string(other_typeface);
        CHECK(*wanted == expected);
    }
    CHECK(stf::ui::current_font() == typeface_in_use);

    // Whether pictures wait for the display.
    press("Preferences", "preferences>In step with the display");
    application.frames(session, 2);
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    expected = in_use;
    expected.vsync = false;
    CHECK(*wanted == expected);
    application.preferences.vsync = false;
    application.frames(session, 2);
    press("Preferences", "preferences>In step with the display");
    application.frames(session, 2);
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(wanted->vsync);
    application.preferences.vsync = true;
    application.frames(session, 2);

    // The most pictures a second: one of the usual limits, and none again.
    pick("Frame rate limit", "60 a second");
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    expected = in_use;
    expected.frame_limit = 60;
    CHECK(*wanted == expected);
    application.preferences.frame_limit = 60;
    application.frames(session, 2);
    pick("Frame rate limit", "60 a second"); // which it is
    CHECK_FALSE(workspace.take_preferences().has_value());
    pick("Frame rate limit", "None");
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(wanted->frame_limit == 0);
    application.preferences.frame_limit = 0;
    application.frames(session, 2);

    // The graphics interface: one of this machine's by name, or whichever is best, where there
    // are two or more. Each is offered once, whatever number of devices offer it.
    REQUIRE_FALSE(application.adapters.empty());
    const stf::gfx::AdapterInfo& adapter = application.renderer->adapter();
    const std::string entry(stf::gfx::to_string(adapter.api));
    std::vector<GpuApi> apis;
    for (const stf::gfx::AdapterInfo& one : application.adapters) {
        if (!std::ranges::contains(apis, one.api)) {
            apis.push_back(one.api);
        }
    }
    if (apis.size() >= 2) {
        pick("GPU API", entry);
        wanted = workspace.take_preferences();
        REQUIRE(wanted.has_value());
        expected = in_use;
        expected.gpu_api = adapter.api;
        CHECK(*wanted == expected);
        pick("GPU API", "Automatic"); // which it is
        CHECK_FALSE(workspace.take_preferences().has_value());
        application.preferences.gpu_api = adapter.api;
        application.frames(session, 2);
        pick("GPU API", entry); // which it is now
        CHECK_FALSE(workspace.take_preferences().has_value());
        pick("GPU API", "Automatic");
        wanted = workspace.take_preferences();
        REQUIRE(wanted.has_value());
        CHECK(wanted->gpu_api == GpuApi::automatic);
        application.preferences.gpu_api = GpuApi::automatic;
        application.frames(session, 2);
    }

    // Another rendering library, where the build has one.
    const auto renderers = stf::gfx::renderer_names();
    if (renderers.size() >= 2) {
        pick("Renderer", STF_TEST_RENDERER);
        CHECK_FALSE(workspace.take_preferences().has_value());
        const std::string_view other = renderers[renderers[0] == STF_TEST_RENDERER ? 1 : 0];
        pick("Renderer", other);
        wanted = workspace.take_preferences();
        REQUIRE(wanted.has_value());
        expected = in_use;
        expected.renderer = std::string(other);
        CHECK(*wanted == expected);
    }

    // Back to the program's own choices: nothing to go back to while they are in use (with
    // none named, the names in use count as the program's)...
    press("Preferences", "Defaults");
    application.frames(session, 2);
    CHECK_FALSE(workspace.take_preferences().has_value());
    // ...and all of it at once when they are not.
    application.preferences.shader_math = ShaderMath::exact_geometry;
    application.preferences.vsync = false;
    application.preferences.frame_limit = 144;
    application.preferences.gpu_api = adapter.api;
    application.frames(session, 2);
    press("Preferences", "Defaults");
    application.frames(session, 2);
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(*wanted == in_use);
    // Where the program's own choices are named, they are what is gone back to.
    application.preferences = Preferences{};
    application.default_preferences = {.renderer = std::string(renderers.back()),
                                       .shader_math = ShaderMath::fast,
                                       .kernels = other_kernels,
                                       .typeface = std::string(other_typeface)};
    application.preferences_file = "/somewhere/preferences.ini";
    application.frames(session, 2);
    press("Preferences", "Defaults");
    application.frames(session, 2);
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(*wanted == application.default_preferences);
    check_laid_out("Preferences");

    // The panel is one of the workspace's: it can be closed and asked for again.
    close_with_its_cross("Preferences");
    application.frames(session, 3);
    CHECK_FALSE(in_front("Preferences"));
    REQUIRE(workspace.show_panel("preferences"));
    application.frames(session, 3);
    CHECK(in_front("Preferences"));
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the Preferences panel says what compiled shaders are kept, and deletes them when asked",
          "[ui][gpu][window][preferences]") {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / std::format("stf-panel-shaders-{}", STF_TEST_RENDERER);
    fs::remove_all(folder);
    fs::create_directories(folder);
    for (const std::string_view name : {"0123456789abcdef.shader", "fedcba9876543210.shader", "notes.txt"}) {
        std::ofstream(folder / name) << "kept";
    }
    Application application;
    application.shader_cache = folder;
    Session session = session_of("earth-moon");
    application.frames(session, 3);
    REQUIRE(application.workspace.show_panel("Preferences"));
    application.frames(session, 3);
    REQUIRE(in_front("Preferences"));

    press("Preferences", "preferences>Delete");
    application.frames(session, 2);
    CHECK(stf::gfx::kept_shaders(folder).files == 0);
    CHECK(fs::exists(folder / "notes.txt"));                           // what is not a compiled shader stays
    CHECK_FALSE(application.workspace.take_preferences().has_value()); // no preference changes
    check_laid_out("Preferences");
    CHECK(application.renderer->error_count() == 0);

    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

TEST_CASE("the Preferences panel asks for what the mouse is to do", "[ui][gpu][window][preferences][mouse]") {
    using stf::view::Drag;
    Application application;
    Session session = session_of("earth-moon");
    application.frames(session, 3);
    Workspace& workspace = application.workspace;
    REQUIRE(workspace.show_panel("Preferences"));
    application.frames(session, 3);
    REQUIRE(in_front("Preferences"));
    const auto pick = [&](const char* chooser, std::string_view entry) {
        press("Preferences", std::string("preferences>") + chooser);
        application.frames(session, 2);
        press("##Combo_00", entry);
        application.frames(session, 2);
    };

    pick("Left drag", "Move");
    auto wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    stf::view::MouseControls expected;
    expected.left = Drag::move;
    CHECK(wanted->controls == expected);

    pick("Shift + drag", "As without Shift");
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    CHECK(wanted->controls.shift == Drag::nothing);
    CHECK(wanted->controls.left == Drag::turn); // the application had not taken the first yet

    application.preferences.controls.middle = Drag::zoom; // as the application has it
    application.frames(session, 2);
    press("Preferences", "preferences>Invert zoom");
    application.frames(session, 2);
    wanted = workspace.take_preferences();
    REQUIRE(wanted.has_value());
    expected = {};
    expected.middle = Drag::zoom;
    expected.invert_zoom = true;
    CHECK(wanted->controls == expected);
    check_laid_out("Preferences");
    CHECK(application.renderer->error_count() == 0);
}
