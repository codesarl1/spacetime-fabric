// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <Eigen/Core>
#include <GLFW/glfw3.h>
#include <imgui.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>

#include "renderer_under_test.hpp"

import stf.core;
import stf.gfx;
import stf.renderers;

using stf::Vec3;
using stf::gfx::Color;

namespace {

// A window with a Dear ImGui context, as the application sets them up, for the length of a test.
struct WindowFixture {
    WindowFixture() {
        REQUIRE(glfwInit() == GLFW_TRUE);
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        // Shown without being given the focus: a test must not take the keyboard from whatever a
        // person is doing meanwhile (on macOS a focused window brings its program to the front).
        glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
        window = glfwCreateWindow(units_wide, units_high, "Spacetime Fabric renderer test", nullptr, nullptr);
        REQUIRE(window != nullptr);
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        glfwGetFramebufferSize(window, &width, &height);
        density = static_cast<float>(width) / static_cast<float>(units_wide);
    }
    ~WindowFixture() {
        ImGui::DestroyContext();
        glfwDestroyWindow(window);
        glfwTerminate();
    }
    WindowFixture(const WindowFixture&) = delete;
    WindowFixture& operator=(const WindowFixture&) = delete;

    static constexpr int units_wide = 400; // the window's size in ImGui's units
    static constexpr int units_high = 300;
    GLFWwindow* window = nullptr;
    int width = 0; // its size in pixels
    int height = 0;
    float density = 1.0F; // pixels per unit
};

bool near_color(std::span<const std::uint8_t, 4> pixel, int r, int g, int b, int tolerance = 6) {
    return std::abs(int{pixel[0]} - r) <= tolerance && std::abs(int{pixel[1]} - g) <= tolerance &&
           std::abs(int{pixel[2]} - b) <= tolerance;
}

} // namespace

