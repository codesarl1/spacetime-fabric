// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The Fabric panel: how the fabric is drawn, as a sheet, as a lattice or as shells.

module;

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string>

module stf.ui;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;
import :widgets;

namespace stf::ui {

namespace {

// What the lattice's lines are bright by, with its unit.
std::string format_lattice_field(const view::LatticeLegend& legend, double value) {
    if (legend.color == view::LatticeColor::clock_slowing) {
        return format_power(value);
    }
    return std::format("{} /s\u00b2", format_power(value));
}

// The part of the Fabric panel that is about the shells.
void draw_shell_controls(view::Session& session) {
    view::FabricSettings& fabric = session.settings().fabric;
    const std::span<const BodyInfo> bodies = session.simulation().bodies();
    const view::ShellLegend& legend = session.shell_legend();

    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextDisabled("The sheet graphs the slowing of clocks over one plane. In space the well is there in every "
                        "direction: each surface here joins the places where clocks run slow by the same amount. "
                        "Around one body they are spheres, one inside the other. Any plane through the body cuts "
                        "them in circles: the contour lines of the well a sheet over that plane shows.");
    ImGui::PopTextWrapPos();

    // --- What is shown --------------------------------------------------------------------------
    ImGui::SeparatorText("Field");
    const int followed = session.settings().focus_body;
    const bool can_fall = followed >= 0 && static_cast<std::size_t>(followed) < bodies.size();
    int frame = fabric.frame == view::FieldFrame::local ? 1 : 0;
    ImGui::BeginDisabled(!can_fall);
    const std::string local_label =
        std::format("As found falling with {}", body_name(bodies, followed, "the body followed"));
    bool frame_changed = ImGui::RadioButton(local_label.c_str(), &frame, 1);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Left out: the value and the slope of the other bodies' field at the body followed,\n"
                          "which an observer falling with it cannot feel. What remains of them is their tide.\n"
                          "The shells of the body followed are then round, as its own well is.\n"
                          "Needs a body to follow: see Follow in the View panel.");
    frame_changed = ImGui::RadioButton("Whole field", &frame, 0) || frame_changed;
    ImGui::SetItemTooltip("The clock slowing due to every body, whole, against a clock far from all of them.\n"
                          "Near a planet the Sun's part is the largest: its shells are spheres around the Sun,\n"
                          "which pass the planet as nearly flat sheets, and the planet only dents them.");
    if (frame_changed) {
        fabric.frame = frame == 1 ? view::FieldFrame::local : view::FieldFrame::barycentric;
    }

