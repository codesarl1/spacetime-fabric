// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The Simulation panel: the scenario, time and its pace, the law of gravity, and what is
// conserved.

module;

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <utility>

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

struct WarpPreset {
    const char* label;
    double seconds_per_second;
};
constexpr std::array warp_presets = {
    WarpPreset{"Real time", 1.0},
    WarpPreset{"1 minute per second", 60.0},
    WarpPreset{"1 hour per second", 3600.0},
    WarpPreset{"1 day per second", 86'400.0},
    WarpPreset{"1 week per second", 604'800.0},
    WarpPreset{"30 days per second", 2'592'000.0},
    WarpPreset{"1 year per second", 31'557'600.0},
};

} // namespace

void Workspace::draw_simulation_panel(view::Session& session) {
    if (!ImGui::Begin(simulation_title, &show_simulation_)) {
        ImGui::End();
        return;
    }
    Simulation& simulation = session.simulation();
    Pacer& pacer = session.pacer();

    // --- Scenario -----------------------------------------------------------------------------
    ImGui::SeparatorText("Scenario");
    if (ImGui::BeginCombo("##scenario", simulation.scenario().name.c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string_view group;
        for (const ScenarioInfo& info : scenario_catalogue()) {
            group_heading(info, group);
            const bool current = info.key == simulation.scenario().key && !session.changed();
            if (ImGui::Selectable(std::string(info.name).c_str(), current) && !current) {
                if (auto scenario = make_scenario(info.key)) {
                    session.load(std::move(*scenario));
                    ImGui::EndCombo();
                    ImGui::End();
                    return; // the simulation this frame was describing is gone
                }
            }
            wrapped_tooltip(info.description);
        }
        if (draw_kept_scenarios(session, false)) {
            ImGui::EndCombo();
            ImGui::End();
            return; // the simulation this frame was describing is gone
        }
        ImGui::EndCombo();
    }
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextDisabled("%s", simulation.scenario().description.c_str());
    ImGui::PopTextWrapPos();

    // --- Time ---------------------------------------------------------------------------------
    ImGui::SeparatorText("Time");
    text("{} TDB", format_date(session.display_julian_date()));
    ImGui::SetItemTooltip("TDB, Barycentric Dynamical Time: the time astronomers use for the motion of the\n"
                          "solar system. It keeps within 2 milliseconds of Terrestrial Time, the time of an ideal\n"
                          "clock on the Earth's surface; civil time (UTC) is about 69 seconds behind both.\n"
                          "Outside the solar system, the date is that of a clock at rest far from the system.");
    text("Elapsed {}   ({} steps)", format_duration(session.display_time()), simulation.steps_taken());

    if (ImGui::Button(pacer.paused() ? "Run" : "Pause")) {
        pacer.set_paused(!pacer.paused());
    }
    ImGui::SameLine();
    if (ImGui::Button("< Step")) {
        pacer.set_paused(true);
        pacer.request_steps(-1);
    }
    ImGui::SameLine();
    if (ImGui::Button("Step >")) {
        pacer.set_paused(true);
        pacer.request_steps(1);
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) {
        session.restart();
    }

    // Time warp: simulated seconds per real second, on a logarithmic slider; its sign is the
    // direction of time.
    double magnitude =
        std::clamp(std::abs(pacer.time_warp()), view::limits::time_warp.least, view::limits::time_warp.most);
    bool backwards = pacer.time_warp() < 0.0;
    const double slowest = view::limits::time_warp.least;
    const double fastest = view::limits::time_warp.most;
    const std::string shown_warp = std::format("{} per second", format_duration(magnitude));
    bool warp_changed =
        ImGui::SliderScalar("Time warp", ImGuiDataType_Double, &magnitude, &slowest, &fastest, shown_warp.c_str(),
                            ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput);
    if (ImGui::BeginCombo("##warp-presets", "Presets", ImGuiComboFlags_NoPreview)) {
        for (const WarpPreset& preset : warp_presets) {
            if (ImGui::Selectable(preset.label)) {
                magnitude = preset.seconds_per_second;
                warp_changed = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    warp_changed = ImGui::Checkbox("Backwards", &backwards) || warp_changed;
    if (warp_changed) {
        pacer.set_time_warp(backwards ? -magnitude : magnitude);
    }

    // --- Physics ------------------------------------------------------------------------------
    ImGui::SeparatorText("Physics");
    int model = simulation.model() == GravityModel::relativistic ? 1 : 0;
    bool model_changed = ImGui::RadioButton("General relativity (1PN)", &model, 1);
    ImGui::SetItemTooltip("Einstein's gravity, in its first correction to Newton's (\"1PN\": first\n"
                          "post-Newtonian order). It is the form NASA/JPL uses for its tables of the planets,\n"
                          "and it is accurate while bodies move much slower than light and stay well away\n"
                          "from black holes.");
    model_changed = ImGui::RadioButton("Newtonian gravity", &model, 0) || model_changed;
    ImGui::SetItemTooltip("Newton's gravity alone (1687): no slowing of clocks, no curving of space.\n"
                          "Compare the two to see what Einstein's correction does.");
    if (model_changed) {
        simulation.set_model(model == 1 ? GravityModel::relativistic : GravityModel::newtonian);
    }
    if (simulation.model() == GravityModel::relativistic) {
        // The two numbers by which theories of gravity close to general relativity differ at
        // this order. Both are 1 in general relativity.
        PpnParameters ppn = simulation.ppn();
        const double least = view::limits::ppn.least;
        const double most = view::limits::ppn.most;
        bool ppn_changed = ImGui::SliderScalar("beta", ImGuiDataType_Double, &ppn.beta, &least, &most, "%.4f",
                                               ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How much gravity is a source of gravity. 1 in general relativity;\n"
                              "measured to be 1 to within about 1e-4 (planetary ephemerides, lunar laser ranging).\n"
                              "%s to type a value.",
                              click_to_type);
        ppn_changed = ImGui::SliderScalar("gamma", ImGuiDataType_Double, &ppn.gamma, &least, &most, "%.4f",
                                          ImGuiSliderFlags_AlwaysClamp) ||
                      ppn_changed;
        ImGui::SetItemTooltip("How much a mass curves space. 1 in general relativity;\n"
                              "measured to be 1 to within 2.3e-5 (radio signals of the Cassini spacecraft, 2003).\n"
                              "%s to type a value.",
                              click_to_type);
        if (ppn_changed) {
            simulation.set_ppn(ppn);
        }
        if (simulation.ppn() != PpnParameters{}) {
            if (ImGui::Button("Back to general relativity")) {
                simulation.set_ppn({});
            }
        }
    }

    // The effects beyond point masses that this build has, each switched on and off.
    for (const EffectInfo& info : effect_catalogue()) {
        if (!info.built) {
            continue;
        }
        bool on = simulation.effects().has(info.effect);
        const std::string label(info.name);
        if (ImGui::Checkbox(label.c_str(), &on)) {
            Effects effects = simulation.effects();
            effects.set(info.effect, on);
            simulation.set_effects(effects);
        }
        wrapped_tooltip(on && !simulation.acting(info.effect)
                            ? std::format("{}\n\nNothing in this system has it to act through.", info.description)
                            : std::string(info.description));
    }

    double step = simulation.step_size();
    // "%g": a step of a fraction of a second, which a scenario file may give, is not shown as 0.
    if (ImGui::InputDouble("Step [s]", &step, 0.0, 0.0, "%g", ImGuiInputTextFlags_EnterReturnsTrue) && step > 0.0 &&
        std::isfinite(step)) {
        simulation.set_step_size(step);
    }
    ImGui::SetItemTooltip("The physics advances by this step of simulated time, whatever the frame rate,\n"
                          "and by shorter ones only while two bodies pass close to each other.\n"
                          "Suggested for this scenario: %g s.",
                          simulation.scenario().suggested_step);
    if (simulation.last_step_size() < simulation.step_size()) {
        text("Shortened to {} while bodies are close", format_duration(simulation.last_step_size()));
    }
    text("Steps last frame: {}", session.last_update().steps);

    // --- What should be conserved -------------------------------------------------------------
    ImGui::SeparatorText("Conservation: change since the start");
    ImGui::SetItemTooltip("How much each quantity, which should not change at all, has changed: the error of\n"
                          "the integration. In brackets, the change relative to the quantity itself.");
    const Diagnostics diagnostics = simulation.diagnostics();
    using view::Measure;
    if (ImGui::BeginTable("conservation", 2, ImGuiTableFlags_SizingFixedFit)) {
        const auto row = [](const char* name, const std::string& value) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(value.c_str());
        };
        row("Energy", std::format("{} ({:+.2e})", view::describe(Measure::energy, diagnostics.energy_change),
                                  diagnostics.energy_error));
        row("Momentum", std::format("{} ({:.2e})", view::describe(Measure::momentum, diagnostics.momentum_change),
                                    diagnostics.momentum_error));
        row("Angular momentum",
            std::format("{} ({:.2e})", view::describe(Measure::angular_momentum, diagnostics.angular_momentum_change),
                        diagnostics.angular_momentum_error));
        row("Barycentre moved", view::describe(Measure::length, diagnostics.barycenter_drift));
        ImGui::EndTable();
    }
    if (simulation.acting(Effect::figures)) {
        ImGui::Spacing();
        paragraph("The shapes of the bodies turn the orbits: the angular momentum the orbits lose would go "
                  "to the bodies' spins, which are not modelled. The Earth's moving axis changes the energy "
                  "a little too.");
    }
    ImGui::End();
}

} // namespace stf::ui
