// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Small things every panel uses: the panels' names, text formatting, a few widgets.
module;

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

module stf.ui:widgets;

import stf.core;
import stf.scenario;
import stf.spacetime;
import stf.view;

namespace stf::ui {

// The panels' titles, which are also the names Dear ImGui knows them by.
constexpr const char* viewport_title = "Viewport";
constexpr const char* simulation_title = "Simulation";
constexpr const char* view_title = "View";
constexpr const char* fabric_title = "Fabric";
constexpr const char* bodies_title = "Bodies";
constexpr const char* diagnostics_title = "Diagnostics";
constexpr const char* performance_title = "Performance";
constexpr const char* physics_title = "Physics";
constexpr const char* section_title = "Cross-section";
constexpr const char* guide_title = "Guide";
constexpr const char* what_if_title = "What if";
constexpr const char* preferences_title = "Preferences";
constexpr const char* graph_title = "Graph";
constexpr const char* about_title = "About Spacetime Fabric"; // a window of its own, not docked

// How a number is typed into a slider: Dear ImGui follows the Mac's habit there, where the
// Command key does what the Control key does elsewhere.
#if defined(__APPLE__)
constexpr const char* click_to_type = "Cmd-click";
#else
constexpr const char* click_to_type = "Ctrl-click";
#endif

// Defined in fonts.cpp. The heavier cut of the typeface in use, for headings (the typeface
// itself if it has none), and the loading of every typeface into the current context.
ImFont* heading_font();
void load_fonts(std::string_view name);

// Defined in markdown.cpp. A document written in the part of Markdown the program's own
// documents use, laid out to the width of the window it is drawn in; its links open in the
// browser. The text must live as long as the program (it is read once).
void markdown(std::string_view document);

// A paragraph that wraps at the edge of the panel.
void paragraph(std::string_view content) {
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextUnformatted(content.data(), content.data() + content.size());
    ImGui::PopTextWrapPos();
}

// A text of several paragraphs, which blank lines separate.
void paragraphs(std::string_view content) {
    while (!content.empty()) {
        const std::size_t end = content.find("\n\n");
        paragraph(content.substr(0, end));
        if (end == std::string_view::npos) {
            break;
        }
        ImGui::Spacing();
        ImGui::Spacing();
        content.remove_prefix(end + 2);
    }
}

// A heading: in the heavier cut, a little larger than the text. Wraps like a paragraph.
void heading(std::string_view words) {
    ImGui::PushFont(heading_font(), 1.15F * ImGui::GetStyle().FontSizeBase);
    paragraph(words);
    ImGui::PopFont();
}

// ImGui::Text takes printf formats; this takes std::format ones, which are checked at compile
// time and do not promote floats behind our back.
template <typename... Args>
void text(std::format_string<Args...> format, Args&&... args) {
    const std::string line = std::format(format, std::forward<Args>(args)...);
    ImGui::TextUnformatted(line.data(), line.data() + line.size());
}

// A length in the unit that suits its size.
std::string format_length(double metres) {
    const double size = std::abs(metres);
    if (size == 0.0) {
        return "0 m";
    }
    if (size < 1.0e-6) {
        return std::format("{:.3g} nm", metres * 1.0e9);
    }
    if (size < 1.0e-3) {
        return std::format("{:.3g} \u00b5m", metres * 1.0e6);
    }
    if (size < 1.0) {
        return std::format("{:.3g} mm", metres * 1.0e3);
    }
    if (size < 1.0e4) {
        return std::format("{:.4g} m", metres);
    }
    if (size < 1.0e6) {
        return std::format("{:.5g} km", metres / 1.0e3);
    }
    if (size < 0.01 * constants::au) {
        return std::format("{:.0f} km", metres / 1.0e3); // "384400 km", not "3.844e+05 km"
    }
    return std::format("{:.5g} au", metres / constants::au);
}

// A factor or a small fraction as "2.4e8": two digits and the power of ten.
std::string format_power(double value) {
    if (value == 0.0 || !std::isfinite(value)) {
        return std::format("{}", value);
    }
    int exponent = static_cast<int>(std::floor(std::log10(std::abs(value))));
    double mantissa = value / std::pow(10.0, exponent);
    if (std::abs(mantissa) >= 9.95) { // would print as 10
        mantissa /= 10.0;
        ++exponent;
    }
    if (exponent >= -2 && exponent <= 3) {
        return std::format("{:.{}f}", value, std::max(0, 2 - exponent)); // three digits, or all before the point
    }
    return std::format("{:.1f}e{}", mantissa, exponent);
}

// A fraction by which a clock runs slow, as the time it loses in a day.
std::string format_time_lost(double slowing) {
    const double per_day = slowing * constants::day; // seconds per day
    const double size = std::abs(per_day);
    if (size < 1.0e-6) {
        return std::format("{:.3g} ns/day", per_day * 1.0e9);
    }
    if (size < 1.0e-3) {
        return std::format("{:.3g} \u00b5s/day", per_day * 1.0e6);
    }
    if (size < 1.0) {
        return std::format("{:.3g} ms/day", per_day * 1.0e3);
    }
    if (size < 60.0) {
        return std::format("{:.3g} s/day", per_day);
    }
    if (size < 3600.0) {
        return std::format("{:.3g} min/day", per_day / 60.0);
    }
    return std::format("{:.3g} h/day", per_day / 3600.0);
}

// A short time in the unit that suits its size: "12.3 ns", "4.56 ms", "7.89 s".
std::string format_seconds(double seconds) {
    const double size = std::abs(seconds);
    if (size == 0.0) {
        return "0 s";
    }
    if (size < 1.0e-6) {
        return std::format("{:.3g} ns", seconds * 1.0e9);
    }
    if (size < 1.0e-3) {
        return std::format("{:.3g} \u00b5s", seconds * 1.0e6);
    }
    if (size < 1.0) {
        return std::format("{:.3g} ms", seconds * 1.0e3);
    }
    return std::format("{:.4g} s", seconds);
}

// The body's name, or what stands for no body.
std::string body_name(std::span<const BodyInfo> bodies, int index, std::string_view otherwise) {
    return index >= 0 && static_cast<std::size_t>(index) < bodies.size()
               ? std::string(bodies[static_cast<std::size_t>(index)].name)
               : std::string(otherwise);
}

// A combo box listing the bodies and, before them, the choice of no body under the name
// `none` (a null pointer: no such choice); returns true when the choice changed.
bool body_combo(const char* label, std::span<const BodyInfo> bodies, int& selected, const char* none = "Barycentre") {
    const auto name_of = [&](int index) {
        return index >= 0 && static_cast<std::size_t>(index) < bodies.size()
                   ? std::string(bodies[static_cast<std::size_t>(index)].name)
                   : std::string(none != nullptr ? none : "-");
    };
    bool changed = false;
    if (ImGui::BeginCombo(label, name_of(selected).c_str())) {
        for (int index = none != nullptr ? view::barycenter : 0; index < static_cast<int>(bodies.size()); ++index) {
            const bool is_selected = index == selected;
            // Two bodies may have one name (their keys differ): each is then an item of its own.
            // (A name of one body alone stays the item's name, which is how it is found.)
            const std::string name = name_of(index);
            const bool repeated = std::ranges::count_if(bodies, [&](const BodyInfo& body) {
                                      return body.name == name;
                                  }) > 1;
            if (repeated) {
                ImGui::PushID(index);
            }
            if (ImGui::Selectable(name.c_str(), is_selected) && !is_selected) {
                selected = index;
                changed = true;
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
            if (repeated) {
                ImGui::PopID();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

// A tooltip of running text for the item just drawn, wrapped: the descriptions of scenarios
// are paragraphs. An item that cannot be chosen has none unless asked for.
void wrapped_tooltip(std::string_view words, bool even_if_disabled = false) {
    const ImGuiHoveredFlags when =
        ImGuiHoveredFlags_ForTooltip | (even_if_disabled ? ImGuiHoveredFlags_AllowWhenDisabled : 0);
    if (ImGui::IsItemHovered(when) && ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0F);
        ImGui::TextUnformatted(words.data(), words.data() + words.size());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// In a list of the scenarios: the heading of a scenario's group, before the first of it.
void group_heading(const ScenarioInfo& info, std::string_view& group) {
    if (info.group != group) {
        group = info.group;
        ImGui::SeparatorText(std::string(group).c_str());
    }
}

// One line saying how much deeper than true proportion the sheet is drawn.
std::string describe_exaggeration(const view::FabricLegend& legend) {
    const double at_level = legend.exaggeration(legend.mapping.floor);
    if (legend.mapping.transform == DepthTransform::linear) {
        return std::format("exaggerated \u00d7{}", format_power(at_level));
    }
    return std::format("exaggerated \u00d7{} in the deepest well to \u00d7{} at the level of the sheet",
                       format_power(legend.exaggeration(legend.deepest_slowing)), format_power(at_level));
}

} // namespace stf::ui
