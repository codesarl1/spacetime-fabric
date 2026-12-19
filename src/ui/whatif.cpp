// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The panel that asks "what if": one body of the system given another speed, distance or
// mass, with what two bodies alone would then do, and the simulation to see what really does.
// Below that, scenarios of one's own: a body put in, a body taken out, and the system kept
// under a name.
module;

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

module stf.ui;

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;
import stf.view;
import :widgets;

namespace stf::ui {

namespace {

constexpr ImVec4 warning_colour = {1.0F, 0.75F, 0.31F, 1.0F};

// A multiple to drag, shown as "x 1.250".
bool factor_slider(const char* label, double& value, double least, double most, bool logarithmic) {
    return ImGui::SliderScalar(label, ImGuiDataType_Double, &value, &least, &most, "x %.3f",
                               // A number typed in (Ctrl- or Cmd-click) is held to the range too.
                               ImGuiSliderFlags_AlwaysClamp |
                                   (logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None));
}

// What a text field holds, without the blanks around it.
std::string_view typed(const char* field) {
    const std::string_view words(field);
    const std::size_t first = words.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string_view()
                                           : words.substr(first, words.find_last_not_of(' ') - first + 1);
}

// Puts words into a text field: as many as fit.
template <std::size_t Size>
void fill(std::array<char, Size>& field, std::string_view words) {
    const std::size_t count = std::min(words.size(), Size - 1);
    std::copy_n(words.begin(), count, field.begin());
    field[count] = '\0';
}

} // namespace

void Workspace::draw_what_if_panel(view::Session& session) {
    if (!ImGui::Begin(what_if_title, &show_what_if_)) {
        ImGui::End();
        return;
    }
    const Simulation& simulation = session.simulation();
    const std::size_t count = simulation.body_count();
    // The system as it is at this instant: what a change is made to.
    const Scenario now = continued(simulation.scenario(), simulation.state(), simulation.time());
    const std::span<const BodyInfo> bodies = now.bodies;
    view::BodyChange& change = what_if_;
    bool apply = false;
    if (count < 2) {
        ImGui::TextWrapped("There is one body here and nothing for it to go around. Another can be put in below.");
    } else {
        apply = draw_body_change(session, now);
    }
    bool undo = false;
    if (session.changed()) {
        if (count >= 2) {
            ImGui::SameLine();
        }
        undo = ImGui::Button("Undo all changes");
        ImGui::SetItemTooltip("Back to the scenario as it was, from its start.");
    }

    // --- Scenarios of one's own ---------------------------------------------------------------
    ImGui::Spacing();
    bool add = false;
    if (ImGui::CollapsingHeader("Add a body")) {
        const std::span<const view::BodyTemplate> kinds = view::body_templates();
        view::NewBody& body = new_body_;
        body.kind = std::min(body.kind, kinds.size() - 1);
        if (ImGui::BeginCombo("Kind", std::string(kinds[body.kind].name).c_str(), ImGuiComboFlags_HeightLarge)) {
            for (std::size_t index = 0; index < kinds.size(); ++index) {
                if (ImGui::Selectable(std::string(kinds[index].name).c_str(), index == body.kind)) {
                    body.kind = index;
                }
            }
            ImGui::EndCombo();
        }
        const view::BodyTemplate& kind = kinds[body.kind];
        ImGui::PushTextWrapPos(0.0F);
        ImGui::TextDisabled("%s. %s.", std::string(kind.note).c_str(), view::describe_mass(kind.gm).c_str());
        ImGui::PopTextWrapPos();
        ImGui::InputTextWithHint("Name", std::string(kind.name).c_str(), new_body_name_.data(), new_body_name_.size(),
                                 ImGuiInputTextFlags_AutoSelectAll);

        // Around the heaviest body, half as far as its nearest neighbour is, until something
        // else is chosen; and again for another set of bodies.
        const bool fresh = new_body_for_ != now.key || new_body_count_ != count || body.around < 0 ||
                           static_cast<std::size_t>(body.around) >= count;
        if (fresh) {
            body.around = static_cast<int>(std::ranges::max_element(now.gm) - now.gm.begin());
            new_body_for_ = now.key;
            new_body_count_ = count;
        }
        const bool another = body_combo("Around", bodies, body.around, nullptr);
        const auto around = static_cast<std::size_t>(body.around);
        if (fresh || another) {
            body.distance = view::suggest_distance(now, around);
        }
        // From just clear of touching to far beyond the neighbours.
        const double least = 1.02 * (kind.radius + bodies[around].radius);
        const double most = std::max(1000.0 * view::suggest_distance(now, around), 10.0 * least);
        body.distance = std::clamp(body.distance, least, most);
        ImGui::SliderScalar("How far", ImGuiDataType_Double, &body.distance, &least, &most, "%.4g m",
                            ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Its distance from the centre of that body. %s to type a value, in metres.",
                              click_to_type);
        ImGui::SliderAngle("Direction", &new_body_bearing_, 0.0F, 360.0F, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Where it starts: the direction from that body, counted from the x axis towards y\n"
                              "in the plane z = 0. It goes round in that plane, anticlockwise seen from +z.");
        body.bearing = static_cast<double>(new_body_bearing_);
        body.name = std::string(typed(new_body_name_.data()));

        ImGui::PushTextWrapPos(0.0F);
        if (const auto added = view::with_body(now, body)) {
            ImGui::TextUnformatted(view::describe(view::forecast(added->scenario, added->body, added->around),
                                                  added->scenario, added->body, added->around)
                                       .c_str());
            add = ImGui::Button("Add");
            ImGui::SetItemTooltip("Puts it there, on a circle, and carries on from this moment.\n"
                                  "Undo all changes takes it out again.");
        } else {
            ImGui::TextColored(warning_colour, "That near, the two would touch.");
        }
        ImGui::PopTextWrapPos();
    }

    bool remove = false;
    if (ImGui::CollapsingHeader("Remove a body")) {
        if (count < 2) {
            ImGui::TextDisabled("The last body stays.");
        } else {
            if (remove_body_ < 0 || static_cast<std::size_t>(remove_body_) >= count) {
                remove_body_ = static_cast<int>(count) - 1;
            }
            body_combo("Which", bodies, remove_body_, nullptr);
            remove = ImGui::Button("Remove");
            ImGui::SetItemTooltip("Takes it out and carries on from this moment with the others.\n"
                                  "Undo all changes brings it back.");
        }
    }

    bool keep = false;
    if (open_keep_) {
        ImGui::SetNextItemOpen(true);
        open_keep_ = false;
    }
    if (ImGui::CollapsingHeader("Keep this scenario")) {
        ImGui::PushTextWrapPos(0.0F);
        if (scenario_directory_.empty()) {
            ImGui::TextDisabled("This run has no place to keep scenarios in.");
        } else {
            ImGui::TextDisabled("Keeps the system as it is at this moment under a name of its own. "
                                "It is then in the Scenario menu, under Your own.");
            // The scenario's own name to begin with, until another is typed.
            const std::string& running = simulation.scenario().name;
            if (std::string_view(keep_name_.data()) == keep_suggested_ && keep_suggested_ != running) {
                fill(keep_name_, running);
                keep_suggested_ = keep_name_.data();
            }
            ImGui::InputText("Called", keep_name_.data(), keep_name_.size(), ImGuiInputTextFlags_AutoSelectAll);
            const std::string_view name = typed(keep_name_.data());
            if (name != keep_taken_) {
                keep_taken_.clear(); // another name: the offer to replace is withdrawn
            }
            if (name != keep_message_for_) {
                keep_message_.clear();
            }
            ImGui::BeginDisabled(name.empty());
            keep = ImGui::Button(keep_taken_.empty() ? "Keep" : "Replace");
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("As a text file in\n%s\nthat any editor can read and change.",
                                  scenario_directory_.string().c_str());
            if (!keep_message_.empty()) {
                if (keep_failed_) {
                    ImGui::TextColored(warning_colour, "%s", keep_message_.c_str());
                } else {
                    ImGui::TextUnformatted(keep_message_.c_str());
                }
            }
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::End();

    // Each of these replaces the simulation this panel has been describing, or leaves it: last of all.
    if (apply) {
        const view::BodyChange made = change;
        change.speed = 1.0;
        change.distance = 1.0;
        change.mass = 1.0;
        view::apply(session, made);
    } else if (undo) {
        session.revert();
    } else if (add) {
        if (view::add(session, new_body_)) {
            fill(new_body_name_, "");
        }
    } else if (remove) {
        view::remove(session, static_cast<std::size_t>(remove_body_));
        remove_body_ = -1;
    } else if (keep) {
        const std::string name(typed(keep_name_.data()));
        const std::filesystem::path file = view::kept_file(name, scenario_directory_);
        std::error_code error;
        keep_message_for_ = name;
        if (keep_taken_.empty() && std::filesystem::exists(file, error)) {
            keep_taken_ = name;
            keep_message_ = std::format("There is a scenario kept as {} already.", file.filename().string());
            keep_failed_ = true;
        } else if (const auto kept = view::keep(session, name, scenario_directory_)) {
            keep_taken_.clear();
            keep_message_ = std::format("Kept as {}.", kept->filename().string());
            keep_failed_ = false;
            kept_listed_ = false; // the lists of scenarios read the directory again
        } else {
            keep_taken_.clear();
            keep_message_ = kept.error();
            keep_failed_ = true;
        }
    }
}

bool Workspace::draw_body_change(view::Session& session, const Scenario& now) {
    const Simulation& simulation = session.simulation();
    const std::size_t count = simulation.body_count();
    view::BodyChange& change = what_if_;
    if (!change.valid(count) || what_if_for_ != now.key) {
        change = view::suggest_change(now);
        what_if_for_ = now.key;
    }
    const std::span<const BodyInfo> bodies = now.bodies;

    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextDisabled(
        "Give a body another speed, distance or mass, as it is at this moment, and watch what becomes of it.");
    ImGui::PopTextWrapPos();

    int body = change.body;
    if (body_combo("Body", bodies, body, nullptr)) {
        change = {.body = body, .around = static_cast<int>(primary_of(now, static_cast<std::size_t>(body)))};
    }
    int around = change.around;
    if (body_combo("relative to", bodies, around, nullptr) && around != change.body) {
        change.around = around;
    }
    ImGui::SetItemTooltip("Its speed and distance are counted from this body.\n"
                          "The two share a change so that their common centre of mass stays where it is;\n"
                          "moons of either go with it.");
    const auto changed_body = static_cast<std::size_t>(change.body);
    const auto other = static_cast<std::size_t>(change.around);
    const view::Forecast as_it_is = view::forecast(now, changed_body, other);

    // --- The change ---------------------------------------------------------------------------
    ImGui::SeparatorText("Change");
    factor_slider("Speed", change.speed, 0.0, 3.0, false);
    ImGui::SetItemTooltip("Its speed relative to the other, as a multiple of what it is now. The direction stays.\n"
                          "%s to type a value.",
                          click_to_type);
    if (ImGui::Button("Stop")) {
        change.speed = 0.0;
    }
    ImGui::SetItemTooltip("No speed relative to the other: it falls straight towards it.");
    if (as_it_is.speed > 0.0) {
        ImGui::SameLine();
        if (ImGui::Button("Circle")) {
            change.speed = as_it_is.circular_speed / as_it_is.speed;
        }
        ImGui::SetItemTooltip("The speed that keeps a body on a circle at this distance: %s.\n"
                              "(On a circle only if it is moving square to the line between the two.)",
                              view::describe_speed(as_it_is.circular_speed).c_str());
        ImGui::SameLine();
        if (ImGui::Button("Escape")) {
            change.speed = 1.05 * as_it_is.escape_speed / as_it_is.speed;
        }
        ImGui::SetItemTooltip("A twentieth more than the least speed that takes it away for good, %s:\n"
                              "the speed of a circle times the square root of two.",
                              view::describe_speed(as_it_is.escape_speed).c_str());
    }
    text("{}   (now {})", view::describe_speed(change.speed * as_it_is.speed), view::describe_speed(as_it_is.speed));

    factor_slider("Distance", change.distance, 0.02, 50.0, true);
    ImGui::SetItemTooltip("Its distance from the other, as a multiple of what it is now, in the same direction.\n"
                          "%s to type a value.",
                          click_to_type);
    text("{}   (now {})", view::describe_length(change.distance * as_it_is.distance),
         view::describe_length(as_it_is.distance));

    factor_slider("Mass", change.mass, 0.001, 1000.0, true);
    ImGui::SetItemTooltip("Its mass, as a multiple of what it is now. Its size stays, unless it is a black hole.\n"
                          "%s to type a value.",
                          click_to_type);
    text("{}", view::describe_mass(change.mass * now.gm[changed_body]));

    // --- What it leads to ---------------------------------------------------------------------
    ImGui::SeparatorText("What the two alone would do");
    const Scenario then = view::changed(now, change);
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextUnformatted(
        view::describe(view::forecast(then, changed_body, other), then, changed_body, other).c_str());
    if (const auto& impact = simulation.impact()) {
        ImGui::Spacing();
        ImGui::TextColored(warning_colour, "%s The simulation stops there: step back, or change something.",
                           view::describe(*impact, simulation.scenario()).c_str());
    }
    ImGui::PopTextWrapPos();

    ImGui::Separator();
    const bool anything = change.changes();
    ImGui::BeginDisabled(!anything);
    const bool apply = ImGui::Button("Apply");
    ImGui::SetItemTooltip("Makes the change and carries on from this moment. Restart then comes back to here.");
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        change.speed = 1.0;
        change.distance = 1.0;
        change.mass = 1.0;
    }
    ImGui::EndDisabled();
    return apply && anything;
}

} // namespace stf::ui
