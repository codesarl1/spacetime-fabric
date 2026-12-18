// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The workspace: its panels, what they show, and its typefaces.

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

TEST_CASE("the workspace knows its panels by name", "[ui][gpu][window]") {
    Application application;
    const auto names = Workspace::panel_names();
    REQUIRE(names.size() == 12);
    for (const std::string_view name : names) {
        CAPTURE(name);
        CHECK(application.workspace.show_panel(name));
        CHECK(std::ranges::count(names, name) == 1); // each once
    }
    CHECK(std::ranges::count(names, std::string_view("What if")) == 1);
    CHECK(std::ranges::count(names, std::string_view("Guide")) == 1);
    CHECK(std::ranges::count(names, std::string_view("Graph")) == 1);
    CHECK(application.workspace.show_panel("diagnostics")); // letter case does not matter
    CHECK(application.workspace.show_panel("BODIES"));
    CHECK(application.workspace.show_panel("cross-section"));
    CHECK(application.workspace.show_panel("guide"));
    CHECK(application.workspace.show_panel("What if"));
    CHECK(application.workspace.show_panel("what-if")); // a hyphen stands for a space
    CHECK(application.workspace.show_panel("CROSS SECTION"));
    CHECK_FALSE(application.workspace.show_panel("whatif"));
    CHECK_FALSE(application.workspace.show_panel("what-if "));
    CHECK(Workspace::same_panel_name("What if", "what-IF"));
    CHECK_FALSE(Workspace::same_panel_name("What if", "What"));
    CHECK_FALSE(application.workspace.guide().running());      // showing its panel does not start it
    CHECK_FALSE(application.workspace.show_panel("Viewport")); // not a panel: always there
    CHECK_FALSE(application.workspace.show_panel("Diagnostic"));
    CHECK_FALSE(application.workspace.show_panel(""));
    CHECK_FALSE(application.workspace.wants_to_quit());
    CHECK_FALSE(application.workspace.take_preferences().has_value());
}

