// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The picture of the scene in its panel, the buttons in its corner, and the View panel.

module;

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

// Text with a dark outline, readable over any part of the scene.
void draw_label(ImDrawList* list, ImVec2 position, ImU32 color, std::string_view label) {
    const char* begin = label.data();
    const char* end = begin + label.size();
    list->AddText(ImVec2(position.x + 1.0F, position.y + 1.0F), IM_COL32(0, 0, 0, 200), begin, end);
    list->AddText(position, color, begin, end);
}

// The buttons in a corner of the picture: the standard views, the kind of projection, and back
// to the body followed. `corner` is the bottom right corner of the picture.
void draw_view_buttons(view::Session& session, ImVec2 corner) {
    struct Choice {
        const char* label;
        view::Outlook outlook;
        const char* about;
    };
    static constexpr std::array<Choice, 4> choices = {{
        {"Oblique", view::Outlook::oblique,
         "In perspective, from 30 degrees above the plane:\nhow a scenario is first seen."},
        {"Above", view::Outlook::above,
         "Straight down on the plane, without perspective: a plan.\nThe squares of the grid are squares in the "
         "picture."},
        {"Side", view::Outlook::side,
         "Along the plane, without perspective: the sheet edge-on.\nIts wells hang below the line of the flat grid."},
        {"Isometric", view::Outlook::isometric,
         "Without perspective, from the direction in which\nthe three axes of space look equally long."},
    }};
    gfx::OrbitCamera& camera = session.camera();
    const char* projection = camera.orthographic ? "Orthographic" : "Perspective";
    const bool panned = !session.settings().focus_offset.isZero();

    const float em = ImGui::GetFontSize();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.5F * em, 0.25F * em));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.3F * em, 0.0F));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 32, 48, 215));
    const ImGuiStyle& style = ImGui::GetStyle();
    const auto width_of = [&](const char* label) { return ImGui::CalcTextSize(label).x + 2.0F * style.FramePadding.x; };
    float total = width_of(projection) + width_of("Centre") + 2.0F * style.ItemSpacing.x + 0.6F * em;
    for (const Choice& choice : choices) {
        total += width_of(choice.label) + style.ItemSpacing.x;
    }
    const float margin = 0.6F * em;
    ImGui::SetCursorScreenPos(ImVec2(corner.x - margin - total, corner.y - margin - ImGui::GetFrameHeight()));
    for (const Choice& choice : choices) {
        if (ImGui::Button(choice.label)) {
            session.look_from(choice.outlook);
        }
        ImGui::SetItemTooltip("%s", choice.about);
        ImGui::SameLine();
    }
    ImGui::SameLine(0.0F, 0.6F * em);
    if (ImGui::Button(projection)) {
        camera.orthographic = !camera.orthographic;
    }
    ImGui::SetItemTooltip("Perspective: as an eye sees, farther things smaller.\n"
                          "Orthographic: everything the same size however far away,\n"
                          "so that lengths can be compared across the picture.\nClick to change.");
    ImGui::SameLine();
    ImGui::BeginDisabled(!panned);
    if (ImGui::Button("Centre")) {
        session.recentre();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Look straight at the body followed again,\nafter the view has been moved.");
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// The scale of the picture, in its bottom left corner: a bar of a round length with it in
// words and, under it, how large the squares of the sheet's grid are (`grid_spacing` between
// its lines; nothing if no grid is drawn). Returns the top of what it drew.
float draw_scale(ImDrawList* list, const gfx::OrbitCamera& camera, ImVec2 corner, float units_per_pixel,
                 double viewport_height, double grid_spacing) {
    const float em = ImGui::GetFontSize();
    const view::ScaleBar bar =
        view::fit_scale_bar(camera, viewport_height, static_cast<double>(11.0F * em / units_per_pixel));
    if (!(bar.length > 0.0)) {
        return corner.y;
    }
    const float length = static_cast<float>(bar.pixels) * units_per_pixel;
    std::string label = view::describe_length(bar.length);
    if (const std::string astronomical = view::describe_length_in_au(bar.length); !astronomical.empty()) {
        label += std::format("  ({})", astronomical);
    }
    // In perspective the scale holds at one distance only; say which.
    const std::string_view where = camera.orthographic ? "" : "at the centre of the view";
    const ImVec2 label_size = ImGui::CalcTextSize(label.data(), label.data() + label.size());
    const ImVec2 where_size = ImGui::CalcTextSize(where.data(), where.data() + where.size());

    // The squares of the grid: a small and a large one drawn as they look, each with its size.
    struct Square {
        float side;
        ImU32 ink;
        std::string size;
    };
    std::vector<Square> squares;
    if (grid_spacing > 0.0) {
        const view::GridSizes sizes = view::describe_grid(grid_spacing);
        squares.push_back({0.5F * em, IM_COL32(150, 170, 215, 255), "small squares of the grid: " + sizes.small});
        squares.push_back({0.85F * em, IM_COL32(235, 240, 250, 255), "large squares: " + sizes.large});
    }
    const float row = ImGui::GetTextLineHeight() + 0.1F * em;
    const float beside = 1.3F * em; // room for the squares, left of their sizes
    const float gap = 0.5F * em;    // between the bar and the squares

    const float margin = 0.75F * em;
    const float padding = 0.35F * em;
    const float tick = 0.4F * em;
    float widest = std::max({length, label_size.x, where_size.x});
    for (const Square& square : squares) {
        widest = std::max(widest,
                          beside + ImGui::CalcTextSize(square.size.data(), square.size.data() + square.size.size()).x);
    }
    const float below = squares.empty() ? 0.0F : gap + row * static_cast<float>(squares.size());
    const float above = tick + 0.25F * em + label_size.y + (where.empty() ? 0.0F : where_size.y);
    const ImVec2 start(corner.x + margin + padding, corner.y - margin - padding - below); // the bar's left end
    const float box_top = start.y - above - padding;
    list->AddRectFilled(ImVec2(start.x - padding, box_top),
                        ImVec2(start.x + widest + padding, start.y + below + padding), IM_COL32(8, 10, 16, 170), 3.0F);
    const ImU32 ink = IM_COL32(235, 240, 250, 255);
    const ImU32 muted = IM_COL32(170, 190, 225, 255);
    const float y = start.y - 1.0F;
    list->AddLine(ImVec2(start.x, y), ImVec2(start.x + length, y), ink, 2.0F);
    list->AddLine(ImVec2(start.x + 1.0F, y), ImVec2(start.x + 1.0F, y - tick), ink, 2.0F);
    list->AddLine(ImVec2(start.x + length - 1.0F, y), ImVec2(start.x + length - 1.0F, y - tick), ink, 2.0F);
    ImVec2 text_at(start.x, start.y - tick - 0.25F * em - label_size.y);
    draw_label(list, text_at, ink, label);
    if (!where.empty()) {
        text_at.y -= where_size.y;
        draw_label(list, text_at, muted, where);
    }
    float top = start.y + gap;
    for (const Square& square : squares) {
        const ImVec2 at(start.x + 0.5F * (0.85F * em - square.side),
                        top + 0.5F * (ImGui::GetTextLineHeight() - square.side));
        list->AddRect(at, ImVec2(at.x + square.side, at.y + square.side), square.ink, 0.0F, ImDrawFlags_None, 1.5F);
        draw_label(list, ImVec2(start.x + beside, top), muted, square.size);
        top += row;
    }
    return box_top;
}

// The colour scale of the trails, when they are coloured by a quantity: what it is and from
// what it is measured, the scale, and the values at its ends. Its bottom is at `bottom`.
void draw_trail_scale(ImDrawList* list, const view::TrailLegend& legend, std::span<const BodyInfo> bodies, float left,
                      float bottom) {
    const view::TrailQuantity& quantity = view::trail_quantity(legend.color);
    const auto name = [&](int index) { return std::string(bodies[static_cast<std::size_t>(index)].name); };
    const bool one = legend.colored >= 0 && static_cast<std::size_t>(legend.colored) < bodies.size();
    std::string title = std::format("{}{}", one ? name(legend.colored) + "'s trail: " : "Trails: ", quantity.name);
    if (quantity.from_a_body) {
        const bool from_body =
            legend.measured_from >= 0 && static_cast<std::size_t>(legend.measured_from) < bodies.size();
        title +=
            from_body ? std::format(", from {}", name(legend.measured_from)) : std::string(", from the barycentre");
    }
    const std::string low = view::describe_trail_value(legend.color, legend.lowest);
    const std::string high = view::describe_trail_value(legend.color, legend.highest);
    const std::string middle = legend.two_sided ? std::string("0") : std::string();
    std::string range;
    if (legend.two_sided) {
        range = std::format("closer (blue) or away (red); along the trails {} to {}",
                            view::describe_trail_value(legend.color, legend.least),
                            view::describe_trail_value(legend.color, legend.most));
    }

    const float em = ImGui::GetFontSize();
    const float margin = 0.75F * em;
    const float padding = 0.35F * em;
    const float bar_width = 14.0F * em;
    const float bar_height = 0.6F * em;
    const float line = ImGui::GetTextLineHeight();
    const float title_width = ImGui::CalcTextSize(title.c_str()).x;
    const float range_width = ImGui::CalcTextSize(range.c_str()).x;
    const float widest = std::max({bar_width, title_width, range_width});
    const float height = line + 0.25F * em + bar_height + 0.15F * em + line + (range.empty() ? 0.0F : line);
    const ImVec2 at(left + margin + padding, bottom - 0.5F * em - padding - height);
    list->AddRectFilled(ImVec2(at.x - padding, at.y - padding),
                        ImVec2(at.x + widest + padding, at.y + height + padding), IM_COL32(8, 10, 16, 170), 3.0F);
    const ImU32 ink = IM_COL32(235, 240, 250, 255);
    const ImU32 muted = IM_COL32(170, 190, 225, 255);
    draw_label(list, at, ink, title);
    // The scale, in narrow strips each of one colour.
    const float bar_top = at.y + line + 0.25F * em;
    constexpr int strips = 48;
    for (int s = 0; s < strips; ++s) {
        const float x0 = at.x + bar_width * static_cast<float>(s) / strips;
        const float x1 = at.x + bar_width * static_cast<float>(s + 1) / strips;
        const gfx::Color c = view::trail_scale_color((static_cast<double>(s) + 0.5) / strips, legend.two_sided);
        list->AddRectFilled(ImVec2(x0, bar_top), ImVec2(x1 + 0.5F, bar_top + bar_height),
                            ImGui::ColorConvertFloat4ToU32(ImVec4(c.r, c.g, c.b, 1.0F)));
    }
    const float values_top = bar_top + bar_height + 0.15F * em;
    draw_label(list, ImVec2(at.x, values_top), muted, low);
    if (!middle.empty()) {
        const float w = ImGui::CalcTextSize(middle.c_str()).x;
        draw_label(list, ImVec2(at.x + 0.5F * (bar_width - w), values_top), muted, middle);
    }
    draw_label(list, ImVec2(at.x + bar_width - ImGui::CalcTextSize(high.c_str()).x, values_top), muted, high);
    if (!range.empty()) {
        draw_label(list, ImVec2(at.x, values_top + line), muted, range);
    }
}

// What the panel shows while the renderer prepares to draw the scene (compiles its shaders):
// what it is doing and how far it has got, in the middle of the panel.
void draw_preparation(ImDrawList* list, const gfx::Preparation& preparation, const gfx::AdapterInfo& adapter,
                      ImVec2 origin, ImVec2 size) {
    list->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(8, 10, 16, 255));
    if (preparation.seconds < 0.3) {
        return; // usually over by then: a moment's wait is not worth a word
    }
    const ImU32 plain = IM_COL32(225, 228, 235, 255);
    const ImU32 muted = IM_COL32(170, 190, 225, 255);
    std::string waiting;
    for (const std::string_view what : preparation.waiting) {
        waiting += waiting.empty() ? "" : ", ";
        waiting += what;
    }
    const std::vector<std::pair<ImU32, std::string>> lines = {
        {plain, std::format("Compiling the shaders for {} ({}): {} of {} ready, {:.0f} s", adapter.device,
                            gfx::to_string(adapter.api), preparation.done, preparation.total, preparation.seconds)},
        {muted, std::format("still compiling what draws {}", waiting)},
        {muted, preparation.kept
                    ? std::string("They are kept: later starts with this GPU and driver need not wait.")
                    : std::string("They are not kept (no shader cache): the next start compiles them again.")},
        {muted, std::string("The simulation starts when the picture can be drawn.")},
    };
    const float line_height = ImGui::GetTextLineHeightWithSpacing();
    float widest = 0.0F;
    for (const auto& [color, content] : lines) {
        widest = std::max(widest, ImGui::CalcTextSize(content.data(), content.data() + content.size()).x);
    }
    const float bar_height = 0.5F * line_height;
    const float block_height = line_height * static_cast<float>(lines.size()) + 2.0F * bar_height;
    ImVec2 at(origin.x + std::max(0.5F * (size.x - widest), 8.0F),
              origin.y + std::max(0.5F * (size.y - block_height), 8.0F));
    draw_label(list, at, plain, lines.front().second);
    at.y += line_height + 0.25F * bar_height;
    const float filled =
        preparation.total > 0 ? static_cast<float>(preparation.done) / static_cast<float>(preparation.total) : 0.0F;
    list->AddRectFilled(at, ImVec2(at.x + widest, at.y + bar_height), IM_COL32(40, 46, 60, 255), 2.0F);
    list->AddRectFilled(at, ImVec2(at.x + widest * filled, at.y + bar_height), IM_COL32(110, 150, 220, 255), 2.0F);
    at.y += bar_height + 0.75F * bar_height;
    for (std::size_t line = 1; line < lines.size(); ++line) {
        draw_label(list, at, lines[line].first, lines[line].second);
        at.y += line_height;
    }
}

} // namespace

