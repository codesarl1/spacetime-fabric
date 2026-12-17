// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The panels that explain: the Cross-section panel and the guide.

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

namespace {

// Whether Dear ImGui is showing a tooltip.
bool a_tooltip_is_shown() {
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows) {
        if ((window->Flags & ImGuiWindowFlags_Tooltip) != 0 && window->WasActive && !window->Hidden) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("the Cross-section panel cuts the sheet while it is in sight", "[ui][gpu][window][section]") {
    Application application;
    Session session(*stf::make_scenario("sun-earth-moon"));
    session.pacer().set_paused(true);
    session.focus_on(1);
    session.camera().distance = 2.5e9;
    application.frames(session, 5);

    // Behind the diagnostics, as at the start: no cut is made, and no line drawn on the sheet.
    REQUIRE(in_front("Diagnostics"));
    CHECK_FALSE(session.settings().section.shown);
    CHECK_FALSE(session.section().has_value());

    // In front: the sheet is cut along the line from the heaviest body through the next.
    REQUIRE(application.workspace.show_panel("Cross-section"));
    application.frames(session, 4);
    REQUIRE(in_front("Cross-section"));
    CHECK(session.settings().section.shown);
    REQUIRE(session.section().has_value());
    CHECK(session.section()->through_a == 0);
    CHECK(session.section()->through_b == 1);
    CHECK(session.section()->depth_without.empty());
    check_laid_out("Cross-section");

    // The cut follows what is chosen, with the next picture.
    session.settings().section = {.shown = true, .body_a = 1, .body_b = 2, .without = 2};
    application.frames(session, 2);
    REQUIRE(session.section().has_value());
    CHECK(session.section()->through_a == 1);
    CHECK(session.section()->through_b == 2);
    CHECK(session.section()->without == 2);
    CHECK(session.section()->depth_without.size() == session.section()->along.size());

    // Pointing at the profile shows what each body adds there; pointing elsewhere does not.
    const ImGuiWindow* cross_section = panel("Cross-section");
    REQUIRE(cross_section != nullptr);
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 middle = cross_section->WorkRect.GetCenter();
    io.AddMousePosEvent(middle.x, middle.y + 0.15F * cross_section->WorkRect.GetHeight());
    application.frames(session, 3);
    CHECK(a_tooltip_is_shown());
    const ImVec2 picture = middle_of_the_picture();
    io.AddMousePosEvent(picture.x, picture.y - 150.0F);
    application.frames(session, 3);
    CHECK_FALSE(a_tooltip_is_shown());

    // Without a sheet there is nothing to cut, and the panel offers to show the sheet.
    session.settings().fabric.form = stf::view::FabricForm::lattice;
    application.frames(session, 2);
    CHECK_FALSE(session.section().has_value());
    CHECK(session.settings().section.shown); // still asked for
    press("Cross-section", "Show the sheet");
    application.frames(session, 2);
    CHECK(session.settings().fabric.form == stf::view::FabricForm::sheet);
    CHECK(session.section().has_value());

    // Behind another panel again, the cut is no longer made.
    REQUIRE(application.workspace.show_panel("Bodies"));
    application.frames(session, 3);
    REQUIRE_FALSE(in_front("Cross-section"));
    CHECK_FALSE(session.settings().section.shown);
    CHECK_FALSE(session.section().has_value());
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the guide goes through its steps and puts the view back", "[ui][gpu][window][guide]") {
    Application application;
    Session session(*stf::make_scenario("earth-moon"));
    session.pacer().set_time_warp(3600.0);
    application.frames(session, 4);
    Workspace& workspace = application.workspace;

    // The user's own view, to find again afterwards.
    session.camera().yaw = 2.0;
    session.camera().pitch = 0.8;
    session.camera().distance = 9.0e8;
    session.settings().fabric.transform = stf::DepthTransform::linear;
    session.settings().body_scale = 5.0;
    const stf::view::FabricSettings fabric_before = session.settings().fabric;

    // Not started, the panel says what the guide is and offers to start it.
    CHECK_FALSE(workspace.guide().running());
    REQUIRE(workspace.show_panel("Guide"));
    application.frames(session, 3);
    REQUIRE(in_front("Guide"));
    check_laid_out("Guide");
    CHECK(session.settings().fabric.form == stf::view::FabricForm::sheet); // nothing changed yet
    press("Guide", "Start");
    application.frames(session, 2);
    REQUIRE(workspace.guide().running());
    CHECK(workspace.guide().step() == 0);
    CHECK(session.settings().fabric.form == stf::view::FabricForm::none);
    CHECK(session.settings().body_scale == 5.0);

    // Next and Back go from step to step, each with its scene.
    press("Guide", "Back"); // there is none before the first
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 0);
    press("Guide", "Next");
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 1);
    CHECK(session.settings().fabric.form == stf::view::FabricForm::shells);
    CHECK(session.shell_legend().shown);
    CHECK(session.shell_legend().shells.size() >= 3);
    press("Guide", "Next");
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 2);
    CHECK(session.camera().orthographic);
    CHECK(session.legend().shown);
    check_laid_out("Guide");
    press("Guide", "Next");
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 3);
    CHECK_FALSE(in_front("Cross-section"));

    // The step about the cut brings the Cross-section panel up beside the guide.
    press("Guide", "Next");
    application.frames(session, 4);
    CHECK(workspace.guide().step() == 4);
    CHECK(in_front("Cross-section"));
    CHECK(in_front("Guide"));
    REQUIRE(session.section().has_value());
    CHECK(session.section()->through_a == 0);
    CHECK(session.section()->through_b == 1);

    press("Guide", "Next");
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 5);
    CHECK(session.settings().fabric.plane == stf::view::SheetPlane::across_two_bodies);
    session.camera().pitch = 0.9; // the view may be turned and moved within a step
    session.camera().distance *= 2.0;
    const double distance = session.camera().distance;
    press("Guide", "Next"); // there is none after the last: nothing happens, and the view stays
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 5);
    CHECK(session.camera().pitch == 0.9);
    CHECK(session.camera().distance == distance);
    press("Guide", "Back");
    application.frames(session, 2);
    CHECK(workspace.guide().step() == 4);
    CHECK(application.renderer->error_count() == 0);

    SECTION("leaving puts the view back as it was") {
        press("Guide", "Leave");
        application.frames(session, 2);
        CHECK_FALSE(workspace.guide().running());
        CHECK(session.camera().yaw == 2.0);
        CHECK(session.camera().pitch == 0.8);
        CHECK(session.camera().distance == 9.0e8);
        CHECK_FALSE(session.camera().orthographic);
        CHECK(session.settings().fabric.form == fabric_before.form);
        CHECK(session.settings().fabric.transform == fabric_before.transform);
        CHECK(session.settings().fabric.plane == fabric_before.plane);
        CHECK(session.settings().fabric.flatten == fabric_before.flatten);
        CHECK(session.settings().fabric.depth == fabric_before.depth);
        // And it can be started again.
        press("Guide", "Start");
        application.frames(session, 2);
        CHECK(workspace.guide().running());
        CHECK(workspace.guide().step() == 0);
    }
    SECTION("another scenario loaded on the way is shown the same step, and left with its own view") {
        session.load(*stf::make_scenario("sun-earth-moon"));
        const stf::view::FabricSettings its_own = session.settings().fabric;
        application.frames(session, 3);
        REQUIRE(workspace.guide().running());
        CHECK(workspace.guide().step() == 4);
        CHECK(session.settings().focus_body == 1); // told with the Moon around the Earth
        CHECK(session.settings().section.body_a == 1);
        CHECK(session.settings().section.body_b == 2);
        CHECK(session.settings().fabric.plane == stf::view::SheetPlane::two_bodies);
        press("Guide", "Leave");
        application.frames(session, 2);
        CHECK_FALSE(workspace.guide().running());
        CHECK(session.settings().fabric.plane == its_own.plane);
        CHECK(session.settings().focus_body == 0);
        CHECK(session.simulation().body_count() == 3);
    }
    SECTION("it can be started at any step") {
        press("Guide", "Leave");
        application.frames(session, 2);
        // With another panel in front of the guide's: starting it brings its own forward.
        REQUIRE(workspace.show_panel("Simulation"));
        application.frames(session, 3);
        REQUIRE_FALSE(in_front("Guide"));
        workspace.start_guide(session, 5);
        application.frames(session, 3);
        CHECK(workspace.guide().running());
        CHECK(workspace.guide().step() == 5);
        CHECK(in_front("Guide"));
        workspace.start_guide(session, 99); // beyond the last: the last
        CHECK(workspace.guide().step() == 5);
    }
    CHECK(application.renderer->error_count() == 0);
}
