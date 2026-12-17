// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The workspace: the panels and where they are laid out, the menu bar, and which panels are
// shown.

module;

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder: arranging the panels the first time

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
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

void apply_style(float scale, std::string_view font) {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0F;
    style.FrameRounding = 3.0F;
    style.GrabRounding = 3.0F;
    style.TabRounding = 3.0F;
    style.WindowBorderSize = 1.0F;
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    load_fonts(font);
}

void Workspace::draw(view::Session& session, gfx::Renderer& renderer, const FrameInfo& info) {
    note_frame(session, info);
    draw_menu_bar(session, renderer, info);

    // The dock space fills the window below the menu bar. The first time (or when asked) the
    // panels are arranged around the viewport; after that the arrangement is the user's.
    const ImGuiViewport* main_viewport = ImGui::GetMainViewport();
    const ImGuiID dockspace = ImGui::GetID("stf-dockspace");
    if (rebuild_layout_ || ImGui::DockBuilderGetNode(dockspace) == nullptr) {
        rebuild_layout_ = false;
        ImGui::DockBuilderRemoveNode(dockspace);
        ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspace, main_viewport->WorkSize);
        // Controls down the left, the picture in the middle, what is measured along the
        // bottom. Where panels share a place they are tabs.
        ImGuiID side = 0;
        ImGuiID centre = 0;
        ImGui::DockBuilderSplitNode(dockspace, ImGuiDir_Left, 0.26F, &side, &centre);
        ImGuiID side_bottom = 0;
        ImGuiID side_top = 0;
        ImGui::DockBuilderSplitNode(side, ImGuiDir_Down, 0.42F, &side_bottom, &side_top);
        ImGuiID below = 0;
        ImGuiID picture = 0;
        ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.27F, &below, &picture);
        ImGui::DockBuilderDockWindow(viewport_title, picture);
        ImGui::DockBuilderDockWindow(guide_title, side_top);
        ImGui::DockBuilderDockWindow(what_if_title, side_top);
        ImGui::DockBuilderDockWindow(physics_title, side_top);
        ImGui::DockBuilderDockWindow(simulation_title, side_top);
        ImGui::DockBuilderDockWindow(fabric_title, side_bottom);
        ImGui::DockBuilderDockWindow(view_title, side_bottom);
        ImGui::DockBuilderDockWindow(preferences_title, below);
        ImGui::DockBuilderDockWindow(performance_title, below);
        ImGui::DockBuilderDockWindow(section_title, below);
        ImGui::DockBuilderDockWindow(bodies_title, below);
        ImGui::DockBuilderDockWindow(graph_title, below);
        ImGui::DockBuilderDockWindow(diagnostics_title, below);
        ImGui::DockBuilderFinish(dockspace);
        // In a fresh arrangement the tabs in front are the ones used most, unless others
        // have been asked for (those come later in the list, and so win).
        to_front_.insert(to_front_.begin(), {simulation_title, view_title, diagnostics_title});
    }
    ImGui::DockSpaceOverViewport(dockspace, main_viewport);

    // Another scenario loaded in the middle of the guide: the step's scene, for that one.
    if (guide_.stale(session)) {
        start_guide(session, guide_.step());
    }

    draw_viewport(session, renderer);
    if (show_guide_) {
        draw_guide_panel(session);
    }
    if (show_what_if_) {
        draw_what_if_panel(session);
    }
    if (show_graph_) {
        draw_graph_panel(session);
    }
    if (show_physics_) {
        draw_physics_panel(session);
    }
    if (show_simulation_) {
        draw_simulation_panel(session);
    }
    if (show_fabric_) {
        draw_fabric_panel(session);
    }
    if (show_view_) {
        draw_view_panel(session);
    }
    if (show_preferences_) {
        draw_preferences_panel(renderer, info);
    }
    if (show_performance_) {
        draw_performance_panel(session, renderer, info);
    }
    if (show_section_) {
        draw_section_panel(session);
    } else {
        session.settings().section.shown = false; // the cut is made for its panel
    }
    if (show_bodies_) {
        draw_bodies_panel(session);
    }
    if (show_diagnostics_) {
        draw_diagnostics_panel(session);
    }
    if (show_about_) {
        draw_about_window();
    }
    if (show_demo_) {
        ImGui::ShowDemoWindow(&show_demo_);
    }

    // Tabs asked to the front, as soon as Dear ImGui has put their panels in a tab bar. The
    // panel that has the keyboard keeps its own tab in front whatever is asked, so the
    // keyboard goes to the viewport, which shares its place with nothing.
    if (!to_front_.empty()) {
        ImGui::SetWindowFocus(viewport_title);
    }
    std::erase_if(to_front_, [](const char* title) {
        const ImGuiWindow* window = ImGui::FindWindowByName(title);
        if (window == nullptr) {
            return false; // not drawn yet: next frame
        }
        if (window->DockNode == nullptr) {
            return true; // floating on its own: nothing is in front of it
        }
        if (window->DockNode->TabBar == nullptr) {
            return false;
        }
        window->DockNode->TabBar->NextSelectedTabId = window->TabId;
        return true;
    });

    // A list of the user's own scenarios that is opened again reads their directory again.
    if (!kept_shown_) {
        kept_listed_ = false;
    }
    kept_shown_ = false;
}

