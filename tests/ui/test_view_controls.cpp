// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Turning and moving the view with the mouse, the buttons in the corner of the
// picture, and the Fabric panel's switches.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h> // looking at the panels Dear ImGui has laid out
#include <implot.h>
#include <implot_internal.h> // and at the plots ImPlot has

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

TEST_CASE("the mouse turns the view, and with Shift or the right button moves it", "[ui][gpu][window]") {
    Application application;
    Session session(*stf::make_scenario("earth-moon"));
    session.pacer().set_paused(true);
    session.settings().fabric.depth = 0.0; // a level sheet: the Earth is drawn where it is
    application.frames(session, 3);
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 middle = middle_of_the_picture();
    const double picture_width = double{panel("Viewport")->WorkRect.GetWidth()};

    // One thing happens to the mouse per frame, as when a person moves it.
    const auto drag = [&](int button, float dx, float dy) {
        io.AddMousePosEvent(middle.x + 100.0F, middle.y - 60.0F);
        application.frames(session, 1);
        io.AddMouseButtonEvent(button, true);
        application.frames(session, 1);
        io.AddMousePosEvent(middle.x + 100.0F + dx, middle.y - 60.0F + dy);
        application.frames(session, 1);
        io.AddMouseButtonEvent(button, false);
        application.frames(session, 2);
    };

    SECTION("dragging turns it about what it looks at") {
        const stf::gfx::OrbitCamera before = session.camera();
        drag(ImGuiMouseButton_Left, 50.0F, -20.0F);
        const stf::gfx::OrbitCamera& after = session.camera();
        // Half a turn across the width of the picture; to the right turns the scene with the mouse.
        CHECK(std::abs((after.yaw - before.yaw) + 50.0 * 3.141592653589793 / picture_width) < 1e-6);
        CHECK(std::abs((after.pitch - before.pitch) + 20.0 * 3.141592653589793 / picture_width) < 1e-6);
        CHECK(after.focus == before.focus);
        CHECK(session.settings().focus_offset.isZero());
    }
    SECTION("dragging with Shift held or with another button moves it instead") {
        const int how = GENERATE(0, 1, 2);
        CAPTURE(how);
        const stf::gfx::OrbitCamera before = session.camera();
        const stf::view::BodyMarker earth_before = session.markers()[0];
        if (how == 0) {
            io.AddKeyEvent(ImGuiMod_Shift, true);
            application.frames(session, 1);
        }
        drag(how == 1   ? ImGuiMouseButton_Right
             : how == 2 ? ImGuiMouseButton_Middle
                        : ImGuiMouseButton_Left,
             50.0F, -20.0F);
        if (how == 0) {
            io.AddKeyEvent(ImGuiMod_Shift, false);
            application.frames(session, 1);
        }
        const stf::gfx::OrbitCamera& after = session.camera();
        CHECK(after.yaw == before.yaw);
        CHECK(after.pitch == before.pitch);
        CHECK(after.distance == before.distance);
        CHECK_FALSE(session.settings().focus_offset.isZero());
        CHECK(std::abs(session.settings().focus_offset.z()) < 1.0); // along the sheet's plane
        // The Earth went with the mouse: 50 units to the right and 20 up, in the picture's
        // pixels. Within a tenth: in perspective the drag also brings the Earth a little
        // nearer, and so makes the picture of it a little larger. (Without perspective it is
        // exact; see the tests of pan_shift.)
        const double density = double{io.DisplayFramebufferScale.x};
        const stf::view::BodyMarker& earth = session.markers()[0];
        CHECK(std::abs((earth.screen.x - earth_before.screen.x) - 50.0 * density) < 5.0 * density);
        CHECK(std::abs((earth.screen.y - earth_before.screen.y) + 20.0 * density) < 2.0 * density);

        // "Centre" in the corner of the picture looks straight at the Earth again.
        press("Viewport", "Centre");
        application.frames(session, 2);
        CHECK(session.settings().focus_offset.isZero());
        CHECK(std::abs(session.markers()[0].screen.x - earth_before.screen.x) < 0.01);
    }
    SECTION("the wheel zooms, and nothing happens while the mouse is elsewhere") {
        const double distance = session.camera().distance;
        io.AddMousePosEvent(middle.x, middle.y);
        application.frames(session, 1);
        io.AddMouseWheelEvent(0.0F, 2.0F);
        application.frames(session, 2);
        CHECK(std::abs(session.camera().distance / distance - 0.85 * 0.85) < 1e-9);
        // Over another panel the wheel belongs to that panel.
        const ImGuiWindow* simulation = panel("Simulation");
        REQUIRE(simulation != nullptr);
        io.AddMousePosEvent(simulation->Pos.x + 30.0F, simulation->Pos.y + 80.0F);
        application.frames(session, 1);
        io.AddMouseWheelEvent(0.0F, 2.0F);
        application.frames(session, 2);
        CHECK(std::abs(session.camera().distance / distance - 0.85 * 0.85) < 1e-9);
    }
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the mouse does what the preferences say it does", "[ui][gpu][window][mouse]") {
    using stf::view::Drag;
    Application application;
    application.preferences.controls = {.left = Drag::move,
                                        .right = Drag::zoom,
                                        .middle = Drag::nothing,
                                        .shift = Drag::turn,
                                        .invert_zoom = false,
                                        .zoom_step = 15};
    Session session(*stf::make_scenario("earth-moon"));
    session.pacer().set_paused(true);
    application.frames(session, 3);
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 middle = middle_of_the_picture();
    const double picture_width = double{panel("Viewport")->WorkRect.GetWidth()};
    const double picture_height = double{panel("Viewport")->WorkRect.GetHeight()};
    const auto drag = [&](int button, float dx, float dy) {
        io.AddMousePosEvent(middle.x + 100.0F, middle.y - 60.0F);
        application.frames(session, 1);
        io.AddMouseButtonEvent(button, true);
        application.frames(session, 1);
        io.AddMousePosEvent(middle.x + 100.0F + dx, middle.y - 60.0F + dy);
        application.frames(session, 1);
        io.AddMouseButtonEvent(button, false);
        application.frames(session, 2);
    };

    // The left button moves the view.
    stf::gfx::OrbitCamera before = session.camera();
    drag(ImGuiMouseButton_Left, 50.0F, -20.0F);
    CHECK(session.camera().yaw == before.yaw);
    CHECK(session.camera().distance == before.distance);
    CHECK_FALSE(session.settings().focus_offset.isZero());

    // The right button zooms: up comes closer, a tenth of the picture's height as a notch does.
    before = session.camera();
    drag(ImGuiMouseButton_Right, 0.0F, -40.0F);
    const double notches = 40.0 / (0.1 * picture_height);
    CHECK_THAT(session.camera().distance / before.distance, WithinRel(std::pow(0.85, notches), 0.02));
    CHECK(session.camera().yaw == before.yaw);

    // The middle button does nothing.
    before = session.camera();
    const auto offset = session.settings().focus_offset;
    drag(ImGuiMouseButton_Middle, 50.0F, -20.0F);
    CHECK(session.camera().yaw == before.yaw);
    CHECK(session.camera().distance == before.distance);
    CHECK(session.settings().focus_offset == offset);

    // With Shift, any button turns.
    before = session.camera();
    io.AddKeyEvent(ImGuiMod_Shift, true);
    application.frames(session, 1);
    drag(ImGuiMouseButton_Middle, 50.0F, 0.0F);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    application.frames(session, 1);
    CHECK(std::abs((session.camera().yaw - before.yaw) + 50.0 * 3.141592653589793 / picture_width) < 1e-6);

    // The wheel, turned the other way and by bigger steps.
    application.preferences.controls.invert_zoom = true;
    application.preferences.controls.zoom_step = 50;
    io.AddMousePosEvent(middle.x, middle.y);
    application.frames(session, 1);
    before = session.camera();
    io.AddMouseWheelEvent(0.0F, 1.0F);
    application.frames(session, 2);
    CHECK(std::abs(session.camera().distance / before.distance - 2.0) < 1e-9);
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the buttons in the corner of the picture turn it to the standard views", "[ui][gpu][window]") {
    Application application;
    Session session(*stf::make_scenario("sun-earth-moon"));
    session.pacer().set_paused(true);
    application.frames(session, 3);
    const stf::gfx::OrbitCamera first = session.camera();
    REQUIRE_FALSE(first.orthographic);

    press("Viewport", "Above");
    application.frames(session, 2);
    CHECK(session.camera().orthographic);
    CHECK(session.camera().pitch == stf::gfx::OrbitCamera::pitch_limit);
    CHECK(session.camera().yaw == first.yaw);

    press("Viewport", "Side");
    application.frames(session, 2);
    CHECK(session.camera().orthographic);
    CHECK(session.camera().pitch == 0.0);

    press("Viewport", "Isometric");
    application.frames(session, 2);
    CHECK(session.camera().orthographic);
    CHECK(std::abs(session.camera().pitch - std::atan(std::sqrt(0.5))) < 1e-12);

    // The button that names the projection changes it, and its name with it.
    press("Viewport", "Orthographic");
    application.frames(session, 2);
    CHECK_FALSE(session.camera().orthographic);
    press("Viewport", "Perspective");
    application.frames(session, 2);
    CHECK(session.camera().orthographic);

    press("Viewport", "Oblique");
    application.frames(session, 2);
    CHECK_FALSE(session.camera().orthographic);
    CHECK(std::abs(session.camera().pitch - first.pitch) < 1e-12);
    CHECK(session.camera().focus == first.focus);
    CHECK(session.camera().distance == first.distance);

    // The same choice is in the View panel.
    REQUIRE(application.workspace.show_panel("view"));
    application.frames(session, 3);
    press("View", "Orthographic (no perspective)");
    application.frames(session, 2);
    CHECK(session.camera().orthographic);
    check_laid_out("View");
    check_laid_out("Viewport");
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the Fabric panel's switches switch what they say", "[ui][gpu][window]") {
    Application application;
    Session session(*stf::make_scenario("earth-moon"));
    session.pacer().set_paused(true);
    REQUIRE(application.workspace.show_panel("fabric"));
    application.frames(session, 3);
    REQUIRE(session.settings().fabric.show_flat_grid);
    REQUIRE(session.legend().flat_grid);

    press("Fabric", "Flat grid to compare with");
    application.frames(session, 2);
    CHECK_FALSE(session.settings().fabric.show_flat_grid);
    CHECK_FALSE(session.legend().flat_grid);
    press("Fabric", "Flat grid to compare with");
    application.frames(session, 2);
    CHECK(session.settings().fabric.show_flat_grid);

    REQUIRE(session.settings().fabric.show_grid);
    press("Fabric", "Grid lines");
    application.frames(session, 2);
    CHECK_FALSE(session.settings().fabric.show_grid);

    // The forms of the fabric, each a press away from the others.
    using stf::view::FabricForm;
    press("Fabric", "Shells");
    application.frames(session, 2);
    CHECK(session.settings().fabric.form == FabricForm::shells);
    CHECK(session.shell_legend().shown);
    CHECK_FALSE(session.shell_legend().shells.empty());
    CHECK_FALSE(session.legend().shown);
    check_laid_out("Fabric");

    // The shells' own switches. The simulation is paused: they are worked out when one of
    // these changes them, and not for every picture.
    const std::size_t worked_out = session.shells_worked_out();
    application.frames(session, 5);
    CHECK(session.shells_worked_out() == worked_out);
    REQUIRE_FALSE(session.settings().fabric.shell_cut);
    press("Fabric", "Cut open along the plane");
    application.frames(session, 3);
    CHECK(session.settings().fabric.shell_cut);
    CHECK(session.shell_legend().cut);
    CHECK(session.shells_worked_out() == worked_out + 1);
    REQUIRE(session.shell_legend().local_to == 0); // falling with the Earth
    press("Fabric", "Whole field");
    application.frames(session, 2);
    CHECK(session.settings().fabric.frame == stf::view::FieldFrame::barycentric);
    CHECK(session.shell_legend().local_to == -1);
    press("Fabric", "As found falling with Earth");
    application.frames(session, 2);
    CHECK(session.settings().fabric.frame == stf::view::FieldFrame::local);
    CHECK(session.shell_legend().local_to == 0);
    check_laid_out("Fabric");

    press("Fabric", "Lattice");
    application.frames(session, 2);
    CHECK(session.settings().fabric.form == FabricForm::lattice);
    CHECK(session.lattice_legend().shown);
    CHECK_FALSE(session.shell_legend().shown);
    press("Fabric", "None");
    application.frames(session, 2);
    CHECK(session.settings().fabric.form == FabricForm::none);
    CHECK_FALSE(session.lattice_legend().shown);
    press("Fabric", "Sheet");
    application.frames(session, 2);
    CHECK(session.settings().fabric.form == FabricForm::sheet);
    CHECK(session.legend().shown);
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the View panel colours the trails by what is chosen", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("sun-earth-moon");
    REQUIRE(application.workspace.show_panel("view"));
    application.frames(session, 10);
    // The trails' choices are at the foot of the panel, below what it shows at once: it is
    // scrolled down to them, as a person would.
    const auto pick = [&](const char* chooser, std::string_view entry) {
        ImGuiWindow* view = ImGui::FindWindowByName("View");
        REQUIRE(view != nullptr);
        ImGui::SetScrollY(view, view->ScrollMax.y);
        application.frames(session, 2);
        press("View", chooser);
        application.frames(session, 2);
        press("##Combo_00", entry); // Dear ImGui's name for the first list that is open
        application.frames(session, 2);
    };
    const stf::view::ViewSettings& settings = session.settings();
    REQUIRE(settings.trail_color == stf::view::TrailColor::body);
    CHECK_FALSE(session.trail_legend().shown);

    pick("Colour by", "Distance");
    CHECK(settings.trail_color == stf::view::TrailColor::distance);
    pick("Measured from", "Earth");
    CHECK(settings.trail_measured_from == 1);
    pick("Coloured", "Moon");
    CHECK(settings.trail_colored == 2);
    application.frames(session, 2);
    const stf::view::TrailLegend& legend = session.trail_legend();
    REQUIRE(legend.shown);
    CHECK(legend.color == stf::view::TrailColor::distance);
    CHECK(legend.measured_from == 1);
    CHECK(legend.colored == 2);
    check_laid_out("View");
    check_laid_out("Viewport");

    // Clock slowing is measured from nothing: the choice of a body goes.
    pick("Colour by", "Clock slowing");
    CHECK(settings.trail_color == stf::view::TrailColor::clock_slowing);
    CHECK(session.trail_legend().shown);
    pick("Colour by", "Body's own colour");
    CHECK_FALSE(session.trail_legend().shown);
    CHECK(application.renderer->error_count() == 0);
}