void Workspace::draw_viewport(view::Session& session, gfx::Renderer& renderer) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    const bool visible =
        ImGui::Begin(viewport_title, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (!visible || size.x < 1.0F || size.y < 1.0F) {
        ImGui::End();
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 density = io.DisplayFramebufferScale; // framebuffer pixels per ImGui unit
    const auto width = static_cast<std::uint32_t>(std::lround(size.x * density.x));
    const auto height = static_cast<std::uint32_t>(std::lround(size.y * density.y));
    viewport_size_ = {width, height};

    // Before the renderer can draw the scene, what it is doing to get there.
    if (const std::optional<gfx::Preparation> preparation = renderer.preparing()) {
        draw_preparation(ImGui::GetWindowDrawList(), *preparation, renderer.adapter(), origin, size);
        ImGui::End();
        return;
    }

    // The mouse acts on the camera through an invisible button covering the picture. The
    // view's own buttons, drawn later, lie on top of it.
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("scene", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    gfx::OrbitCamera& camera = session.camera();
    if (ImGui::IsItemActive() && (io.MouseDelta.x != 0.0F || io.MouseDelta.y != 0.0F)) {
        // What a drag does is the user's to say (the Preferences panel): by the button it is
        // made with, or with Shift held.
        const int button = ImGui::IsMouseDown(ImGuiMouseButton_Left)    ? 0
                           : ImGui::IsMouseDown(ImGuiMouseButton_Right) ? 1
                                                                        : 2;
        switch (mouse_.drag(button, io.KeyShift)) {
        case view::Drag::turn: {
            // The scene turns with the mouse: half a turn across the width of the panel.
            const double per_unit = 3.141592653589793 / static_cast<double>(std::max(size.x, 1.0F));
            camera.orbit(-static_cast<double>(io.MouseDelta.x) * per_unit,
                         static_cast<double>(io.MouseDelta.y) * per_unit);
            break;
        }
        case view::Drag::move:
            // What is under the mouse goes with it.
            session.pan(static_cast<double>(io.MouseDelta.x * density.x),
                        static_cast<double>(io.MouseDelta.y * density.y), static_cast<double>(height));
            break;
        case view::Drag::zoom:
            // Up comes closer: a tenth of the panel's height does what a notch of the wheel does.
            camera.zoom(mouse_.zoom_factor(-static_cast<double>(io.MouseDelta.y) /
                                           (0.1 * static_cast<double>(std::max(size.y, 1.0F)))));
            break;
        case view::Drag::nothing:
            break;
        }
    }
    if (hovered && io.MouseWheel != 0.0F) {
        camera.zoom(mouse_.zoom_factor(static_cast<double>(io.MouseWheel)));
    }

    // Draw the scene as it is now, with this frame's camera, and place it in the panel.
    renderer.render_scene(session.compose(width, height));
    renderer.show_scene(origin.x, origin.y, origin.x + size.x, origin.y + size.y);

    // Labels on top of it. Bodies that are close together on screen (the Moon beside the
    // Earth, seen from afar) get their labels stacked instead of printed over each other.
    ImDrawList* list = ImGui::GetWindowDrawList();
    const std::span<const BodyInfo> bodies = session.simulation().bodies();
    const double mouse_x = static_cast<double>((io.MousePos.x - origin.x) * density.x);
    const double mouse_y = static_cast<double>((io.MousePos.y - origin.y) * density.y);
    const std::optional<std::size_t> under_mouse = hovered ? session.body_at(mouse_x, mouse_y) : std::nullopt;
    const float line_height = ImGui::GetTextLineHeight();
    label_boxes_.clear();
    for (const view::BodyMarker& marker : session.markers()) {
        if (!marker.in_front || marker.body >= bodies.size()) {
            continue;
        }
        const float x = origin.x + static_cast<float>(marker.screen.x) / density.x;
        const float y = origin.y + static_cast<float>(marker.screen.y) / density.y;
        const float radius = static_cast<float>(marker.radius_pixels) / density.x;
        if (x < origin.x || x > origin.x + size.x || y < origin.y || y > origin.y + size.y) {
            continue;
        }
        const bool highlighted = under_mouse == marker.body;
        if (highlighted) {
            list->AddCircle(ImVec2(x, y), radius + 4.0F, IM_COL32(255, 255, 255, 200), 0, 1.5F);
        } else if (radius < 8.0F) {
            // A ring around a body that is only a dot: it says where the body is even when
            // the wall of a well on the sheet is in front of it.
            list->AddCircle(ImVec2(x, y), radius + 4.0F, IM_COL32(210, 215, 225, 110), 0, 1.0F);
        }

        const std::string_view name = bodies[marker.body].name;
        const ImVec2 extent = ImGui::CalcTextSize(name.data(), name.data() + name.size());
        ImVec2 corner(x + radius + 6.0F, y - 0.5F * line_height);
        const auto overlaps = [&](const LabelBox& box) {
            return corner.x < box.x1 && corner.x + extent.x > box.x0 && corner.y < box.y1 &&
                   corner.y + extent.y > box.y0;
        };
        for (int attempt = 0; attempt < 8 && std::ranges::any_of(label_boxes_, overlaps); ++attempt) {
            corner.y += line_height;
        }
        label_boxes_.push_back({corner.x, corner.y, corner.x + extent.x, corner.y + extent.y});
        draw_label(list, corner, highlighted ? IM_COL32(255, 255, 255, 255) : IM_COL32(210, 215, 225, 230), name);
    }
    if (under_mouse && hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        session.focus_on(static_cast<int>(*under_mouse));
    }

    // What is on display, in the corner, on a dark ground so that it reads over the grid.
    const Pacer& pacer = session.pacer();
    const ImU32 plain = IM_COL32(225, 228, 235, 255);
    const ImU32 warning = IM_COL32(255, 190, 80, 255);
    std::vector<std::pair<ImU32, std::string>> lines;
    lines.emplace_back(plain, session.simulation().scenario().name);
    lines.emplace_back(plain, std::format("{} TDB", format_date(session.display_julian_date())));
    if (const auto& impact = session.simulation().impact()) {
        lines.emplace_back(warning,
                           view::describe(*impact, session.simulation().scenario()) + " The simulation stops there.");
    } else if (!session.simulation().last_step().converged) {
        lines.emplace_back(warning, "Stopped: a step did not converge. Use a smaller step.");
    } else if (pacer.paused()) {
        lines.emplace_back(warning, "Paused");
    } else {
        lines.emplace_back(plain, std::format("1 s shows {}", format_duration(pacer.time_warp())));
        if (session.last_update().behind) {
            lines.emplace_back(warning,
                               "The computer cannot keep up with this time warp; time is running slower than asked.");
        }
    }
    // The sheet is a graph with a scale, not a picture of space: say so wherever it is shown.
    if (const view::FabricLegend& legend = session.legend(); legend.shown) {
        const ImU32 muted = IM_COL32(170, 190, 225, 255);
        const bool flat = session.settings().fabric.depth <= 0.0;
        lines.emplace_back(
            muted, flat ? std::string("Sheet: drawn flat, as a map; its colour is how much clocks run slow")
                        : std::format("Sheet: depth = how much clocks run slow, {}", describe_exaggeration(legend)));
        // The bottom of the well of a body too small to see is not in the picture: say so.
        const std::string_view unseen = legend.bottom_out_of_sight ? ", too narrow to see from here" : "";
        if (legend.at_horizon) {
            lines.emplace_back(muted, std::format("{}: the horizon of a black hole, where clocks stand still{}",
                                                  flat ? "slowest" : "deepest", unseen));
        } else {
            lines.emplace_back(muted,
                               std::format("{}: {} ({}) {}{}", flat ? "slowest" : "deepest",
                                           format_power(legend.deepest_slowing - legend.mapping.floor),
                                           format_time_lost(legend.deepest_slowing - legend.mapping.floor),
                                           flat ? "more than at the edge" : "below the level of the sheet", unseen));
        }
        if (legend.flat_grid) {
            lines.emplace_back(muted, "faint flat grid: the level of the sheet, where it would lie with no well in it");
        }
    }
    // The shells are where they are; what needs saying is what they are surfaces of.
    if (const view::ShellLegend& shells = session.shell_legend(); shells.shown) {
        const ImU32 muted = IM_COL32(170, 190, 225, 255);
        if (shells.shells.empty()) {
            lines.emplace_back(
                muted, "Shells: none close around the body followed in a view this wide (see the Fabric panel)");
        } else {
            lines.emplace_back(muted,
                               std::format("Shells: surfaces on which clocks run equally slow, by {} (outermost) to {}",
                                           format_power(shells.shells.front().slowing),
                                           format_power(shells.shells.back().slowing)));
            lines.emplace_back(muted, shells.cut
                                          ? "cut open along the plane: the cut edges are the sheet's contour lines"
                                          : "bright lines: where they cross the plane of the sheet");
        }
    }
    // So is the lattice: its lines are where they are by a rule, and by an exaggerated amount.
    if (const view::LatticeLegend& lattice = session.lattice_legend(); lattice.shown) {
        const ImU32 muted = IM_COL32(170, 190, 225, 255);
        if (lattice.gamma == 0.0) {
            lines.emplace_back(muted, "Lattice: in Newton's gravity space is flat; nothing draws the lines in");
        } else if (lattice.strongest < 0) {
            lines.emplace_back(muted, "Lattice: the regular grid of flat space");
        } else {
            lines.emplace_back(
                muted, std::format("Lattice: lines drawn in by the extra space around masses, exaggerated \u00d7{}",
                                   format_power(lattice.exaggeration)));
        }
        lines.emplace_back(muted, std::format("lines {} apart; bright where {}", format_length(lattice.spacing),
                                              lattice.color == view::LatticeColor::clock_slowing
                                                  ? "clocks run slowest"
                                                  : "spacetime is curved most (tides)"));
    }
    const float margin = 8.0F;
    const float padding = 4.0F;
    float widest = 0.0F;
    for (const auto& [color, content] : lines) {
        widest = std::max(widest, ImGui::CalcTextSize(content.data(), content.data() + content.size()).x);
    }
    ImVec2 cursor(origin.x + margin, origin.y + margin);
    list->AddRectFilled(
        ImVec2(cursor.x - padding, cursor.y - padding),
        ImVec2(cursor.x + widest + padding, cursor.y + line_height * static_cast<float>(lines.size()) + padding),
        IM_COL32(8, 10, 16, 170), 3.0F);
    for (const auto& [color, content] : lines) {
        draw_label(list, cursor, color, content);
        cursor.y += line_height;
    }

    // The size of things, in the corner: a scale, and how large the squares of the sheet's
    // grid are. Nothing is written on the sheet itself.
    const float units_per_pixel = 1.0F / density.x;
    const std::optional<view::SheetPlan>& drawn_sheet = session.sheet();
    const double grid_spacing =
        drawn_sheet && session.settings().fabric.show_grid ? drawn_sheet->layout.grid_spacing : 0.0;
    const float scale_top = draw_scale(list, session.drawn_camera(), ImVec2(origin.x, origin.y + size.y),
                                       units_per_pixel, static_cast<double>(height), grid_spacing);
    if (const view::TrailLegend& trails = session.trail_legend(); trails.shown) {
        draw_trail_scale(list, trails, session.simulation().bodies(), origin.x, scale_top);
    }
    draw_view_buttons(session, ImVec2(origin.x + size.x, origin.y + size.y));
    ImGui::End();
}

void Workspace::draw_view_panel(view::Session& session) {
    if (!ImGui::Begin(view_title, &show_view_)) {
        ImGui::End();
        return;
    }
    view::ViewSettings& settings = session.settings();
    const std::span<const BodyInfo> bodies = session.simulation().bodies();

    ImGui::SeparatorText("Camera");
    int focus = settings.focus_body;
    if (body_combo("Follow", bodies, focus)) {
        session.focus_on(focus);
    }
    if (ImGui::Button("Show everything")) {
        session.frame_all();
    }
    text("Viewing distance {}", format_length(session.camera().distance));
    if (const double beside = settings.focus_offset.norm(); beside > 0.0) {
        text("Looking {} beside {}", view::describe_length(beside),
             body_name(bodies, settings.focus_body, "the barycentre"));
        ImGui::SameLine();
        if (ImGui::SmallButton("Centre")) {
            session.recentre();
        }
    }
    ImGui::Checkbox("Orthographic (no perspective)", &session.camera().orthographic);
    ImGui::SetItemTooltip("Everything is drawn the same size however far away it is,\n"
                          "so that lengths can be compared across the picture.\n"
                          "The buttons in the corner of the picture turn it to the\n"
                          "views of a technical drawing: from above, from the side, isometric.");
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextDisabled("%s", mouse_.description().c_str());
    ImGui::PopTextWrapPos();
    ImGui::SetItemTooltip("The mouse is set up in the Preferences panel.");

    ImGui::SeparatorText("Bodies");
    const double true_size = view::limits::body_scale.least;
    const double largest = view::limits::body_scale.most;
    const std::string scale_label =
        settings.body_scale == 1.0 ? std::string("true size") : std::format("{:.3g} x true size", settings.body_scale);
    ImGui::SliderScalar("Size", ImGuiDataType_Double, &settings.body_scale, &true_size, &largest, scale_label.c_str(),
                        ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput);
    ImGui::SetItemTooltip("Enlarges the bodies only, for visibility.\nDistances and the physics are not affected.");
    const double no_marker = view::limits::min_body_pixels.least;
    const double largest_marker = view::limits::min_body_pixels.most;
    ImGui::SliderScalar("Marker", ImGuiDataType_Double, &settings.min_body_pixels, &no_marker, &largest_marker,
                        "%.1f px", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Bodies too small to see are drawn as dots of this radius.");

    ImGui::SeparatorText("Trails");
    ImGui::Checkbox("Show trails", &settings.show_trails);
    body_combo("Relative to", bodies, settings.trail_frame);
    ImGui::SetItemTooltip("Trails show where each body has been as seen from this body:\n"
                          "relative to the Earth, the Moon's trail is its orbit around the Earth.");
    const view::TrailQuantity& quantity = view::trail_quantity(settings.trail_color);
    if (ImGui::BeginCombo("Colour by", std::string(quantity.name).c_str())) {
        for (const view::TrailQuantity& other : view::trail_quantities()) {
            if (ImGui::Selectable(std::string(other.name).c_str(), other.color == settings.trail_color)) {
                settings.trail_color = other.color;
            }
            ImGui::SetItemTooltip("%s", std::string(other.meaning).c_str());
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Colours each point of a trail by a quantity of the body when it was there,\n"
                          "read on the colour scale under the picture's other legends.");
    if (settings.trail_color != view::TrailColor::body) {
        if (quantity.from_a_body) {
            body_combo("Measured from", bodies, settings.trail_measured_from);
            ImGui::SetItemTooltip("The body the distance, speed or energy is measured from;\n"
                                  "from the barycentre, energies count the pull of every other body.");
        }
        body_combo("Coloured", bodies, settings.trail_colored, "Every body's trail");
        ImGui::SetItemTooltip("One body's trail alone has a scale of its own: the Moon's,\n"
                              "measured from the Earth, shows its nearest and farthest points.\n"
                              "The other trails keep their bodies' colours.");
    }
    ImGui::SliderFloat("Fade", &settings.trail_fade, static_cast<float>(view::limits::trail_fade.least),
                       static_cast<float>(view::limits::trail_fade.most), "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Width", &settings.line_width, static_cast<float>(view::limits::line_width.least),
                       static_cast<float>(view::limits::line_width.most), "%.1f px", ImGuiSliderFlags_AlwaysClamp);
    ImGui::End();
}

} // namespace stf::ui
