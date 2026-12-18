// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the tests of the panels share: a window with a renderer and a workspace in it,
// frames drawn with input, and what the panels show read back.
//
// It includes and imports what it needs.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h> // looking at the panels Dear ImGui has laid out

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

namespace stf::testing::panels {

// The application without its command line: a window, a Dear ImGui context, a renderer and
// the workspace, for the length of a test. Members are destroyed in the reverse order, as
// they must be.
struct Application {
    static constexpr int units_wide = 1280; // the window's size in ImGui's units
    static constexpr int units_high = 800;

    struct Window {
        Window() {
            REQUIRE(glfwInit() == GLFW_TRUE);
            glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
            // Shown without being given the focus: a test must not take the keyboard from whatever a
            // person is doing meanwhile (on macOS a focused window brings its program to the front).
            glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
            glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
            handle = glfwCreateWindow(units_wide, units_high, "Spacetime Fabric interface test", nullptr, nullptr);
            REQUIRE(handle != nullptr);
            ImGui::CreateContext();
            ImGui::GetIO().IniFilename = nullptr;
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
            stf::ui::apply_style(1.0F);
            glfwGetFramebufferSize(handle, &width, &height);
        }
        ~Window() {
            ImGui::DestroyContext();
            glfwDestroyWindow(handle);
            glfwTerminate();
        }
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        GLFWwindow* handle = nullptr;
        int width = 0; // in pixels
        int height = 0;
    };

    Application() {
        auto created = stf::gfx::create_renderer(STF_TEST_RENDERER, window.handle);
        REQUIRE(created.has_value());
        renderer = std::move(*created);
        // Ready to draw the scene from the first frame, as in a run of the program of so many
        // frames: until then the viewport shows how far the renderer has got instead.
        renderer->finish_preparing();
        adapters = stf::gfx::list_adapters(STF_TEST_RENDERER);
    }

    /// Runs the application's frame `count` times: the session advances a sixtieth of a second
    /// and the whole interface is described and drawn.
    void frames(Session& session, int count) {
        ImGuiIO& io = ImGui::GetIO();
        int drawn = 0;
        for (int attempt = 0; attempt < 50 * count && drawn < count; ++attempt) {
            glfwPollEvents();
            if (!renderer->begin_frame(static_cast<std::uint32_t>(window.width),
                                       static_cast<std::uint32_t>(window.height))) {
                continue; // the window's first picture may not be ready yet
            }
            io.DisplaySize = ImVec2(units_wide, units_high);
            io.DisplayFramebufferScale =
                ImVec2(static_cast<float>(window.width) / units_wide, static_cast<float>(window.height) / units_high);
            io.DeltaTime = 1.0F / 60.0F;
            session.update(1.0 / 60.0);
            renderer->begin_ui();
            ImGui::NewFrame();
            workspace.draw(session, *renderer,
                           {.frame_seconds = 1.0 / 60.0,
                            .physics_seconds = 0.002,
                            .adapters = adapters,
                            .renderers = stf::gfx::renderer_names(),
                            .preferences = preferences,
                            .default_preferences = default_preferences,
                            .preferences_file = preferences_file,
                            .shader_cache = shader_cache});
            ImGui::Render();
            renderer->end_frame();
            ++drawn;
        }
        REQUIRE(drawn == count);
    }

    Window window;
    std::unique_ptr<stf::gfx::Renderer> renderer;
    std::vector<stf::gfx::AdapterInfo> adapters;
    stf::view::Preferences preferences;         // what the workspace is told is in use
    stf::view::Preferences default_preferences; // and what the program's own choices are
    std::string preferences_file;
    std::filesystem::path shader_cache; // where compiled shaders are kept, as the panel is told
    Workspace workspace;
};

inline const ImGuiWindow* panel(std::string_view name) {
    return ImGui::FindWindowByName(std::string(name).c_str());
}

// The panel exists and Dear ImGui could measure what is in it. A size that is not a number
// means some widget was given one, and converting it to pixels is undefined behaviour.
inline void check_laid_out(std::string_view name) {
    CAPTURE(name);
    const ImGuiWindow* window = panel(name);
    REQUIRE(window != nullptr);
    CHECK(std::isfinite(window->ContentSize.x));
    CHECK(std::isfinite(window->ContentSize.y));
    CHECK(std::isfinite(window->ContentSizeIdeal.x));
    CHECK(std::isfinite(window->ContentSizeIdeal.y));
    CHECK(std::isfinite(window->DC.CursorMaxPos.x));
    CHECK(std::isfinite(window->DC.CursorMaxPos.y));
    CHECK(std::isfinite(window->DC.IdealMaxPos.x));
    CHECK(std::isfinite(window->DC.IdealMaxPos.y));
}

inline bool in_front(std::string_view name) {
    const ImGuiWindow* window = panel(name);
    return window != nullptr && window->DockIsActive && window->DockTabIsVisible;
}

// Presses a button or ticks a checkbox of a panel, by its label, as a click on it would: the
// item acts when the next frame comes to it. (Dear ImGui's own way in for automation.) An
// item inside a table of the panel is "table>label": Dear ImGui knows it by both.
inline void press(std::string_view panel_name, std::string_view label) {
    ImGuiWindow* window = ImGui::FindWindowByName(std::string(panel_name).c_str());
    REQUIRE(window != nullptr);
    const std::size_t split = label.find('>');
    if (split == std::string_view::npos) {
        ImGui::ActivateItemByID(window->GetID(label.data(), label.data() + label.size()));
    } else {
        const ImGuiID table = window->GetID(label.data(), label.data() + split);
        ImGui::ActivateItemByID(ImGui::GetIDWithSeed(label.data() + split + 1, label.data() + label.size(), table));
    }
}

// Closes a panel as a click on the cross of its tab does. The panel has to be in front, where
// its tab shows the cross.
inline void close_with_its_cross(std::string_view panel_name) {
    const ImGuiWindow* window = panel(panel_name);
    REQUIRE(window != nullptr);
    REQUIRE(window->DockTabIsVisible);
    ImGui::ActivateItemByID(ImGui::GetIDWithSeed("#CLOSE", nullptr, window->ID));
}

// The middle of the picture in the viewport panel, in Dear ImGui's units.
inline ImVec2 middle_of_the_picture() {
    const ImGuiWindow* viewport = panel("Viewport");
    REQUIRE(viewport != nullptr);
    return viewport->WorkRect.GetCenter();
}

// A session that has some past to show: a month a second.
inline Session session_of(std::string_view scenario) {
    Session session(*stf::make_scenario(scenario));
    session.pacer().set_time_warp(30.0 * 86'400.0);
    return session;
}

} // namespace stf::testing::panels