TEST_CASE("the About window shows the credits, and is opened and closed by name", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("earth-moon");
    application.frames(session, 3);
    CHECK(application.workspace.panel_open("About") == false); // closed until asked for
    CHECK(std::ranges::count(Workspace::panel_names(), std::string_view("About Spacetime Fabric")) == 0);

    REQUIRE(application.workspace.show_panel("about"));
    application.frames(session, 3);
    CHECK(application.workspace.panel_open("About Spacetime Fabric") == true);
    REQUIRE(panel("About Spacetime Fabric") != nullptr);
    CHECK(panel("About Spacetime Fabric")->Active);
    CHECK_FALSE(panel("About Spacetime Fabric")->DockIsActive); // a window of its own, over the layout
    CHECK(panel("About Spacetime Fabric")->ContentSize.y > 100.0F);

    // Each of its tabs, the credits and references laid out from their Markdown.
    for (const std::string_view tab : {"References", "Open-source licences", "Licence", "Credits"}) {
        CAPTURE(tab);
        press("About Spacetime Fabric", std::format("about>{}", tab));
        application.frames(session, 2);
        check_laid_out("About Spacetime Fabric");
    }

    REQUIRE(application.workspace.hide_panel("About"));
    application.frames(session, 2);
    CHECK_FALSE(panel("About Spacetime Fabric")->Active);
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("a fresh workspace shows the viewport with the most used panels in front", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("earth-moon");
    application.frames(session, 5);

    REQUIRE(panel("Viewport") != nullptr);
    CHECK(panel("Viewport")->DockIsActive);
    for (const std::string_view name : Workspace::panel_names()) {
        CAPTURE(name);
        REQUIRE(panel(name) != nullptr);
        CHECK(panel(name)->DockIsActive); // docked, not floating about
    }
    CHECK(in_front("Simulation"));
    CHECK(in_front("View"));
    CHECK(in_front("Diagnostics"));
    CHECK_FALSE(in_front("Physics"));
    CHECK_FALSE(in_front("Fabric"));
    CHECK_FALSE(in_front("Bodies"));
    CHECK_FALSE(in_front("Performance"));
    CHECK_FALSE(in_front("Cross-section"));
    CHECK_FALSE(in_front("Guide"));
    CHECK_FALSE(in_front("What if"));
    CHECK_FALSE(in_front("Preferences"));
    CHECK(panel("Preferences")->DockId == panel("Performance")->DockId);
    // The guide shares the place of the Simulation panel, and the cross-section that of the
    // diagnostics: either can be read with the picture and the other in sight.
    CHECK(panel("Guide")->DockId == panel("Simulation")->DockId);
    CHECK(panel("What if")->DockId == panel("Simulation")->DockId);
    CHECK(panel("Cross-section")->DockId == panel("Diagnostics")->DockId);
    CHECK(panel("Guide")->DockId != panel("Cross-section")->DockId);

    // The viewport is the largest thing in the window.
    CHECK(panel("Viewport")->Size.x > 0.6F * Application::units_wide);
    CHECK(panel("Viewport")->Size.y > 0.6F * Application::units_high);
    CHECK(application.renderer->error_count() == 0);

    SECTION("a panel asked for comes to the front of its place, and the others stay") {
        CHECK(application.workspace.show_panel("Bodies"));
        application.frames(session, 3);
        CHECK(in_front("Bodies"));
        CHECK_FALSE(in_front("Diagnostics"));
        CHECK(in_front("Simulation"));
        CHECK(in_front("View"));

        CHECK(application.workspace.show_panel("fabric"));
        CHECK(application.workspace.show_panel("physics"));
        application.frames(session, 3);
        CHECK(in_front("Fabric"));
        CHECK(in_front("Physics"));
        CHECK(in_front("Bodies"));
    }
    SECTION("resetting the layout puts the usual panels back in front") {
        CHECK(application.workspace.show_panel("Performance"));
        CHECK(application.workspace.show_panel("Fabric"));
        application.frames(session, 3);
        REQUIRE(in_front("Performance"));
        application.workspace.reset_layout();
        application.frames(session, 4);
        CHECK(in_front("Diagnostics"));
        CHECK(in_front("View"));
        CHECK(in_front("Simulation"));
    }
}

TEST_CASE("every panel can be drawn for every scenario", "[ui][gpu][window]") {
    // Each panel in turn is brought to the front, so that its contents are really described
    // and drawn, with the sanitizers watching in the builds that have them.
    const std::string_view scenario =
        GENERATE("earth-moon", "sun-earth-moon", "solar-system", "ulysses", "sgr-a-star", "alpha-centauri", "proxima",
                 "hulse-taylor", "double-pulsar", "gaia-bh1", "cygnus-x1", "oj-287");
    CAPTURE(scenario);
    Application application;
    // At the pace that suits each: a month a second would be 8000 orbits of a pulsar a frame.
    Session session(*stf::make_scenario(scenario));
    application.frames(session, 3);

    for (const std::string_view name : Workspace::panel_names()) {
        CAPTURE(name);
        REQUIRE(application.workspace.show_panel(name));
        application.frames(session, 3);
        CHECK(in_front(name));
        check_laid_out(name);
        // Something is in it.
        CHECK(panel(name)->ContentSize.x > 50.0F);
        CHECK(panel(name)->ContentSize.y > 50.0F);
    }
    check_laid_out("Viewport");
    CHECK(session.simulation().steps_taken() > 0);
    CHECK(session.last_update().converged);
    CHECK(application.renderer->error_count() == 0);

    // The shells instead of the sheet: every scenario has some in the view it is first shown
    // in, and its Fabric panel lists them.
    session.settings().fabric.form = stf::view::FabricForm::shells;
    REQUIRE(application.workspace.show_panel("Fabric"));
    application.frames(session, 3);
    CHECK(session.shell_legend().shown);
    CHECK(session.shell_legend().shells.size() >= 2);
    REQUIRE(session.shells().has_value());
    CHECK(session.shells()->levels.size() == session.shell_legend().shells.size());
    CHECK_FALSE(session.shells()->regions.front().surfaces.positions.empty());
    check_laid_out("Fabric");
    check_laid_out("Viewport");
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the panels follow the state of the session, whatever it is", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("sun-earth-moon");
    const auto draw_all = [&] {
        for (const std::string_view name : Workspace::panel_names()) {
            REQUIRE(application.workspace.show_panel(name));
            application.frames(session, 2);
            check_laid_out(name);
        }
        CHECK(application.renderer->error_count() == 0);
    };

    SECTION("before any step has been taken") {
        session.pacer().set_paused(true);
        draw_all();
        CHECK(session.simulation().steps_taken() == 0);
    }
    SECTION("Newton's gravity") {
        session.simulation().set_model(stf::GravityModel::newtonian);
        draw_all();
    }
    SECTION("a theory of gravity that is not general relativity") {
        session.simulation().set_ppn({.beta = 1.3, .gamma = 0.6});
        draw_all();
        CHECK(session.simulation().ppn() == stf::PpnParameters{.beta = 1.3, .gamma = 0.6}); // drawing changes nothing
    }
    SECTION("no orbit chosen, or a body around itself") {
        session.settings().orbit_body = stf::view::barycenter;
        session.settings().orbit_around = stf::view::barycenter;
        draw_all();
        session.settings().orbit_body = 1;
        session.settings().orbit_around = 1;
        draw_all();
    }
    SECTION("the camera following the barycentre") {
        session.focus_on(stf::view::barycenter);
        draw_all();
    }
    SECTION("the sheet in its other forms, and off") {
        stf::view::FabricSettings& fabric = session.settings().fabric;
        fabric.transform = stf::DepthTransform::linear;
        fabric.frame = stf::view::FieldFrame::barycentric;
        fabric.plane = stf::view::SheetPlane::two_bodies;
        fabric.flatten = false;
        draw_all();
        fabric.plane = stf::view::SheetPlane::across_two_bodies;
        fabric.plane_body_a = 1;
        fabric.plane_body_b = 2;
        draw_all();
        fabric.depth = 0.0; // a flat map
        draw_all();
        fabric.form = stf::view::FabricForm::none;
        draw_all();
    }
    SECTION("a cut through bodies that are not there, or through none") {
        stf::view::SectionSettings& cut = session.settings().section;
        cut = {.shown = true, .body_a = 7, .body_b = -1, .without = 12};
        draw_all();
        cut = {.shown = true, .body_a = -1, .body_b = -1, .without = -1};
        draw_all();
        cut = {.shown = true, .body_a = 2, .body_b = 2, .without = 2};
        draw_all();
    }
    SECTION("the lattice, in each of its forms") {
        stf::view::FabricSettings& fabric = session.settings().fabric;
        fabric.form = stf::view::FabricForm::lattice;
        draw_all();
        CHECK(session.lattice_legend().shown);
        CHECK_FALSE(session.legend().shown);
        fabric.frame = stf::view::FieldFrame::barycentric;
        fabric.lattice_color = stf::view::LatticeColor::clock_slowing;
        draw_all();
        fabric.lattice_strength = 0.0; // flat
        draw_all();
        fabric.lattice_strength = 4.0;
        fabric.detail = 2;
        session.focus_on(stf::view::barycenter);
        draw_all();
        session.simulation().set_model(stf::GravityModel::newtonian); // in which space is flat
        draw_all();
        CHECK(session.lattice_legend().gamma == 0.0);
        session.simulation().set_model(stf::GravityModel::relativistic);
        session.simulation().set_ppn({.beta = 1.0, .gamma = 0.4});
        draw_all();
        CHECK(session.lattice_legend().gamma == 0.4);
    }
    SECTION("the shells, in each of their forms") {
        stf::view::FabricSettings& fabric = session.settings().fabric;
        fabric.form = stf::view::FabricForm::shells;
        draw_all();
        CHECK(session.shell_legend().shown);
        CHECK_FALSE(session.shell_legend().shells.empty()); // in the view a scenario is first shown in
        CHECK_FALSE(session.legend().shown);
        CHECK_FALSE(session.lattice_legend().shown);
        fabric.frame = stf::view::FieldFrame::barycentric;
        fabric.shell_cut = true;
        draw_all();
        CHECK_FALSE(session.shell_legend().shells.empty()); // of the whole field there always are
        CHECK(session.shell_legend().local_to == -1);
        fabric.plane = stf::view::SheetPlane::across_two_bodies;
        fabric.shell_count = 12;
        fabric.detail = 2;
        fabric.shell_extent = 3.0;
        draw_all();
        fabric.frame = stf::view::FieldFrame::local;
        session.focus_on(stf::view::barycenter); // nothing to fall with: the whole field after all
        draw_all();
        CHECK(session.shell_legend().local_to == -1);
        fabric.shell_count = 1;
        fabric.shell_opacity = 0.0;
        fabric.detail = 0;
        draw_all();
        CHECK(session.shell_legend().shells.size() == 1);
        // Falling with a body, seen from ten thousand times further away: no shell closes
        // around it, and the panel says so instead of listing any.
        session.focus_on(1);
        session.camera().distance *= 1.0e4;
        draw_all();
        CHECK(session.shell_legend().shown);
        CHECK(session.shell_legend().local_to == 1);
        CHECK(session.shell_legend().shells.empty());
    }
    SECTION("time running backwards") {
        application.frames(session, 5);
        session.pacer().set_time_warp(-30.0 * 86'400.0);
        draw_all();
        CHECK(session.display_time() < 30.0 * 86'400.0);
    }
    SECTION("each set of kernels") {
        const std::string before(stf::kernels::active().name);
        for (const stf::kernels::KernelSet& set : stf::kernels::available()) {
            REQUIRE(stf::kernels::set_active(set.name));
            draw_all(); // the Performance panel names the set and its instructions
        }
        REQUIRE(stf::kernels::set_active(before));
    }
    SECTION("another scenario loaded while everything is on show") {
        application.frames(session, 5);
        session.load(*stf::make_scenario("solar-system"));
        draw_all();
        session.load(*stf::make_scenario("earth-moon")); // fewer bodies than the panels just showed
        draw_all();
    }
}

TEST_CASE("panels that are closed are not drawn, and come back when asked for", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("earth-moon");
    application.frames(session, 4);
    REQUIRE(in_front("Diagnostics"));

    // Closing a panel with the cross on its tab is done by Dear ImGui writing to the flag it
    // was given; from then on the workspace leaves the panel out.
    ImGuiWindow* diagnostics = ImGui::FindWindowByName("Diagnostics");
    REQUIRE(diagnostics != nullptr);
    const int last_drawn = diagnostics->LastFrameActive;
    application.frames(session, 2);
    CHECK(diagnostics->LastFrameActive > last_drawn); // drawn every frame while open

    close_with_its_cross("Diagnostics");
    application.frames(session, 3);
    const int closed_at = diagnostics->LastFrameActive;
    application.frames(session, 3);
    CHECK(diagnostics->LastFrameActive == closed_at); // and not at all once closed
    CHECK(application.workspace.show_panel("Diagnostics"));
    application.frames(session, 3);
    CHECK(in_front("Diagnostics"));
    CHECK(diagnostics->LastFrameActive > closed_at);

    // The cross-section is cut for its panel: closed, there is no cut and no line on the sheet.
    REQUIRE(application.workspace.show_panel("Cross-section"));
    application.frames(session, 4);
    REQUIRE(in_front("Cross-section"));
    CHECK(session.settings().section.shown);
    CHECK(session.section().has_value());
    close_with_its_cross("Cross-section");
    application.frames(session, 3);
    CHECK_FALSE(in_front("Cross-section"));
    CHECK_FALSE(session.settings().section.shown);
    CHECK_FALSE(session.section().has_value());
    CHECK(in_front("Diagnostics")); // the panel that shared its place is in front again
    CHECK(application.workspace.show_panel("cross-section"));
    application.frames(session, 4);
    CHECK(in_front("Cross-section"));
    CHECK(session.section().has_value());

    // Each panel is brought back by its own name.
    for (const std::string_view name : Workspace::panel_names()) {
        CAPTURE(name);
        const ImGuiWindow* window = panel(name);
        REQUIRE(window != nullptr);
        REQUIRE(application.workspace.show_panel(name));
        application.frames(session, 3);
        REQUIRE(in_front(name));
        close_with_its_cross(name);
        application.frames(session, 3);
        const int last = window->LastFrameActive;
        application.frames(session, 2);
        REQUIRE(window->LastFrameActive == last);
        CHECK_FALSE(in_front(name));
        REQUIRE(application.workspace.show_panel(name));
        application.frames(session, 3);
        CHECK(window->LastFrameActive > last);
        CHECK(in_front(name));
    }
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the interface can be set in every typeface of the build", "[ui][gpu][window][fonts]") {
    Application application; // applies the style, and with it the build's first typeface
    Session session = session_of("sun-earth-moon");
    const std::span<const std::string_view> names = stf::ui::font_names();
    REQUIRE_FALSE(names.empty());
    CHECK(names.back() == "classic"); // Dear ImGui's own is always there, last
    CHECK(stf::ui::current_font() == names.front());
    application.frames(session, 2);
    const float size = ImGui::GetStyle().FontSizeBase;
    CHECK(size == 15.0F);

    std::vector<const ImFont*> seen;
    float capital_height = 0.0F; // of the first typeface
    for (const std::string_view name : names) {
        CAPTURE(name);
        CHECK_FALSE(stf::ui::font_title(name).empty());
        REQUIRE(stf::ui::set_font(name));
        CHECK(stf::ui::current_font() == name);
        // From the next frame on, every panel is drawn in it, and is laid out as before:
        // the size of the text is the same for all, only the letters differ.
        for (const std::string_view panel_name : Workspace::panel_names()) {
            REQUIRE(application.workspace.show_panel(panel_name));
            application.frames(session, 2);
            check_laid_out(panel_name);
        }
        ImFont* font = ImGui::GetIO().FontDefault;
        REQUIRE(font != nullptr);
        CHECK(std::ranges::find(seen, font) == seen.end()); // a typeface of its own
        seen.push_back(font);
        CHECK(ImGui::GetStyle().FontSizeBase == size);

        // It has every character the interface prints: the letters and signs of ASCII, and
        // the signs for powers, micro and times.
        for (ImWchar character = 0x20; character < 0x7F; ++character) {
            CAPTURE(static_cast<int>(character));
            CHECK(font->IsGlyphInFont(character));
        }
        for (const ImWchar character : {ImWchar{0xB2}, ImWchar{0xB3}, ImWchar{0xB5}, ImWchar{0xD7}}) {
            CAPTURE(static_cast<int>(character));
            CHECK(font->IsGlyphInFont(character));
        }
        // Its capitals are as tall as those of the others: typefaces differ in how much of
        // their nominal size their letters fill, and each is scaled to look as large.
        const ImFontGlyph* capital = font->GetFontBaked(size)->FindGlyph('H');
        REQUIRE(capital != nullptr);
        const float tall = capital->Y1 - capital->Y0;
        if (capital_height == 0.0F) {
            capital_height = tall;
        }
        // (To a pixel of the screen: on a screen of one pixel a point, glyphs are drawn in whole points.)
        CHECK(std::abs(tall - capital_height) <= 1.0F);
        CHECK(tall > 0.5F * size);
        CHECK(tall < 0.7F * size);
        // Its figures are all one width, so that numbers do not jitter as they change.
        const float zero = font->CalcTextSizeA(size, 1.0e6F, 0.0F, "0").x;
        CHECK(zero > 0.3F * size);
        CHECK(zero < 0.75F * size);
        for (const char* figure : {"1", "2", "3", "4", "5", "6", "7", "8", "9"}) {
            CAPTURE(figure);
            CHECK(font->CalcTextSizeA(size, 1.0e6F, 0.0F, figure).x == zero);
        }
        CHECK(application.renderer->error_count() == 0);
    }

    // A typeface the build does not have is refused, and the one in use stays.
    const std::string_view last = stf::ui::current_font();
    CHECK_FALSE(stf::ui::set_font("comic"));
    CHECK_FALSE(stf::ui::set_font(""));
    CHECK(stf::ui::current_font() == last);
    CHECK(stf::ui::font_title("comic").empty());
}

TEST_CASE("the style can be applied with a typeface asked for by name", "[ui][gpu][window][fonts]") {
    Application application;
    const std::span<const std::string_view> names = stf::ui::font_names();
    for (const std::string_view name : names) {
        CAPTURE(name);
        stf::ui::apply_style(1.0F, name);
        CHECK(stf::ui::current_font() == name);
        REQUIRE(ImGui::GetIO().FontDefault != nullptr);
        // One regular cut for each typeface of the build, and a heavier one for each but
        // Dear ImGui's own: loading again does not pile fonts up.
        CHECK(ImGui::GetIO().Fonts->Fonts.Size == static_cast<int>(2 * names.size() - 1));
    }
    // Asked for one it does not have, the build's first.
    stf::ui::apply_style(1.0F, "comic");
    CHECK(stf::ui::current_font() == names.front());
    Session session = session_of("earth-moon");
    application.frames(session, 2);
    CHECK(application.renderer->error_count() == 0);
}