// The scene is drawn into its own picture, which the renderer then copies into the user
// interface where the interface asks, in the middle of ImGui's drawing.
TEST_CASE("the scene picture appears in the window where the interface puts it", STF_RENDERER_TAG "[gpu][window]") {
    WindowFixture fixture;
    auto created = stf::gfx::create_renderer(STF_TEST_RENDERER, fixture.window);
    INFO((created ? std::string() : created.error()));
    REQUIRE(created.has_value());
    const std::unique_ptr<stf::gfx::Renderer> renderer = std::move(*created);

    // The scene: a red glowing ball on blue, for a panel of 200 x 100 units.
    stf::gfx::OrbitCamera camera;
    camera.distance = 1.0e6;
    stf::gfx::SceneFrame scene;
    const auto scene_width = static_cast<std::uint32_t>(std::lround(200.0F * fixture.density));
    const auto scene_height = static_cast<std::uint32_t>(std::lround(100.0F * fixture.density));
    stf::gfx::SceneBuilder builder(scene, camera, scene_width, scene_height);
    scene.background = Color{0.0F, 0.0F, 1.0F, 1.0F};
    // 40 units in radius on screen.
    const double unit = double{fixture.density} * camera.metres_per_pixel(camera.distance, scene_height);
    builder.add_sphere(camera.focus, 40.0 * unit, Color{1.0F, 0.0F, 0.0F, 1.0F}, true);
    // And a small yellow one 60 units to the left of its middle and 25 up, so that the picture
    // has a top and a left.
    builder.add_sphere(camera.focus - 60.0 * unit * camera.right() + 25.0 * unit * camera.up(), 8.0 * unit,
                       Color{1.0F, 1.0F, 0.0F, 1.0F}, true);

    ImGuiIO& io = ImGui::GetIO();
    bool drawn = false;
    for (int attempt = 0; attempt < 50 && !drawn; ++attempt) {
        glfwPollEvents();
        if (!renderer->begin_frame(static_cast<std::uint32_t>(fixture.width),
                                   static_cast<std::uint32_t>(fixture.height))) {
            continue; // the window's first picture may not be ready yet
        }
        io.DisplaySize = ImVec2(WindowFixture::units_wide, WindowFixture::units_high);
        io.DisplayFramebufferScale = ImVec2(fixture.density, fixture.density);
        io.DeltaTime = 1.0F / 60.0F;
        renderer->begin_ui();
        ImGui::NewFrame();

        // One green ImGui window over everything; the scene in the middle of it; then a white
        // rectangle drawn after the scene, which must end up on top of it.
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 255, 0, 255));
        ImGui::Begin("host", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        renderer->render_scene(scene);
        renderer->show_scene(100.0F, 100.0F, 300.0F, 200.0F);
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(180.0F, 140.0F), ImVec2(220.0F, 160.0F),
                                                  IM_COL32(255, 255, 255, 255));
        ImGui::End();
        ImGui::PopStyleColor();

        ImGui::Render();
        renderer->end_frame();
        drawn = true;
    }
    REQUIRE(drawn);

    const auto picture = renderer->read_window();
    INFO((picture ? std::string() : picture.error()));
    REQUIRE(picture.has_value());
    CHECK(picture->width == static_cast<std::uint32_t>(fixture.width));
    CHECK(picture->height == static_cast<std::uint32_t>(fixture.height));
    const auto at = [&](float x, float y) {
        return picture->pixel(static_cast<std::uint32_t>(x * fixture.density),
                              static_cast<std::uint32_t>(y * fixture.density));
    };

    CHECK(near_color(at(50.0F, 50.0F), 0, 255, 0)); // the interface, outside the scene
    CHECK(near_color(at(350.0F, 250.0F), 0, 255, 0));
    CHECK(near_color(at(110.0F, 110.0F), 0, 0, 255)); // the scene's background, top left of the panel
    CHECK(near_color(at(290.0F, 190.0F), 0, 0, 255)); // and bottom right
    CHECK(near_color(at(95.0F, 150.0F), 0, 255, 0));  // just outside its left edge
    CHECK(near_color(at(305.0F, 150.0F), 0, 255, 0)); // and its right edge
    CHECK(near_color(at(200.0F, 95.0F), 0, 255, 0));  // above
    CHECK(near_color(at(200.0F, 205.0F), 0, 255, 0)); // below
    CHECK(at(200.0F, 120.0F)[0] > 120);               // the ball, above the white rectangle
    CHECK(at(200.0F, 120.0F)[2] < 60);
    CHECK(at(170.0F, 150.0F)[0] > 120);                   // and left of it
    CHECK(near_color(at(200.0F, 150.0F), 255, 255, 255)); // what was drawn after the scene is on top
    CHECK(near_color(at(245.0F, 150.0F), 0, 0, 255));     // right of the ball: background again
    CHECK(at(140.0F, 125.0F)[0] > 120);                   // the small ball, up and to the left
    CHECK(at(140.0F, 125.0F)[1] > 120);
    CHECK(at(140.0F, 125.0F)[2] < 60);
    CHECK(near_color(at(260.0F, 125.0F), 0, 0, 255)); // and only there: the picture is not mirrored,
    CHECK(near_color(at(140.0F, 175.0F), 0, 0, 255)); // not upside down,
    CHECK(near_color(at(260.0F, 175.0F), 0, 0, 255)); // and not turned
    CHECK(renderer->error_count() == 0);
}

