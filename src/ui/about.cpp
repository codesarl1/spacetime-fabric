// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The About window: who made the program and how, how far its physics can be trusted, the
// scientific sources, and the licences of the program and of the open-source code in it.
module;

#include <imgui.h>

#include <format>
#include <string>
#include <string_view>

module stf.ui;

import stf.core;
import :widgets;

namespace stf::ui {

namespace {

// A long text, as it is written (its lines are already short), in a scrolling region that
// fills the rest of the window. Dear ImGui only lays out the lines in sight.
void scrolling_text(const char* id, std::string_view text) {
    if (ImGui::BeginChild(id, ImVec2(0.0F, 0.0F), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
    }
    ImGui::EndChild();
}

// A document written in Markdown, laid out as it means, in a scrolling region that fills
// the rest of the window.
void scrolling_document(const char* id, std::string_view text) {
    if (ImGui::BeginChild(id, ImVec2(0.0F, 0.0F), ImGuiChildFlags_Borders)) {
        markdown(text);
    }
    ImGui::EndChild();
}

} // namespace

void Workspace::draw_about_window() {
    ImGui::SetNextWindowSize(ImVec2(720.0F, 560.0F), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(about_title, &show_about_, ImGuiWindowFlags_NoDocking)) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted(std::format("Spacetime Fabric {}", version()).c_str());
    ImGui::TextDisabled("Copyright (c) 2026 Jaydeep Saravaiya. Mozilla Public License 2.0.");
    ImGui::TextDisabled("Written with Claude, an AI model by Anthropic, which did most of the work.");
    ImGui::Spacing();
    if (ImGui::BeginTabBar("about")) {
        if (ImGui::BeginTabItem("Credits")) {
            scrolling_document("credits", credits());
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("References")) {
            scrolling_document("references", references());
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Open-source licences")) {
            scrolling_text("notices", third_party_notices());
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Licence")) {
            scrolling_text("licence", licence());
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace stf::ui