void Workspace::set_scenario_directory(std::filesystem::path directory) {
    scenario_directory_ = std::move(directory);
    kept_listed_ = false;
}

bool Workspace::draw_kept_scenarios(view::Session& session, bool in_menu) {
    kept_shown_ = true;
    if (!kept_listed_) {
        kept_ = view::kept_scenarios(scenario_directory_);
        kept_listed_ = true;
    }
    if (kept_.empty()) {
        return false;
    }
    ImGui::SeparatorText("Your own");
    bool loaded = false;
    for (view::KeptScenario& entry : kept_) {
        // By its file: two may have one name, and one may be named as a built-in scenario is.
        ImGui::PushID(entry.file.string().c_str());
        const bool usable = entry.error.empty();
        const bool current =
            usable && !loaded && entry.key == session.simulation().scenario().key && !session.changed();
        ImGui::BeginDisabled(!usable);
        const bool chosen = in_menu ? ImGui::MenuItem(entry.name.c_str(), nullptr, current)
                                    : ImGui::Selectable(entry.name.c_str(), current);
        ImGui::EndDisabled();
        if (!usable) {
            wrapped_tooltip("This file cannot be used. " + entry.error, true);
        } else {
            wrapped_tooltip(entry.description.empty() ? entry.file.filename().string() : entry.description);
        }
        if (chosen && !current && !loaded) {
            // Read now, not when the list was made: the file may have been changed since.
            if (auto scenario = read_scenario_file(entry.file)) {
                session.load(std::move(*scenario));
                loaded = true;
            } else {
                entry.error = scenario.error();
            }
        }
        ImGui::PopID();
    }
    return loaded;
}

std::span<const std::string_view> Workspace::panel_names() noexcept {
    static constexpr std::array<std::string_view, 12> names = {
        simulation_title, physics_title,     view_title,    fabric_title, diagnostics_title, graph_title,
        bodies_title,     performance_title, section_title, guide_title,  what_if_title,     preferences_title};
    return names;
}

bool Workspace::same_panel_name(std::string_view a, std::string_view b) noexcept {
    const auto plain = [](unsigned char character) { return character == '-' ? int{' '} : std::tolower(character); };
    return std::ranges::equal(a, b, [&](unsigned char x, unsigned char y) { return plain(x) == plain(y); });
}

bool Workspace::* Workspace::panel_flag(std::string_view name, const char** title) {
    struct Panel {
        const char* title;
        bool Workspace::* shown;
    };
    static constexpr std::array<Panel, 12> panels = {{{simulation_title, &Workspace::show_simulation_},
                                                      {graph_title, &Workspace::show_graph_},
                                                      {preferences_title, &Workspace::show_preferences_},
                                                      {section_title, &Workspace::show_section_},
                                                      {guide_title, &Workspace::show_guide_},
                                                      {what_if_title, &Workspace::show_what_if_},
                                                      {physics_title, &Workspace::show_physics_},
                                                      {view_title, &Workspace::show_view_},
                                                      {fabric_title, &Workspace::show_fabric_},
                                                      {diagnostics_title, &Workspace::show_diagnostics_},
                                                      {bodies_title, &Workspace::show_bodies_},
                                                      {performance_title, &Workspace::show_performance_}}};
    // The About window is not a panel of the layout, but is shown and hidden like one, by its
    // title or as "About".
    if (same_panel_name(name, about_title) || same_panel_name(name, "About")) {
        if (title != nullptr) {
            *title = about_title;
        }
        return &Workspace::show_about_;
    }
    for (const Panel& panel : panels) {
        if (same_panel_name(name, panel.title)) {
            if (title != nullptr) {
                *title = panel.title;
            }
            return panel.shown;
        }
    }
    return nullptr;
}

bool Workspace::show_panel(std::string_view name) {
    const char* title = nullptr;
    bool Workspace::* const shown = panel_flag(name, &title);
    if (shown == nullptr) {
        return false;
    }
    this->*shown = true;
    to_front_.push_back(title);
    if (shown == &Workspace::show_section_) {
        // The cut is made for this panel, which takes a frame or two to be in front: the
        // cut is not unmade meanwhile for the panel's being out of sight.
        section_coming_ = 3;
    }
    return true;
}