namespace {

// The plot of that id in that panel, as ImPlot last laid it out.
ImPlotPlot* plot_in(const char* panel_name, const char* id) {
    ImGuiWindow* window = ImGui::FindWindowByName(panel_name);
    REQUIRE(window != nullptr);
    return ImPlot::GetCurrentContext()->Plots.GetByKey(window->GetID(id));
}

} // namespace

TEST_CASE("the Graph panel plots what is chosen against what is chosen", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("sun-earth-moon");
    REQUIRE(application.workspace.show_panel("graph"));
    application.frames(session, 30);
    const Workspace& workspace = application.workspace;
    const auto pick = [&](const char* chooser, std::string_view entry) {
        press("Graph", chooser);
        application.frames(session, 2);
        press("##Combo_00", entry);
        application.frames(session, 2);
    };

    // At first: the Moon's distance from the Earth, against time.
    CHECK(workspace.graph_across().time);
    REQUIRE(workspace.graph_series().size() == 1);
    CHECK(workspace.graph_series()[0].quantity == stf::view::TrailColor::distance);
    CHECK(workspace.graph_series()[0].body == 2);
    CHECK(workspace.graph_series()[0].from == 1);

    // Speed against distance; then another series.
    pick("up0>##what", "Speed");
    CHECK(workspace.graph_series()[0].quantity == stf::view::TrailColor::speed);
    pick("x>##what", "Distance");
    CHECK_FALSE(workspace.graph_across().time);
    CHECK(workspace.graph_across().quantity == stf::view::TrailColor::distance);
    pick("x>##body", "Moon");
    pick("x>##from", "Earth");
    CHECK(workspace.graph_across().body == 2);
    CHECK(workspace.graph_across().from == 1);
    press("Graph", "Add a series");
    application.frames(session, 2);
    REQUIRE(workspace.graph_series().size() == 2);
    pick("up1>##what", "Kinetic energy");
    CHECK(workspace.graph_series()[1].quantity == stf::view::TrailColor::kinetic_energy);
    press("Graph", "up0>x");
    application.frames(session, 2);
    REQUIRE(workspace.graph_series().size() == 1);
    CHECK(workspace.graph_series()[0].quantity == stf::view::TrailColor::kinetic_energy);
    check_laid_out("Graph");
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("a graph follows its data until zoomed, and again after a double-click", "[ui][gpu][window]") {
    Application application;
    Session session = session_of("sun-earth-moon");
    REQUIRE(application.workspace.show_panel("graph"));
    application.frames(session, 30);
    ImPlotPlot* plot = plot_in("Graph", "##graph");
    REQUIRE(plot != nullptr);
    const auto range = [&] { return plot->Axes[ImAxis_X1].Range; };
    // Following: all of the past, which grows.
    const double days = session.simulation().time() / stf::constants::day;
    CHECK(std::abs(range().Max - days) < 0.1 * days);
    application.frames(session, 10);
    CHECK(range().Max > days);

    // Scrolled over the middle of the plot: zoomed in, and held there as time goes on.
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 middle = plot->PlotRect.GetCenter();
    io.AddMousePosEvent(middle.x, middle.y);
    application.frames(session, 2);
    // Under the mouse, the readout.
    const ImGuiWindow* readout = ImGui::FindWindowByName("##Tooltip_00");
    REQUIRE(readout != nullptr);
    CHECK(readout->Active);
    const double before = range().Size();
    io.AddMouseWheelEvent(0.0F, 2.0F);
    application.frames(session, 2);
    const ImPlotRange zoomed = range();
    CHECK(zoomed.Size() < 0.95 * before); // ImPlot zooms by some 8 % a step of the wheel
    application.frames(session, 10);
    CHECK(range().Min == zoomed.Min);
    CHECK(range().Max == zoomed.Max);

    // A double-click: all of it again, and following.
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    application.frames(session, 1);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    application.frames(session, 3);
    const double now = session.simulation().time() / stf::constants::day;
    CHECK(std::abs(range().Max - now) < 0.1 * now);
    application.frames(session, 10);
    CHECK(range().Max > now);
    io.AddMousePosEvent(-1000.0F, -1000.0F);
    application.frames(session, 1);
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("the Diagnostics panel marks its plots in units that suit their numbers", "[ui][gpu][window][units]") {
    Application application;
    Session session = session_of("earth-moon"); // a month a second
    REQUIRE(application.workspace.show_panel("Diagnostics"));
    application.frames(session, 60);
    REQUIRE(in_front("Diagnostics"));
    check_laid_out("Diagnostics");

    // What the units should be, from the numbers plotted.
    stf::view::ConservationSeries numbers;
    stf::view::conservation_series(session.simulation().history(), numbers);
    REQUIRE(numbers.size() > 10);
    const auto largest = [](const std::vector<double>& values) {
        double most = 0.0;
        for (const double value : values) {
            most = std::max(most, std::abs(value));
        }
        return most;
    };
    using stf::view::Measure;
    using stf::view::unit_for;
    const std::string time_unit(unit_for(Measure::time, largest(numbers.days) * stf::constants::day).name);
    CHECK(time_unit == "days");

    // The plots lie in the panel's table, which Dear ImGui knows them by.
    ImGuiWindow* window = ImGui::FindWindowByName("Diagnostics");
    REQUIRE(window != nullptr);
    const ImGuiID table = window->GetID("plots");
    const auto plot = [&](const char* id) {
        ImPlotPlot* found = ImPlot::GetCurrentContext()->Plots.GetByKey(ImGui::GetIDWithSeed(id, nullptr, table));
        REQUIRE(found != nullptr);
        return found;
    };
    const auto label = [](const ImPlotPlot* of, ImAxis axis) {
        const ImPlotAxis& marked = of->Axes[axis];
        return marked.HasLabel() ? std::string(of->GetAxisLabel(marked)) : std::string();
    };
    struct Expected {
        const char* id;
        std::string y;
        std::string x;
    };
    const std::vector<Expected> expected = {
        {"##energy", std::string(unit_for(Measure::energy, largest(numbers.energy_change)).name), ""},
        {"##momentum", std::string(unit_for(Measure::momentum, largest(numbers.momentum_change)).name), ""},
        {"##angular-momentum",
         std::string(unit_for(Measure::angular_momentum, largest(numbers.angular_momentum_change)).name), time_unit},
        {"##barycentre", std::format("distance [{}]", unit_for(Measure::length, largest(numbers.barycenter)).name),
         time_unit},
    };
    for (const Expected& one : expected) {
        CAPTURE(one.id);
        const ImPlotPlot* found = plot(one.id);
        CHECK(label(found, ImAxis_Y1) == one.y);
        CHECK(label(found, ImAxis_X1) == one.x);
        CHECK_FALSE(one.y.empty());
    }
    const ImPlotPlot* orbit = plot("##orbit");
    CHECK(label(orbit, ImAxis_Y1).starts_with("turn ["));
    CHECK(label(orbit, ImAxis_X1) == time_unit);

    // No mark of any of them is a power of ten.
    for (const char* id : {"##energy", "##momentum", "##angular-momentum", "##barycentre", "##orbit"}) {
        const ImPlotPlot* found = plot(id);
        for (const ImAxis axis : {ImAxis_X1, ImAxis_Y1}) {
            const ImPlotTicker& ticker = found->Axes[axis].Ticker;
            CHECK(ticker.TickCount() > 0);
            for (int i = 0; i < ticker.TickCount(); ++i) {
                const std::string_view mark(ticker.GetText(i));
                CAPTURE(id, mark);
                CHECK(mark.find('e') == std::string_view::npos);
            }
        }
    }
    CHECK(application.renderer->error_count() == 0);
}