    // --- How it is drawn ------------------------------------------------------------------------
    ImGui::SeparatorText("Drawing");
    ImGui::SliderInt("Number of shells", &fabric.shell_count, static_cast<int>(view::limits::shell_count.least),
                     static_cast<int>(view::limits::shell_count.most), "at most %d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Shells are drawn where clocks run slow by round amounts: as many as fit between\n"
                          "what is found at the edge of the ball and what is found just outside the bodies,\n"
                          "closer together if this allows more of them.");
    ImGui::Checkbox("Cut open along the plane", &fabric.shell_cut);
    ImGui::SetItemTooltip("Leaves out what is above the plane, so that the shells inside show.\n"
                          "The cut edges are the contour lines of the sheet over that plane.");
    static constexpr std::array<view::SheetPlane, 3> planes = {view::SheetPlane::ecliptic, view::SheetPlane::two_bodies,
                                                               view::SheetPlane::across_two_bodies};
    int plane = static_cast<int>(std::ranges::find(planes, fabric.plane) - planes.begin());
    if (ImGui::Combo("Plane", &plane, "Ecliptic, through the focus\0Through two bodies\0Across two bodies\0")) {
        fabric.plane = planes[static_cast<std::size_t>(plane)];
    }
    ImGui::SetItemTooltip("The plane of the sheet. Where a shell crosses it a line is drawn: one of the sheet's\n"
                          "contour lines. The views from above and from the side are above and beside this plane.");
    if (fabric.plane != view::SheetPlane::ecliptic) {
        body_combo("First body", bodies, fabric.plane_body_a);
        body_combo("Second body", bodies, fabric.plane_body_b);
    }
    ImGui::SetNextItemWidth(14.0F * ImGui::GetFontSize());
    ImGui::Combo("Detail", &fabric.detail, "Coarse\0Medium\0Fine\0");
    ImGui::SetItemTooltip("How many flat pieces each shell is drawn in. Only its smoothness changes:\n"
                          "every corner of every piece is placed exactly on the shell, at every setting.");
    const double small = view::limits::shell_extent.least;
    const double large = view::limits::shell_extent.most;
    ImGui::SliderScalar("Size", ImGuiDataType_Double, &fabric.shell_extent, &small, &large,
                        "%.2f of the viewing distance", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("The radius of the ball the shells are drawn in. They fade out towards its edge.");
    const double clear = view::limits::opacity.least;
    const double solid = view::limits::opacity.most;
    ImGui::SliderScalar("Brightness", ImGuiDataType_Double, &fabric.shell_opacity, &clear, &solid, "%.2f",
                        ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Shells are see-through and add their light to the picture. Each is brightest\n"
                          "where the line of sight grazes it, which draws its outline.");

    // --- What the picture means, in numbers -------------------------------------------------------
    ImGui::SeparatorText("Legend");
    if (!legend.shown) {
        ImGui::TextDisabled("The shells are not shown.");
        return;
    }
    if (legend.shells.empty()) {
        // Only falling with a body: of the whole field there are always shells.
        paragraph(std::format("No shells in this view. The field as found falling with {} describes its neighbourhood: "
                              "seen from this far, what is left of the other bodies' field is more than its own "
                              "wherever it could be seen, and no shell closes around it. Come closer, or choose "
                              "Whole field.",
                              body_name(bodies, legend.local_to, "the body followed")));
        return;
    }
    if (legend.local_to >= 0) {
        text("Slowing against a clock falling with {},", body_name(bodies, legend.local_to, "the body"));
        text("far enough from it not to feel it.");
    } else {
        text("Slowing against a clock at rest, far from every body.");
    }
    if (ImGui::BeginTable("shell legend", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_RowBg)) {
        // Widths given outright: see the legend of the sheet.
        ImGui::TableSetupColumn("Shell", ImGuiTableColumnFlags_WidthStretch, 0.6F);
        ImGui::TableSetupColumn("Clocks slow by", ImGuiTableColumnFlags_WidthStretch, 1.1F);
        ImGui::TableSetupColumn("They lose", ImGuiTableColumnFlags_WidthStretch, 1.1F);
        ImGui::TableHeadersRow();
        // The innermost first: where clocks run slowest.
        for (std::size_t i = legend.shells.size(); i-- > 0;) {
            const view::ShellLegend::Shell& shell = legend.shells[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const float side = ImGui::GetTextLineHeight();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(
                at, {at.x + 2.0F * side, at.y + side},
                ImGui::ColorConvertFloat4ToU32({shell.color[0], shell.color[1], shell.color[2], 1.0F}), 2.0F);
            ImGui::Dummy({2.0F * side, side});
            ImGui::TableNextColumn();
            text("{}", format_power(shell.slowing));
            ImGui::TableNextColumn();
            text("{}", format_time_lost(shell.slowing));
        }
        ImGui::EndTable();
    }
    text("Ball {} across.", format_length(2.0 * legend.radius));
    ImGui::PushTextWrapPos(0.0F);
    text("{}", legend.cut ? "Cut open along the plane: the cut edges are the sheet's contour lines."
                          : "Bright lines: where the shells cross the plane of the sheet.");
    ImGui::PopTextWrapPos();
}

// The part of the Fabric panel that is about the lattice.
void draw_lattice_controls(view::Session& session) {
    view::FabricSettings& fabric = session.settings().fabric;
    const std::span<const BodyInfo> bodies = session.simulation().bodies();
    const view::LatticeLegend& legend = session.lattice_legend();

    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextDisabled("A grid of lines through space, evenly spaced where space is flat. Around a mass there is "
                        "more room than flat space has: the lines are drawn in towards each body by as much as it "
                        "takes to fit that room into the picture. This is the curvature of space; the sheet graphs "
                        "the curvature of time.");
    ImGui::PopTextWrapPos();

    // --- What is shown --------------------------------------------------------------------------
    ImGui::SeparatorText("Field");
    int frame = fabric.frame == view::FieldFrame::local ? 1 : 0;
    bool frame_changed = ImGui::RadioButton("Bodies in and near the lattice", &frame, 1);
    ImGui::SetItemTooltip("A body far outside the lattice draws all of it in almost alike: it shifts it, squeezes it\n"
                          "evenly and bends it a little, and its tide across the lattice is far too small to see.\n"
                          "Such a body is left out. It comes in gradually as the view widens to reach it:\n"
                          "from 16 down to 4 times the lattice's radius away.");
    frame_changed = ImGui::RadioButton("Every body", &frame, 0) || frame_changed;
    ImGui::SetItemTooltip("Every body draws the lattice in, however far away it is.\n"
                          "Near a planet the Sun's pull is by far the largest: the lattice is squeezed\n"
                          "almost evenly, and the planet's own pull hardly shows. That is how they compare.");
    if (frame_changed) {
        fabric.frame = frame == 1 ? view::FieldFrame::local : view::FieldFrame::barycentric;
    }
    const double none = view::limits::lattice_strength.least;
    const double most = view::limits::lattice_strength.most;
    ImGui::SliderScalar("Pull", ImGuiDataType_Double, &fabric.lattice_strength, &none, &most, "%.2f of the fitted",
                        ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip(
        "Without exaggeration, and measured in the coordinates used here, the Earth draws space\n"
        "in by 7 mm and the Sun by 2 km. The pull is drawn\n"
        "exaggerated, by one factor for all bodies. The factor is fitted to the view: as large\n"
        "as it can be without a body drawing the lattice in by more than half of its distance\n"
        "from the middle of the view (the body in the middle: three tenths of the lattice's radius).\n"
        "This multiplies the fitted factor. At 0 the lattice is the regular grid of flat space.");
    int color = fabric.lattice_color == view::LatticeColor::clock_slowing ? 1 : 0;
    ImGui::SetNextItemWidth(14.0F * ImGui::GetFontSize());
    if (ImGui::Combo("Brightness", &color, "Curvature (tides)\0Clock slowing\0")) {
        fabric.lattice_color = color == 1 ? view::LatticeColor::clock_slowing : view::LatticeColor::curvature;
    }
    ImGui::SetItemTooltip("What the lines are bright by.\n"
                          "Curvature: how strongly spacetime is curved at that place. It is the tidal field, which\n"
                          "stretches and squeezes whatever falls freely there; no way of moving makes it vanish.\n"
                          "Clock slowing: how much clocks run slow at that place, which is what the sheet graphs.");

    // --- How it is drawn ------------------------------------------------------------------------
    ImGui::SeparatorText("Drawing");
    ImGui::SetNextItemWidth(14.0F * ImGui::GetFontSize());
    ImGui::Combo("Detail", &fabric.detail, "Coarse\0Medium\0Fine\0");
    ImGui::SetItemTooltip("How many straight pieces each line is drawn in. Only the smoothness of the lines changes:\n"
                          "every point drawn is placed exactly, at every setting.");
    const double small = view::limits::lattice_extent.least;
    const double large = view::limits::lattice_extent.most;
    ImGui::SliderScalar("Size", ImGuiDataType_Double, &fabric.lattice_extent, &small, &large,
                        "%.2f of the viewing distance", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("The radius of the lattice. Its lines fade out towards its edge.");
    const double clear = view::limits::opacity.least;
    const double solid = view::limits::opacity.most;
    ImGui::SliderScalar("Opacity", ImGuiDataType_Double, &fabric.lattice_opacity, &clear, &solid, "%.2f",
                        ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Lines are also drawn fainter towards the edge of the lattice and on its far side,\n"
                          "to keep the picture readable.");

    // --- What the picture means, in numbers -------------------------------------------------------
    ImGui::SeparatorText("Legend");
    if (!legend.shown) {
        ImGui::TextDisabled("The lattice is not shown.");
        return;
    }
    ImGui::PushTextWrapPos(0.0F);
    if (legend.gamma == 0.0) {
        text("Newton's gravity is being simulated. In it space is flat: nothing draws the lattice in.");
    } else if (legend.strongest < 0) {
        text("Nothing draws the lattice in: this is the regular grid of flat space.");
    } else {
        text("Pull exaggerated \u00d7{}.", format_power(legend.exaggeration));
        text("{} draws the lattice in by {}; without exaggeration by {}.",
             body_name(bodies, legend.strongest, "The heaviest body"), format_length(legend.drawn_pull),
             format_length(legend.real_pull));
        if (legend.gamma != 1.0) {
            text("The pull goes by the PPN parameter gamma = {:.4g}; in general relativity it is 1.", legend.gamma);
        }
        if (legend.left_out > 0) {
            text("{} far {} left out, wholly or in part.", legend.left_out,
                 legend.left_out == 1 ? "body is" : "bodies are");
        }
    }
    text("Lines every {} of flat space. Lattice {} across.", format_length(legend.spacing),
         format_length(2.0 * legend.radius));
    ImGui::PopTextWrapPos();

    const bool slowing = legend.color == view::LatticeColor::clock_slowing;
    if (ImGui::BeginTable("lattice legend", slowing ? 3 : 2,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_RowBg)) {
        // Widths given outright: see the legend of the sheet.
        ImGui::TableSetupColumn("Lines", ImGuiTableColumnFlags_WidthStretch, 1.0F);
        ImGui::TableSetupColumn(slowing ? "Clocks slow by" : "Tidal field", ImGuiTableColumnFlags_WidthStretch, 1.1F);
        if (slowing) {
            ImGui::TableSetupColumn("They lose", ImGuiTableColumnFlags_WidthStretch, 1.1F);
        }
        ImGui::TableHeadersRow();
        for (const bool brightest : {false, true}) {
            const double value = brightest ? legend.highest : legend.lowest;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            text("{}", brightest ? "brightest" : "dimmest");
            ImGui::TableNextColumn();
            text("{}", format_lattice_field(legend, value));
            if (slowing) {
                ImGui::TableNextColumn();
                text("{}", format_time_lost(value));
            }
        }
        ImGui::EndTable();
    }
    ImGui::PushTextWrapPos(0.0F);
    if (slowing) {
        ImGui::TextDisabled("Against a clock far from the bodies counted. The scale between is logarithmic.");
    } else {
        ImGui::TextDisabled("The tidal field is the difference in the acceleration of free fall between two places, "
                            "for each metre they are apart. The scale between is logarithmic.");
    }
    ImGui::PopTextWrapPos();
}

} // namespace

void Workspace::draw_fabric_panel(view::Session& session) {
    if (!ImGui::Begin(fabric_title, &show_fabric_)) {
        ImGui::End();
        return;
    }
    view::FabricSettings& fabric = session.settings().fabric;
    const std::span<const BodyInfo> bodies = session.simulation().bodies();
    const view::FabricLegend& legend = session.legend();

    // --- The form the fabric is drawn in --------------------------------------------------------
    static constexpr std::array<view::FabricForm, 4> forms = {view::FabricForm::sheet, view::FabricForm::shells,
                                                              view::FabricForm::lattice, view::FabricForm::none};
    int form = static_cast<int>(std::ranges::find(forms, fabric.form) - forms.begin());
    bool form_changed = ImGui::RadioButton("Sheet", &form, 0);
    ImGui::SetItemTooltip("The familiar picture: a sheet over one plane, pushed down where clocks run slow.\n"
                          "It graphs the curvature of time, which is what makes slow-moving things fall and orbit.\n"
                          "A standard teaching picture; the Guide (Help menu) explains how to read it.");
    ImGui::SameLine();
    form_changed = ImGui::RadioButton("Shells", &form, 1) || form_changed;
    ImGui::SetItemTooltip("What the sheet graphs over one plane, in all of space: the surfaces on which\n"
                          "clocks run equally slow. Around a body they are shells, one inside the other.\n"
                          "The well is there in every direction.");
    ImGui::SameLine();
    form_changed = ImGui::RadioButton("Lattice", &form, 2) || form_changed;
    ImGui::SetItemTooltip("A grid of lines through the space around the bodies, drawn in towards them\n"
                          "by as much as there is more space there than flat space has.\n"
                          "It shows the curvature of space, in all three dimensions.\n"
                          "An illustration made for this program, not a standard picture of physics:\n"
                          "the effect is real, the way of drawing it is this program's own.");
    ImGui::SameLine();
    form_changed = ImGui::RadioButton("None", &form, 3) || form_changed;
    if (form_changed) {
        fabric.form = forms[static_cast<std::size_t>(form)];
    }
    if (fabric.form == view::FabricForm::shells) {
        draw_shell_controls(session);
        ImGui::End();
        return;
    }
    if (fabric.form == view::FabricForm::lattice) {
        draw_lattice_controls(session);
        ImGui::End();
        return;
    }
    if (fabric.form == view::FabricForm::none) {
        ImGui::TextDisabled("Only the bodies and their trails are drawn.");
        ImGui::End();
        return;
    }
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextDisabled("The depth of the sheet is how much clocks run slow at that place, in the gravity of the "
                        "bodies. That slowing of time is what makes slow things fall and orbit. It is graphed over "
                        "one plane through space; it is not the shape of space.");
    ImGui::PopTextWrapPos();

    // --- What is graphed ------------------------------------------------------------------------
    ImGui::SeparatorText("Field");
    const int followed = session.settings().focus_body;
    const bool can_fall = followed >= 0 && static_cast<std::size_t>(followed) < bodies.size();
    int frame = fabric.frame == view::FieldFrame::local ? 1 : 0;
    ImGui::BeginDisabled(!can_fall);
    const std::string local_label =
        std::format("As found falling with {}", body_name(bodies, followed, "the body followed"));
    bool frame_changed = ImGui::RadioButton(local_label.c_str(), &frame, 1);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("An observer falling freely with a body cannot feel the part of the other bodies' gravity\n"
                          "that is the same all over the neighbourhood: it makes everything there fall together.\n"
                          "Left out here: the value and the slope of the other bodies' field at the body followed.\n"
                          "What remains of them is their tide: the small difference between their pull on one side\n"
                          "and on the other. Astronomers' standard for clocks near a planet does the same\n"
                          "(the local reference systems of the International Astronomical Union).\n"
                          "Needs a body to follow: see Follow in the View panel.");
    frame_changed = ImGui::RadioButton("Whole field", &frame, 0) || frame_changed;
    ImGui::SetItemTooltip("The clock slowing due to every body, whole, against a clock far from all of them.\n"
                          "Near a planet the Sun's part is the largest, and slopes across the view.");
    if (frame_changed) {
        fabric.frame = frame == 1 ? view::FieldFrame::local : view::FieldFrame::barycentric;
    }

    static constexpr std::array<view::SheetPlane, 3> planes = {view::SheetPlane::ecliptic, view::SheetPlane::two_bodies,
                                                               view::SheetPlane::across_two_bodies};
    int plane = static_cast<int>(std::ranges::find(planes, fabric.plane) - planes.begin());
    if (ImGui::Combo("Plane", &plane, "Ecliptic, through the focus\0Through two bodies\0Across two bodies\0")) {
        fabric.plane = planes[static_cast<std::size_t>(plane)];
    }
    ImGui::SetItemTooltip(
        "The sheet shows the field in one plane: a slice through space. Any plane will do.\n"
        "Through two bodies: the plane that contains both and is otherwise closest to the ecliptic.\n"
        "Across two bodies: the plane through the first that is square to the line between them.\n"
        "The second is then straight above the first; turn off the flattening below to see it there.\n\n"
        "The views from above and from the side are above and beside this plane.");
    if (fabric.plane != view::SheetPlane::ecliptic) {
        body_combo("First body", bodies, fabric.plane_body_a);
        body_combo("Second body", bodies, fabric.plane_body_b);
    }
    ImGui::Checkbox("Flatten bodies onto the plane", &fabric.flatten);
    ImGui::SetItemTooltip("Bodies are rarely all in one plane.\n"
                          "On: each body is shown at its foot in the plane, with its well under it, like a map;\n"
                          "distances across the plane are true, heights above it are dropped.\n"
                          "Off: a true slice. Bodies off the plane float above it or hang below,\n"
                          "and dent it only as much as they slow clocks in the plane itself.");

    // --- The scale ------------------------------------------------------------------------------
    ImGui::SeparatorText("Scale");
    int transform = fabric.transform == DepthTransform::logarithmic ? 1 : 0;
    bool transform_changed = ImGui::RadioButton("Logarithmic", &transform, 1);
    ImGui::SetItemTooltip("Shallow wells are drawn in proportion, deep ones compressed,\n"
                          "so that wells of very different depth can be seen together.");
    ImGui::SameLine();
    transform_changed = ImGui::RadioButton("Linear", &transform, 0) || transform_changed;
    ImGui::SetItemTooltip("Depth in proportion to the slowing of clocks. Small wells beside deep ones vanish:\n"
                          "that is how small they are.");
    if (transform_changed) {
        fabric.transform = transform == 1 ? DepthTransform::logarithmic : DepthTransform::linear;
    }
    if (fabric.transform == DepthTransform::logarithmic) {
        const double least = view::limits::dynamic_range.least;
        const double most = view::limits::dynamic_range.most;
        ImGui::SliderScalar("Range", ImGuiDataType_Double, &fabric.dynamic_range, &least, &most, "1 : %.0f",
                            ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput);
        ImGui::SetItemTooltip("How much shallower than the deepest well a well can be and still stand out.");
    }
    const double flat = view::limits::depth.least;
    const double deep = view::limits::depth.most;
    ImGui::SliderScalar("Depth", ImGuiDataType_Double, &fabric.depth, &flat, &deep, "%.2f of the viewing distance",
                        ImGuiSliderFlags_AlwaysClamp);
    ImGui::Checkbox("Fit the scale to the view", &fabric.auto_range);
    ImGui::SetItemTooltip("On: the scale always runs from the shallowest to the deepest place on the sheet.\n"
                          "Off: the scale stays as it is, so that changes in the field show as changes in depth.");

    // --- How it is drawn ------------------------------------------------------------------------
    ImGui::SeparatorText("Drawing");
    ImGui::Combo("Detail", &fabric.detail, "Coarse\0Medium\0Fine\0");
    ImGui::SetItemTooltip("How finely the surface is sampled. Only the smoothness of its outline changes:\n"
                          "the field is worked out exactly at every point drawn, at every setting.");
    ImGui::Checkbox("Grid lines", &fabric.show_grid);
    ImGui::Checkbox("Flat grid to compare with", &fabric.show_flat_grid);
    ImGui::SetItemTooltip("The same grid lines, faintly, in the plane itself: the sheet as it would lie\n"
                          "with no well in it, at the level its depth is measured from.\n"
                          "Each of its lines is straight above the line of the sheet that it becomes.\n"
                          "It is left out where the sheet is within a few pixels of it.");
    const double clear = view::limits::opacity.least;
    const double solid = view::limits::opacity.most;
    ImGui::SliderScalar("Opacity", ImGuiDataType_Double, &fabric.opacity, &clear, &solid, "%.2f",
                        ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Below 1, bodies at the bottom of their wells show through the sheet in front of them.");

    // --- What the picture means, in numbers -------------------------------------------------------
    ImGui::SeparatorText("Legend");
    if (!legend.shown) {
        ImGui::TextDisabled("The sheet is not shown.");
        ImGui::End();
        return;
    }
    ImGui::PushTextWrapPos(0.0F);
    text("Depth {}.", describe_exaggeration(legend));
    ImGui::PopTextWrapPos();
    ImGui::SetItemTooltip("In true proportion, a place where clocks run slow by the fraction s would lie\n"
                          "s times the size of the view (the viewing distance) below the rest.\n"
                          "The factor is how many times deeper than that it is drawn.");
    if (legend.local_to >= 0) {
        text("Slowing against a clock falling with {},", body_name(bodies, legend.local_to, "the body"));
        text("far enough from it not to feel it.");
    } else {
        text("Slowing against a clock at rest, far from every body.");
    }

    if (ImGui::BeginTable("legend", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_RowBg)) {
        // Widths given outright: left to work them out from the contents, Dear ImGui divides
        // by the width of a table it has not laid out yet, and the panel's size is not a number.
        ImGui::TableSetupColumn("Depth", ImGuiTableColumnFlags_WidthStretch, 1.0F);
        ImGui::TableSetupColumn("Clocks slow by", ImGuiTableColumnFlags_WidthStretch, 1.1F);
        ImGui::TableSetupColumn("They lose", ImGuiTableColumnFlags_WidthStretch, 1.1F);
        ImGui::TableHeadersRow();
        for (const double fraction : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            const double depth = fraction * legend.deepest;
            const double slowing = legend.mapping.slowing(depth);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            text("{}", fraction == 0.0 ? std::string("level") : format_length(depth));
            ImGui::TableNextColumn();
            text("{}", format_power(slowing));
            ImGui::TableNextColumn();
            text("{}", format_time_lost(slowing));
        }
        ImGui::EndTable();
    }
    text("Grid lines every {}, main lines every {}.", format_length(legend.grid_spacing),
         format_length(10.0 * legend.grid_spacing));
    text("Sheet {} across.", format_length(2.0 * legend.sheet_radius));
    if (legend.flat_grid) {
        ImGui::PushTextWrapPos(0.0F);
        text("The faint flat grid is the level: the sheet as it would lie with no well in it.");
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
}

} // namespace stf::ui