bool Workspace::hide_panel(std::string_view name) {
    bool Workspace::* const shown = panel_flag(name);
    if (shown == nullptr) {
        return false;
    }
    this->*shown = false;
    return true;
}

std::optional<bool> Workspace::panel_open(std::string_view name) const {
    bool Workspace::* const shown = panel_flag(name);
    return shown == nullptr ? std::nullopt : std::optional(this->*shown);
}

void Workspace::draw_menu_bar(view::Session& session, gfx::Renderer& renderer, const FrameInfo& frame_info) {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Preferences...")) {
            show_panel(preferences_title);
        }
        ImGui::SetItemTooltip("Which rendering library, graphics interface, arithmetic and typeface\n"
                              "the program uses. It remembers them.");
        ImGui::Separator();
        if (ImGui::MenuItem("Quit")) {
            quit_ = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Scenario")) {
        std::string_view group;
        for (const ScenarioInfo& info : scenario_catalogue()) {
            group_heading(info, group);
            const bool current = info.key == session.simulation().scenario().key && !session.changed();
            if (ImGui::MenuItem(std::string(info.name).c_str(), nullptr, current) && !current) {
                if (auto scenario = make_scenario(info.key)) {
                    session.load(std::move(*scenario));
                }
            }
            wrapped_tooltip(info.description);
        }
        draw_kept_scenarios(session, true);
        ImGui::Separator();
        if (ImGui::MenuItem("Keep this one...")) {
            show_panel(what_if_title);
            open_keep_ = true;
        }
        ImGui::SetItemTooltip("Under a name of its own, as it is at this moment: in the What if panel,\n"
                              "where bodies can be put in and taken out as well.");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Window")) {
        ImGui::MenuItem(simulation_title, nullptr, &show_simulation_);
        ImGui::MenuItem(physics_title, nullptr, &show_physics_);
        ImGui::MenuItem(view_title, nullptr, &show_view_);
        ImGui::MenuItem(fabric_title, nullptr, &show_fabric_);
        ImGui::MenuItem(diagnostics_title, nullptr, &show_diagnostics_);
        ImGui::MenuItem(graph_title, nullptr, &show_graph_);
        ImGui::MenuItem(bodies_title, nullptr, &show_bodies_);
        ImGui::MenuItem(performance_title, nullptr, &show_performance_);
        ImGui::MenuItem(section_title, nullptr, &show_section_);
        ImGui::MenuItem(guide_title, nullptr, &show_guide_);
        ImGui::MenuItem(what_if_title, nullptr, &show_what_if_);
        ImGui::MenuItem(preferences_title, nullptr, &show_preferences_);
        ImGui::Separator();
        if (ImGui::MenuItem("Reset layout")) {
            show_simulation_ = true;
            show_physics_ = true;
            show_view_ = true;
            show_fabric_ = true;
            show_diagnostics_ = true;
            show_graph_ = true;
            show_bodies_ = true;
            show_performance_ = true;
            show_section_ = true;
            show_guide_ = true;
            show_what_if_ = true;
            show_preferences_ = true;
            rebuild_layout_ = true;
        }
        if (font_names().size() >= 2) { // (a build with one typeface offers no choice)
            ImGui::Separator();
            if (ImGui::BeginMenu("Typeface")) {
                for (const std::string_view name : font_names()) {
                    const bool current = name == current_font();
                    if (ImGui::MenuItem(std::string(font_title(name)).c_str(), nullptr, current) && !current) {
                        view::Preferences wanted = preferences_in_use(renderer, frame_info);
                        wanted.typeface = std::string(name);
                        requested_preferences_ = std::move(wanted);
                    }
                }
                ImGui::EndMenu();
            }
        }
        ImGui::Separator();
        ImGui::MenuItem("Dear ImGui demo", nullptr, &show_demo_);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("What is the sheet? A guide in six steps", nullptr, guide_.running())) {
            start_guide(session, guide_.running() ? guide_.step() : 0);
        }
        ImGui::Separator();
        ImGui::MenuItem(about_title, nullptr, &show_about_);
        ImGui::EndMenu();
    }

    // On the right: what is drawing, and how fast.
    const double frame_ms = 1000.0 * smoothed_frame_seconds_;
    const std::string status =
        std::format("{} on {} ({})   {:.1f} ms  {:.0f} fps", renderer.name(), renderer.adapter().device,
                    to_string(renderer.adapter().api), frame_ms, frame_ms > 0.0 ? 1000.0 / frame_ms : 0.0);
    const float width = ImGui::CalcTextSize(status.c_str()).x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - width));
    ImGui::TextDisabled("%s", status.c_str());
    ImGui::EndMainMenuBar();
}

} // namespace stf::ui