// Dear ImGui keeps what it draws inside the window or child it belongs to by giving every
// batch of triangles a rectangle, outside of which the renderer may draw nothing of it.
TEST_CASE("the interface is cut off where it says it ends", STF_RENDERER_TAG "[gpu][window]") {
    WindowFixture fixture;
    auto created = stf::gfx::create_renderer(STF_TEST_RENDERER, fixture.window);
    INFO((created ? std::string() : created.error()));
    REQUIRE(created.has_value());
    const std::unique_ptr<stf::gfx::Renderer> renderer = std::move(*created);

    ImGuiIO& io = ImGui::GetIO();
    bool drawn = false;
    for (int attempt = 0; attempt < 50 && !drawn; ++attempt) {
        glfwPollEvents();
        if (!renderer->begin_frame(static_cast<std::uint32_t>(fixture.width),
                                   static_cast<std::uint32_t>(fixture.height))) {
            continue;
        }
        io.DisplaySize = ImVec2(WindowFixture::units_wide, WindowFixture::units_high);
        io.DisplayFramebufferScale = ImVec2(fixture.density, fixture.density);
        io.DeltaTime = 1.0F / 60.0F;
        renderer->begin_ui();
        ImGui::NewFrame();

        // A green window over everything, and in it a child of 100 x 60 units, into which a
        // red rectangle as large as the whole window is drawn.
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 255, 0, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
        ImGui::Begin("host", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetCursorPos(ImVec2(100.0F, 100.0F));
        ImGui::BeginChild("inner", ImVec2(100.0F, 60.0F));
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0.0F, 0.0F), io.DisplaySize, IM_COL32(255, 0, 0, 255));
        ImGui::EndChild();
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();

        ImGui::Render();
        renderer->end_frame();
        drawn = true;
    }
    REQUIRE(drawn);

    const auto picture = renderer->read_window();
    INFO((picture ? std::string() : picture.error()));
    REQUIRE(picture.has_value());
    const auto at = [&](float x, float y) {
        return picture->pixel(static_cast<std::uint32_t>(x * fixture.density),
                              static_cast<std::uint32_t>(y * fixture.density));
    };
    CHECK(near_color(at(150.0F, 130.0F), 255, 0, 0)); // inside the child
    CHECK(near_color(at(104.0F, 104.0F), 255, 0, 0));
    CHECK(near_color(at(196.0F, 156.0F), 255, 0, 0));
    CHECK(near_color(at(95.0F, 130.0F), 0, 255, 0));  // left of it: the window it is in
    CHECK(near_color(at(205.0F, 130.0F), 0, 255, 0)); // right of it
    CHECK(near_color(at(150.0F, 95.0F), 0, 255, 0));  // above
    CHECK(near_color(at(150.0F, 165.0F), 0, 255, 0)); // below
    CHECK(near_color(at(20.0F, 20.0F), 0, 255, 0));
    CHECK(near_color(at(380.0F, 280.0F), 0, 255, 0));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the scene picture is clipped like the panel it is in, and follows its size",
          STF_RENDERER_TAG "[gpu][window]") {
    WindowFixture fixture;
    auto created = stf::gfx::create_renderer(STF_TEST_RENDERER, fixture.window);
    REQUIRE(created.has_value());
    const std::unique_ptr<stf::gfx::Renderer> renderer = std::move(*created);

    stf::gfx::OrbitCamera camera;
    stf::gfx::SceneFrame scene;
    ImGuiIO& io = ImGui::GetIO();

    // Three frames with the scene at different sizes: its textures are made anew each time.
    int frames = 0;
    for (int attempt = 0; attempt < 60 && frames < 3; ++attempt) {
        glfwPollEvents();
        if (!renderer->begin_frame(static_cast<std::uint32_t>(fixture.width),
                                   static_cast<std::uint32_t>(fixture.height))) {
            continue;
        }
        io.DisplaySize = ImVec2(WindowFixture::units_wide, WindowFixture::units_high);
        io.DisplayFramebufferScale = ImVec2(fixture.density, fixture.density);
        io.DeltaTime = 1.0F / 60.0F;
        renderer->begin_ui();
        ImGui::NewFrame();

        // A small ImGui window; the scene is asked to cover far more than the window shows.
        ImGui::SetNextWindowPos(ImVec2(100.0F, 100.0F));
        ImGui::SetNextWindowSize(ImVec2(100.0F, 100.0F));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
        ImGui::Begin("panel", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        const stf::gfx::SceneBuilder builder(scene, camera, static_cast<std::uint32_t>(64 + 40 * frames), 48);
        scene.background = Color{0.0F, 0.0F, 1.0F, 1.0F};
        renderer->render_scene(scene);
        renderer->show_scene(-50.0F, -50.0F, 450.0F, 350.0F); // larger than the whole window
        ImGui::End();
        ImGui::PopStyleVar(2);

        ImGui::Render();
        renderer->end_frame();
        ++frames;
    }
    REQUIRE(frames == 3);

    const auto picture = renderer->read_window();
    REQUIRE(picture.has_value());
    const auto at = [&](float x, float y) {
        return picture->pixel(static_cast<std::uint32_t>(x * fixture.density),
                              static_cast<std::uint32_t>(y * fixture.density));
    };
    CHECK(near_color(at(150.0F, 150.0F), 0, 0, 255)); // inside the panel: the scene
    CHECK(near_color(at(105.0F, 105.0F), 0, 0, 255));
    CHECK(near_color(at(195.0F, 195.0F), 0, 0, 255));
    CHECK_FALSE(near_color(at(90.0F, 150.0F), 0, 0, 255, 60)); // outside it: not the scene
    CHECK_FALSE(near_color(at(210.0F, 150.0F), 0, 0, 255, 60));
    CHECK_FALSE(near_color(at(150.0F, 90.0F), 0, 0, 255, 60));
    CHECK_FALSE(near_color(at(150.0F, 210.0F), 0, 0, 255, 60));
    CHECK_FALSE(near_color(at(20.0F, 20.0F), 0, 0, 255, 60));
    CHECK(renderer->error_count() == 0);
}
