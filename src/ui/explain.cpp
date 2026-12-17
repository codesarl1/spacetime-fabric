// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The panels that explain the sheet: its cross-section, and the guide to what it is.
module;

#include <imgui.h>
#include <implot.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

module stf.ui;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.view;
import :plots;
import :widgets;

namespace stf::ui {

namespace {

// The step of the guide that is about the cut through the sheet, counted from 0.
constexpr std::size_t section_step = 4;

constexpr ImU32 sheet_line = IM_COL32(120, 190, 255, 255);   // the sheet in profile
constexpr ImU32 without_line = IM_COL32(205, 215, 235, 150); // the sheet without one body
constexpr ImU32 flat_line = IM_COL32(230, 170, 70, 190);     // the flat grid: amber, as in the picture

// One line of a profile for the plotting library: depth against distance, deeper being lower.
struct Profile {
    const std::vector<double>* along = nullptr;
    const std::vector<double>* depth = nullptr;
    double unit = 1.0; // metres to one of the axis's units
};

ImPlotPoint profile_point(int index, void* data) {
    const auto* profile = static_cast<const Profile*>(data);
    const auto i = static_cast<std::size_t>(index);
    return {(*profile->along)[i] / profile->unit, -(*profile->depth)[i]};
}

// A clock slowing with its sign, as a part of a sum: "+2.2 ms/day", "-0.31 ns/day".
std::string format_share(double slowing) {
    return (slowing < 0.0 ? "-" : "+") + format_time_lost(std::abs(slowing));
}

} // namespace

void Workspace::draw_section_panel(view::Session& session) {
    view::SectionSettings& cut = session.settings().section;
    // Asked to the front (show_panel), the panel is on its way there for a frame or two.
    const bool coming = section_coming_ > 0;
    section_coming_ = std::max(section_coming_ - 1, 0);
    if (!ImGui::Begin(section_title, &show_section_)) {
        cut.shown = coming; // out of sight, no cut is made
        ImGui::End();
        return;
    }
    if (coming || !ImGui::IsWindowAppearing()) {
        // In sight for a frame already, or asked for: the cut is made, from the next picture
        // on. (Not in the frame the panel merely appears in: at the start every panel does
        // for one frame, before the tab in front of it hides it, and a cut would flash
        // through the picture.)
        cut.shown = true;
    }
    const std::span<const BodyInfo> bodies = session.simulation().bodies();

    // --- Where to cut ------------------------------------------------------------------------
    const float wide = 8.0F * ImGui::GetFontSize();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Cut from");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(wide);
    body_combo("##cut-from", bodies, cut.body_a, nullptr);
    ImGui::SameLine();
    ImGui::TextUnformatted("through");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(wide);
    body_combo("##cut-through", bodies, cut.body_b, nullptr);
    ImGui::SameLine(0.0F, 2.0F * ImGui::GetFontSize());
    ImGui::TextUnformatted("Compare without");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(wide);
    body_combo("##cut-without", bodies, cut.without, "nothing");
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    ImGui::SetItemTooltip(
        "The sheet in profile, along the white line in the picture.\n"
        "Across: distance along that line. Down: how far the sheet is drawn below the flat grid, which is\n"
        "how much slower clocks run there. The numbers on the left are the time a clock loses.\n\n"
        "Every mass lowers the sheet around itself. Choose a body to compare without, and a second line\n"
        "shows the sheet as it would be without that body: the gap between the two is what the body does.\n"
        "Point at the profile to read what each body adds at that place.\n\n"
        "With the field shown as it is found falling with the followed body, a distant body adds only its\n"
        "tide: it lowers the sheet towards itself and away from itself, and raises it at right angles to that.");

    const std::optional<view::SheetPlan>& sheet = session.sheet();
    if (!sheet) {
        ImGui::TextDisabled("There is no sheet in the picture to cut.");
        if (ImGui::Button("Show the sheet")) {
            session.settings().fabric.form = view::FabricForm::sheet;
        }
        ImGui::End();
        return;
    }
    // The cut that was made with the picture; in the frame the panel comes into sight, when
    // the picture was drawn before it was asked for, the same cut made here.
    std::optional<view::SheetSection> made_here;
    const view::SheetSection* section = session.section() ? &*session.section() : nullptr;
    if (section == nullptr) {
        made_here = view::cut_sheet(*sheet, session.shown(), cut);
        section = &*made_here;
    }
    if (section->along.size() < 2) {
        ImGui::End();
        return;
    }

    // --- The profile -------------------------------------------------------------------------
    const double from = section->along.front();
    const double to = section->along.back();
    const view::LengthUnit unit = view::axis_unit(to - from);
    // Down the plot is depth. Where the sheet rises above its level (a tide does that), up.
    double deepest = 0.0;
    double highest = 0.0;
    for (const std::vector<double>* depths : {&section->depth, &section->depth_without}) {
        for (const double depth : *depths) {
            deepest = std::max(deepest, depth);
            highest = std::min(highest, depth);
        }
    }
    // A sheet drawn without depth is a level line; any scale shows that.
    const double range = deepest - highest > 0.0 ? deepest - highest : 1.0;

    const std::string first = body_name(bodies, section->through_a, "the middle of the sheet");
    const std::string across = std::format("distance from {} [{}]", first, unit.name);
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 size(-1.0F, std::max(ImGui::GetContentRegionAvail().y, 8.0F * line));

    // Round values of what a clock loses in a day down the left, where the sheet's own scale
    // puts them: as many as there is room for.
    const float room = std::max(ImGui::GetContentRegionAvail().y, 8.0F * line) - 4.5F * line;
    const auto marks = static_cast<std::size_t>(std::clamp(room / (1.5F * line), 1.0F, 6.0F));
    const std::vector<view::LevelTick> ticks = view::level_ticks(sheet->legend.mapping, deepest, marks, constants::day);
    std::vector<double> tick_places;
    std::vector<std::string> tick_words;
    std::vector<const char*> tick_labels;
    for (const view::LevelTick& tick : ticks) {
        tick_places.push_back(-tick.depth);
        tick_words.push_back(format_time_lost(tick.level));
    }
    for (const std::string& words : tick_words) {
        tick_labels.push_back(words.c_str());
    }

    watch_plot("##profile", profile_view_);
    if (ImPlot::BeginPlot("##profile", size, ImPlotFlags_NoMouseText | ImPlotFlags_NoMenus)) {
        ImPlot::SetupAxes(across.c_str(), "a clock loses", ImPlotAxisFlags_NoHighlight, ImPlotAxisFlags_NoHighlight);
        // All of the cut, as it changes with the bodies moving, unless a person has zoomed in
        // or moved it.
        if (profile_view_.following) {
            ImPlot::SetupAxisLimits(ImAxis_X1, from / unit.metres, to / unit.metres, ImPlotCond_Always);
            ImPlot::SetupAxisLimits(ImAxis_Y1, -(deepest + 0.06 * range), -highest + 0.2 * range, ImPlotCond_Always);
        }
        ImPlot::SetupAxisTicks(ImAxis_Y1, tick_places.data(), static_cast<int>(tick_places.size()), tick_labels.data());
        ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Outside | ImPlotLegendFlags_Horizontal);

        const double level = 0.0;
        ImPlot::PlotInfLines("flat grid", &level, 1,
                             {ImPlotProp_LineColor, flat_line, ImPlotProp_Flags, ImPlotInfLinesFlags_Horizontal});
        const int samples = static_cast<int>(section->along.size());
        if (!section->depth_without.empty()) {
            Profile without{.along = &section->along, .depth = &section->depth_without, .unit = unit.metres};
            const std::string label = std::format("without {}", body_name(bodies, section->without, "it"));
            ImPlot::PlotLineG(label.c_str(), profile_point, &without, samples, {ImPlotProp_LineColor, without_line});
        }
        Profile with{.along = &section->along, .depth = &section->depth, .unit = unit.metres};
        ImPlot::PlotLineG("the sheet", profile_point, &with, samples,
                          {ImPlotProp_LineColor, sheet_line, ImPlotProp_LineWeight, 2.0F});

        // The bodies along the cut: a name at the top and a faint line down to the sheet.
        // Names that would run into one another go on a second row, or are left out.
        ImDrawList* list = ImPlot::GetPlotDrawList();
        ImPlot::PushPlotClipRect();
        const float top = ImPlot::GetPlotPos().y;
        std::array<float, 2> row_end = {-1.0e9F, -1.0e9F};
        for (const view::SectionMark& mark : section->marks) {
            const std::string name = body_name(bodies, static_cast<int>(mark.body), "");
            const ImVec2 on_sheet = ImPlot::PlotToPixels(mark.along / unit.metres, -mark.depth);
            const float width = ImGui::CalcTextSize(name.c_str()).x;
            for (std::size_t row = 0; row < row_end.size(); ++row) {
                if (on_sheet.x - 0.5F * width < row_end[row] + 0.5F * ImGui::GetFontSize()) {
                    continue;
                }
                const float y = top + (0.2F + static_cast<float>(row)) * line;
                list->AddText(ImVec2(on_sheet.x - 0.5F * width, y), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
                list->AddLine(ImVec2(on_sheet.x, y + line), on_sheet, ImGui::GetColorU32(ImGuiCol_TextDisabled));
                row_end[row] = on_sheet.x + 0.5F * width;
                break;
            }
        }

        held_note(profile_view_);
        // Under the mouse: the sheet at that place, taken apart into what each body adds.
        if (ImPlot::IsPlotHovered()) {
            const double along = std::clamp(ImPlot::GetPlotMousePos().x * unit.metres, from, to);
            const view::SectionReading reading = view::read_section(*sheet, *section, along);
            const ImVec2 at = ImPlot::PlotToPixels(along / unit.metres, -reading.depth);
            list->AddLine(ImVec2(at.x, top), ImVec2(at.x, top + ImPlot::GetPlotSize().y), IM_COL32(255, 255, 255, 70));
            list->AddCircleFilled(at, 3.5F, sheet_line);
            if (ImGui::BeginTooltip()) {
                text("{} {} {}", view::describe_length(std::abs(along)), along < 0.0 ? "before" : "from", first);
                text("A clock here loses {}", format_time_lost(reading.level));
                if (sheet->legend.local_to >= 0) {
                    ImGui::TextDisabled("compared with one falling with %s, far from it",
                                        body_name(bodies, sheet->legend.local_to, "the body").c_str());
                }
                ImGui::Separator();
                const std::size_t listed = std::min<std::size_t>(reading.shares.size(), 6);
                if (ImGui::BeginTable("##shares", 2)) {
                    for (std::size_t i = 0; i < listed; ++i) {
                        const view::SectionShare& share = reading.shares[i];
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(body_name(bodies, static_cast<int>(share.body), "?").c_str());
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(format_share(share.share).c_str());
                    }
                    ImGui::EndTable();
                }
                if (reading.shares.size() > listed) {
                    ImGui::TextDisabled("and %d smaller", static_cast<int>(reading.shares.size() - listed));
                }
                ImGui::TextDisabled("+ lowers the sheet, - raises it");
                ImGui::TextDisabled("scroll: zoom  drag: move  right-drag: a box  double-click: all");
                ImGui::EndTooltip();
            }
        }
        ImPlot::PopPlotClipRect();
        ImPlot::EndPlot();
    }
    ImGui::End();
}

void Workspace::start_guide(view::Session& session, std::size_t step) {
    guide_.start(session, step);
    show_guide();
}

void Workspace::show_guide() {
    show_panel(guide_title);
    if (guide_.running() && guide_.step() == section_step) {
        show_panel(section_title); // the step is about what that panel shows
    }
}

void Workspace::draw_guide_panel(view::Session& session) {
    if (!ImGui::Begin(guide_title, &show_guide_)) {
        ImGui::End();
        return;
    }
    const view::GuideFacts facts = view::guide_facts(session);
    const std::span<const view::GuideStep> steps = view::guide_steps();

    if (!guide_.running()) {
        heading("What is the sheet?");
        ImGui::Spacing();
        paragraphs(view::guide_introduction());
        ImGui::Spacing();
        ImGui::BeginDisabled(facts.big < 0);
        if (ImGui::Button("Start")) {
            start_guide(session, 0);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (facts.big < 0) {
            ImGui::TextDisabled("It takes two bodies to tell.");
        } else {
            ImGui::TextDisabled("%s", view::fill("Told with {big} and {small}.", facts).c_str());
            ImGui::SetItemTooltip("The two bodies of the orbit chosen in the Diagnostics panel.");
        }
        ImGui::End();
        return;
    }

    // Where in the guide, and the way on, above the text: they stay in sight however long it is.
    const std::size_t step = guide_.step();
    ImGui::BeginDisabled(step == 0);
    if (ImGui::Button("Back")) {
        start_guide(session, step - 1);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(step + 1 >= steps.size());
    if (ImGui::Button("Next")) {
        start_guide(session, step + 1);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Leave")) {
        guide_.leave(session);
    }
    ImGui::SetItemTooltip("End the guide and put the view back as it was.");
    ImGui::SameLine();
    ImGui::TextDisabled("Step %d of %d", static_cast<int>(step) + 1, static_cast<int>(steps.size()));
    ImGui::Separator();

    ImGui::BeginChild("##guide-text");
    heading(view::fill(steps[step].title, facts));
    ImGui::Spacing();
    paragraphs(view::fill(steps[step].text, facts));
    ImGui::EndChild();
    ImGui::End();
}

} // namespace stf::ui
