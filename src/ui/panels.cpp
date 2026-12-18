// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The panels that report on the simulation: its bodies, how well it conserves what it should,
// how fast it runs, and what physics it is made of.
module;

#include <imgui.h>
#include <implot.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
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
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.view;
import :plots;
import :widgets;

namespace stf::ui {

namespace {

constexpr std::size_t frame_times_kept = 240;

// A mass as "5.9722e24 kg".
std::string format_mass(double kilograms) {
    if (!(kilograms > 0.0) || !std::isfinite(kilograms)) {
        return "-";
    }
    int exponent = static_cast<int>(std::floor(std::log10(kilograms)));
    double mantissa = kilograms / std::pow(10.0, exponent);
    if (mantissa >= 9.99995) { // would print as 10
        mantissa /= 10.0;
        ++exponent;
    }
    return std::format("{:.4f}e{} kg", mantissa, exponent);
}

// What a setting of the shaders' arithmetic is called, and what it means in a sentence or two.
const char* shader_math_title(gfx::ShaderMath math) {
    switch (math) {
    case gfx::ShaderMath::exact:
        return "Exact";
    case gfx::ShaderMath::exact_geometry:
        return "Exact geometry";
    case gfx::ShaderMath::fast:
        return "Fast";
    }
    return "";
}

std::string_view shader_math_note(gfx::ShaderMath math) {
    switch (math) {
    case gfx::ShaderMath::exact:
        return "Exact: the GPU computes everything as it is written. Lines and colours are\n"
               "as exact as single precision allows. The sheet takes two to three times as\n"
               "long to draw as with fast arithmetic.";
    case gfx::ShaderMath::exact_geometry:
        return "Exact geometry: the GPU computes where things are as it is written, and their\n"
               "colours as it likes. Lines stay in place; shading far from the centre of the\n"
               "sheet differs a little. Costs a few tenths more than fast arithmetic.";
    case gfx::ShaderMath::fast:
        return "Fast: the GPU rearranges and rounds as it likes. Far from the centre of the\n"
               "sheet, lines are then drawn up to a few pixels from where they belong.";
    }
    return {};
}

// GM in km^3/s^2 to the ten digits it is known to, without an exponent: "398600.4355".
std::string format_gm(double gm) {
    const double value = gm / 1.0e9;
    if (!(value > 0.0) || !std::isfinite(value)) {
        return "-";
    }
    const int digits_before_point = std::max(1, static_cast<int>(std::floor(std::log10(value))) + 1);
    if (digits_before_point > 12) {
        // A black hole of millions of solar masses: ten digits and the power of ten.
        std::string digits = std::format("{:.9e}", value);
        std::erase(digits, '+');
        return digits;
    }
    return std::format("{:.{}f}", value, std::max(0, 10 - digits_before_point));
}

std::string format_speed(double metres_per_second) {
    return std::abs(metres_per_second) < 1000.0 ? std::format("{:.4g} m/s", metres_per_second)
                                                : std::format("{:.5g} km/s", metres_per_second / 1000.0);
}

void bullet(std::string_view content) {
    ImGui::Bullet();
    ImGui::SameLine();
    paragraph(content);
}

// The index as a body of `count`, if it is one.
std::optional<std::size_t> body_index(int index, std::size_t count) {
    return index >= 0 && static_cast<std::size_t>(index) < count ? std::optional(static_cast<std::size_t>(index))
                                                                 : std::nullopt;
}

// A plot of values against time: all of them, unless a person has zoomed in or moved it.
bool begin_time_plot(const char* id, float height, const char* y_format, PlotView& view) {
    const ImPlotAxisFlags fit = watch_plot(id, view);
    if (!ImPlot::BeginPlot(id, ImVec2(-1.0F, height), ImPlotFlags_NoMouseText)) {
        return false;
    }
    ImPlot::SetupAxes("days", nullptr, fit, fit);
    ImPlot::SetupAxisFormat(ImAxis_Y1, y_format);
    ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Outside | ImPlotLegendFlags_Horizontal);
    return true;
}

std::string describe_days(double days) {
    return format_duration(days * constants::day);
}

std::string describe_relative(double value) {
    return std::isfinite(value) ? std::format("{:.3e}", value) : std::string("-");
}

} // namespace

Workspace::Workspace() {
    if (ImPlot::GetCurrentContext() == nullptr) {
        ImPlot::CreateContext();
        owns_plot_context_ = true;
    }
    frame_times_.reserve(frame_times_kept);
}

Workspace::~Workspace() {
    if (owns_plot_context_) {
        ImPlot::DestroyContext();
    }
}

void Workspace::note_frame(const view::Session& session, const FrameInfo& info) {
    // Smoothed so that the numbers can be read.
    const auto smooth = [](double& smoothed, double latest) {
        smoothed = smoothed == 0.0 ? latest : 0.95 * smoothed + 0.05 * latest;
    };
    smooth(smoothed_frame_seconds_, info.frame_seconds);
    const int steps = std::abs(session.last_update().steps);
    if (info.frame_seconds > 0.0) {
        smooth(smoothed_steps_per_second_, steps / info.frame_seconds);
    }
    if (steps > 0 && info.physics_seconds > 0.0) {
        smooth(smoothed_step_seconds_, info.physics_seconds / steps);
    }

    const auto milliseconds = static_cast<float>(1000.0 * info.frame_seconds);
    if (frame_times_.size() < frame_times_kept) {
        frame_times_.push_back(milliseconds);
    } else {
        frame_times_[next_frame_time_] = milliseconds;
        next_frame_time_ = (next_frame_time_ + 1) % frame_times_kept;
    }
}

void Workspace::draw_bodies_panel(view::Session& session) {
    if (!ImGui::Begin(bodies_title, &show_bodies_)) {
        ImGui::End();
        return;
    }
    const Simulation& simulation = session.simulation();
    const std::span<const BodyInfo> bodies = simulation.bodies();
    const State& shown = session.shown();
    const std::size_t count = std::min(bodies.size(), shown.size());

    // Distances and speeds are given from the body the camera follows, or from the barycentre.
    const std::optional<std::size_t> followed = body_index(session.settings().focus_body, count);
    Vec3 from = Vec3::Zero();
    Vec3 moving = Vec3::Zero();
    if (followed) {
        from = shown.position[*followed];
        moving = shown.velocity[*followed];
    } else {
        const Invariants invariants = simulation.invariants();
        from = invariants.barycenter();
        moving = invariants.barycenter_velocity();
    }
    const std::string reference = body_name(bodies, session.settings().focus_body, "the barycentre");

    std::optional<std::size_t> clicked;
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                  ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY;
    const float below = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    if (ImGui::BeginTable("bodies", 8, flags,
                          ImVec2(0.0F, std::max(ImGui::GetContentRegionAvail().y - below, 60.0F)))) {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("Body");
        ImGui::TableSetupColumn("GM [km\u00b3/s\u00b2]");
        ImGui::TableSetupColumn("Mass");
        ImGui::TableSetupColumn("Radius");
        ImGui::TableSetupColumn("Distance");
        ImGui::TableSetupColumn("Speed");
        ImGui::TableSetupColumn("Clock runs slow by");
        ImGui::TableSetupColumn("Clock has lost");
        ImGui::TableHeadersRow();

        const std::span<const double> clock_rates = simulation.clock_rates();
        const std::span<const double> clock_lags = simulation.clock_lags();
        for (std::size_t i = 0; i < count; ++i) {
            const BodyInfo& body = bodies[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();

            ImGui::TableNextColumn();
            const float swatch = ImGui::GetTextLineHeight();
            ImGui::ColorButton("##colour", ImVec4(body.color[0], body.color[1], body.color[2], 1.0F),
                               ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder, ImVec2(swatch, swatch));
            ImGui::SameLine();
            if (ImGui::Selectable(std::string(body.name).c_str(), followed == i, ImGuiSelectableFlags_SpanAllColumns)) {
                clicked = i;
            }

            ImGui::TableNextColumn();
            text("{}", format_gm(simulation.gm()[i]));
            ImGui::TableNextColumn();
            text("{}", format_mass(simulation.gm()[i] / constants::G));
            ImGui::TableNextColumn();
            text("{}", body.radius > 0.0 ? format_length(body.radius) : std::string("-"));
            ImGui::TableNextColumn();
            text("{}", followed == i ? std::string("-") : format_length((shown.position[i] - from).norm()));
            ImGui::TableNextColumn();
            text("{}", followed == i ? std::string("-") : format_speed((shown.velocity[i] - moving).norm()));
            ImGui::TableNextColumn();
            if (i < clock_rates.size()) {
                text("{}  ({})", format_power(clock_rates[i]), format_time_lost(clock_rates[i]));
            }
            ImGui::TableNextColumn();
            if (i < clock_lags.size()) {
                text("{}", format_seconds(clock_lags[i]));
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Distance and speed from %s. Click a body to follow it.", reference.c_str());
    ImGui::SetItemTooltip("GM (the gravitational constant G times the mass) is what moves the bodies.\n"
                          "For the Sun, the planets and the Moon it is known to ten digits (JPL DE440);\n"
                          "for the stars, pulsars and black holes only to two to four, so not every digit\n"
                          "shown is known. The mass in kilograms is GM / G, and G is known to five digits only.\n\n"
                          "Clock: a clock moving with the centre of the body, not counting the body's own gravity,\n"
                          "against the time of the simulation, which is that of a clock at rest far from everything.\n"
                          "It runs slow because it moves (v\u00b2/2c\u00b2) and because it is deep in the others' "
                          "gravity (GM/rc\u00b2).");
    ImGui::End();

    if (clicked) {
        session.focus_on(static_cast<int>(*clicked));
    }
}

void Workspace::draw_diagnostics_panel(view::Session& session) {
    if (!ImGui::Begin(diagnostics_title, &show_diagnostics_)) {
        ImGui::End();
        return;
    }
    const Simulation& simulation = session.simulation();
    const std::span<const BodyInfo> bodies = simulation.bodies();
    view::ViewSettings& settings = session.settings();
    const History& history = simulation.history();

    view::conservation_series(history, conservation_);
    const std::optional<std::size_t> orbiting = body_index(settings.orbit_body, bodies.size());
    const std::optional<std::size_t> around = body_index(settings.orbit_around, bodies.size());
    const bool relativistic = simulation.model() == GravityModel::relativistic;
    // Asked for with no orbit chosen (a body that is not there), the series comes back empty.
    constexpr std::size_t no_body = std::numeric_limits<std::size_t>::max();
    view::orbit_series(history, simulation.gm(), orbiting.value_or(no_body), around.value_or(no_body), simulation.ppn(),
                       relativistic ? 1.0 / constants::c2 : 0.0, orbit_);
    const int orbit_samples = static_cast<int>(orbit_.size());

    // Side by side where there is room, otherwise one below the other.
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const bool side_by_side = ImGui::GetContentRegionAvail().x > 60.0F * ImGui::GetFontSize();
    const float tall =
        side_by_side ? std::max(ImGui::GetContentRegionAvail().y - 3.2F * line, 8.0F * line) : 10.0F * line;
    if (!ImGui::BeginTable("plots", side_by_side ? 3 : 1, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::End();
        return;
    }

    // --- What should be conserved ------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::TextUnformatted("Conserved quantities: relative change");
    ImGui::SetItemTooltip("Total energy, momentum and angular momentum of the system, each as defined by the law\n"
                          "of gravity in use. They should not change at all: what is plotted is the error of the\n"
                          "integration, and should stay near 1e-16, the precision of the numbers themselves.\n"
                          "Changing the law of gravity starts the comparison again.");
    if (begin_time_plot("##conservation", tall + (side_by_side ? 2.0F * line : 0.0F), "%.1e", conservation_view_)) {
        const std::array<PlotSeries, 3> series = {
            {{"energy", conservation_.days, conservation_.energy},
             {"momentum", conservation_.days, conservation_.momentum},
             {"angular momentum", conservation_.days, conservation_.angular_momentum}}};
        plot_series(series, conservation_view_, "after", describe_days, describe_relative);
        ImPlot::EndPlot();
    }

    // --- The barycentre --------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::TextUnformatted("Barycentre: departure from uniform motion [m]");
    ImGui::SetItemTooltip("The centre of mass of the system moves in a straight line at constant speed.\n"
                          "How far it has strayed from that line is another measure of the integration's error.");
    if (begin_time_plot("##barycentre", tall + (side_by_side ? 2.0F * line : 0.0F), "%.1e", barycentre_view_)) {
        const std::array<PlotSeries, 1> series = {{{"barycentre", conservation_.days, conservation_.barycenter}}};
        plot_series(series, barycentre_view_, "after", describe_days,
                    [](double metres) { return view::describe_length(metres); });
        ImPlot::EndPlot();
    }

    // --- An orbit ----------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::TextUnformatted("Orbit of");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(7.0F * ImGui::GetFontSize());
    body_combo("##orbit-body", bodies, settings.orbit_body, nullptr); // an orbit is of a body around a body
    ImGui::SameLine();
    ImGui::TextUnformatted("around");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(7.0F * ImGui::GetFontSize());
    body_combo("##orbit-around", bodies, settings.orbit_around, nullptr); // an orbit is of a body around a body
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    ImGui::SetItemTooltip(
        "How far periapsis, the point of the orbit closest to the other body, has turned.\n"
        "At each instant the orbit is the ellipse the body would follow from its present position and\n"
        "velocity if the two bodies were alone and gravity were Newton's. Newton's gravity between two\n"
        "bodies keeps that ellipse fixed. Relativity turns it steadily: Mercury's by the famous\n"
        "43 arcseconds per century. The pull of other bodies turns it too, and makes it swing, and so\n"
        "do the shapes of the bodies: the Earth's flattening turns the Moon's orbit some ten thousand\n"
        "times faster than relativity does.\n\n"
        "Try it: Earth and Moon alone, at a year per second, with the shapes of the bodies switched off\n"
        "in the Simulation panel, with general relativity and with Newton.");

    if (orbit_samples == 0) {
        ImGui::TextDisabled("Choose two different bodies.");
    } else if (orbit_.period > 0.0) {
        text("Period {}, a = {}, e = {:.4f}", format_duration(orbit_.period),
             format_length(orbit_.semi_major_axis.back()), orbit_.eccentricity.back());
        // The formula for the turn is the first term of a series in GM/(c^2 p). Where one
        // revolution would turn the orbit by a tenth of a radian or more (a path that all but
        // falls into the other body, or one around a black hole close by), it says nothing.
        const double turn_per_orbit = orbit_.predicted_rate * orbit_.period / constants::day; // [arcsec]
        if (relativistic && std::abs(turn_per_orbit) > 0.1 * 206'264.8) {
            ImGui::TextDisabled("Relativity alone: the orbit passes too close for the weak-field formula.");
        } else if (relativistic) {
            text("Relativity alone: {:.4g} arcseconds per century", orbit_.predicted_rate * 36'525.0);
        } else {
            ImGui::TextDisabled("Newton's gravity alone does not turn it.");
        }
    } else {
        ImGui::TextDisabled("Not in a closed orbit: passing by.");
    }
    if (begin_time_plot("##orbit", tall, "%.3g", orbit_view_)) {
        std::vector<PlotSeries> series = {{"turn [arcsec]", orbit_.days, orbit_.periapsis_turn}};
        if (!orbit_.predicted_turn.empty()) {
            series.push_back({"relativity alone", orbit_.days, orbit_.predicted_turn});
        }
        plot_series(series, orbit_view_, "after", describe_days,
                    [](double arcseconds) { return std::format("{:.4g} arcseconds", arcseconds); });
        ImPlot::EndPlot();
    }
    ImGui::EndTable();
    ImGui::End();
}

void Workspace::draw_performance_panel(view::Session& session, gfx::Renderer& renderer, const FrameInfo& info) {
    if (!ImGui::Begin(performance_title, &show_performance_)) {
        ImGui::End();
        return;
    }
    const float line = ImGui::GetTextLineHeightWithSpacing();
    // Side by side where there is room, otherwise one below the other.
    const bool side_by_side = ImGui::GetContentRegionAvail().x > 60.0F * ImGui::GetFontSize();
    if (!ImGui::BeginTable("performance", side_by_side ? 3 : 1, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::End();
        return;
    }

    // --- Frames -------------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Frames");
    const double frame_ms = 1000.0 * smoothed_frame_seconds_;
    text("{:.2f} ms per frame, {:.0f} frames per second", frame_ms, frame_ms > 0.0 ? 1000.0 / frame_ms : 0.0);
    const ImPlotAxisFlags fit = watch_plot("##frame-times", frames_view_);
    if (ImPlot::BeginPlot("##frame-times", ImVec2(-1.0F, 6.0F * line),
                          ImPlotFlags_NoMouseText | ImPlotFlags_NoLegend)) {
        ImPlot::SetupAxes(nullptr, "ms", fit | ImPlotAxisFlags_NoTickLabels, fit);
        ImPlot::SetupAxisLimitsConstraints(ImAxis_Y1, 0.0, 1.0e6);
        // Oldest first: the record is a ring once full. x counts frames back from the newest.
        const std::size_t kept = frame_times_.size();
        plot_scratch_.resize(2 * kept);
        const std::span<double> ago(plot_scratch_.data(), kept);
        const std::span<double> ms(plot_scratch_.data() + kept, kept);
        for (std::size_t i = 0; i < kept; ++i) {
            ago[i] = -static_cast<double>(kept - 1 - i);
            ms[i] = static_cast<double>(frame_times_[(next_frame_time_ + i) % kept]);
        }
        const std::array<PlotSeries, 1> series = {{{"frame time", ago, ms}}};
        plot_series(
            series, frames_view_, "frames ago:", [](double frames) { return std::format("{:.0f}", -frames); },
            [](double milliseconds) { return std::format("{:.2f} ms", milliseconds); });
        ImPlot::EndPlot();
    }

    // --- Physics ------------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Physics");
    const Pacer::Result& update = session.last_update();
    text("{} steps last frame, {:.0f} per second", update.steps, smoothed_steps_per_second_);
    if (smoothed_step_seconds_ > 0.0) {
        // Seconds of physics per second of real time.
        text("{} per step", format_seconds(smoothed_step_seconds_));
        text("The physics takes {:.0f} % of the time", 100.0 * smoothed_step_seconds_ * smoothed_steps_per_second_);
    } else {
        ImGui::TextDisabled("No step timed yet.");
    }
    if (update.behind) {
        ImGui::TextColored(ImVec4(1.0F, 0.75F, 0.3F, 1.0F), "Cannot keep up with the time warp asked for.");
    }
    const kernels::KernelSet& active = kernels::active();
    text("Kernels: {} ({})", active.name, active.instructions());
    ImGui::SetItemTooltip("The implementation of the inner loops (the forces between the bodies) and the\n"
                          "processor instructions it uses on this machine. All implementations give the\n"
                          "same results to within rounding, which tests hold them to; they differ in speed.\n"
                          "Another can be chosen in the Preferences panel.");

    // --- Drawing ------------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Drawing");
    const gfx::AdapterInfo& adapter = renderer.adapter();
    text("{}", adapter.device);
    text("{}{}", adapter.kind, adapter.software ? ", on the CPU" : "");
    text("Renderer: {} on {}", renderer.name(), gfx::to_string(adapter.api));
    text("Shader arithmetic: {}", shader_math_title(info.preferences.shader_math));
    ImGui::SetItemTooltip("%s", std::string(shader_math_note(info.preferences.shader_math)).c_str());
    if (ImGui::Button("Preferences...")) {
        show_panel(preferences_title);
    }
    ImGui::SetItemTooltip("Where another rendering library, graphics interface, arithmetic\n"
                          "or implementation of the inner loops is chosen.");
    ImGui::EndTable();
    ImGui::End();
}

view::Preferences Workspace::preferences_in_use(const gfx::Renderer& renderer, const FrameInfo& info) {
    view::Preferences in_use = info.preferences;
    in_use.renderer = std::string(renderer.name());
    in_use.kernels = std::string(kernels::active().name);
    in_use.typeface = std::string(current_font());
    return in_use;
}

void Workspace::draw_preferences_panel(gfx::Renderer& renderer, const FrameInfo& info) {
    if (!ImGui::Begin(preferences_title, &show_preferences_)) {
        ImGui::End();
        return;
    }
    const view::Preferences in_use = preferences_in_use(renderer, info);
    view::Preferences wanted = in_use;
    const float chooser = 14.0F * ImGui::GetFontSize();
    // Side by side where there is room, otherwise one below the other.
    const bool side_by_side = ImGui::GetContentRegionAvail().x > 60.0F * ImGui::GetFontSize();
    if (!ImGui::BeginTable("preferences", side_by_side ? 3 : 1, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::End();
        return;
    }

    // --- Drawing ------------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Drawing");
    // A setting the build leaves no choice in is stated, not offered.
    if (info.renderers.size() >= 2) {
        ImGui::SetNextItemWidth(chooser);
        if (ImGui::BeginCombo("Renderer", in_use.renderer.c_str())) {
            for (const std::string_view other : info.renderers) {
                if (ImGui::Selectable(std::string(other).c_str(), other == in_use.renderer)) {
                    wanted.renderer = std::string(other);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("The rendering libraries this build contains: each draws the same picture\n"
                              "through the graphics interfaces below, in its own way.\n"
                              "Choosing another replaces the renderer; the simulation carries on.\n"
                              "Which exist is decided when the program is built (STF_RENDERERS).");
    } else {
        text("Renderer: {}", in_use.renderer);
        ImGui::SetItemTooltip("The one rendering library this build contains\n"
                              "(decided when the program is built: STF_RENDERERS).");
    }

    const gfx::AdapterInfo& adapter = renderer.adapter();
    const bool automatic = in_use.gpu_api == gfx::GpuApi::automatic;
    const std::string api_in_use = automatic ? std::format("Automatic ({})", gfx::to_string(adapter.api))
                                             : std::string(gfx::to_string(adapter.api));
    // One entry for each API: what is chosen is the API, and the renderer takes the first
    // device that offers it (a dedicated GPU before an integrated one). The devices are named
    // in the entry's tooltip.
    std::vector<gfx::GpuApi> apis;
    for (const gfx::AdapterInfo& other : info.adapters) {
        if (!std::ranges::contains(apis, other.api)) {
            apis.push_back(other.api);
        }
    }
    const auto devices_of = [&](gfx::GpuApi api) {
        std::string devices;
        for (const gfx::AdapterInfo& one : info.adapters) {
            if (one.api == api) {
                devices += std::format("{}{} ({})", devices.empty() ? "" : "\n", one.device, one.kind);
            }
        }
        return devices;
    };
    if (apis.size() >= 2) {
        ImGui::SetNextItemWidth(chooser);
        if (ImGui::BeginCombo("GPU API", api_in_use.c_str())) {
            if (ImGui::Selectable("Automatic", automatic)) {
                wanted.gpu_api = gfx::GpuApi::automatic;
            }
            ImGui::SetItemTooltip("The best this system offers, whichever that is.");
            for (const gfx::GpuApi api : apis) {
                if (ImGui::Selectable(std::string(gfx::to_string(api)).c_str(), !automatic && api == adapter.api)) {
                    wanted.gpu_api = api;
                }
                ImGui::SetItemTooltip(
                    "%s",
                    std::format("Devices it is offered on, the first of which is used:\n{}", devices_of(api)).c_str());
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("The graphics interfaces this renderer can draw through on this machine.\n"
                              "Choosing another replaces the renderer; the simulation carries on.\n"
                              "Which exist is decided when the program is built (STF_GPU_APIS).");
    } else {
        text("GPU API: {}", gfx::to_string(adapter.api));
        ImGui::SetItemTooltip("%s", std::format("The one graphics interface this renderer can draw through here\n"
                                                "(decided when the program is built: STF_GPU_APIS), on:\n{}",
                                                devices_of(adapter.api))
                                        .c_str());
    }

    ImGui::SetNextItemWidth(chooser);
    if (ImGui::BeginCombo("Shader arithmetic", shader_math_title(in_use.shader_math))) {
        for (const gfx::ShaderMath math : gfx::all_shader_math()) {
            if (ImGui::Selectable(shader_math_title(math), math == in_use.shader_math)) {
                wanted.shader_math = math;
            }
            ImGui::SetItemTooltip("%s", std::string(shader_math_note(math)).c_str());
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("How the GPU carries out the arithmetic of the sheet and the lattice, which is\n"
                          "arranged to be exact enough in single precision if it is done as written.\n"
                          "Now: %s",
                          std::string(shader_math_note(in_use.shader_math)).c_str());

    ImGui::Checkbox("In step with the display", &wanted.vsync);
    ImGui::SetItemTooltip("On: a picture is shown when the display is ready for one.\n"
                          "Off: pictures are drawn as fast as they can be, which is for measuring.");

    // --- Calculating --------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Calculating");
    ImGui::SetNextItemWidth(chooser);
    if (ImGui::BeginCombo("Kernels", in_use.kernels.c_str())) {
        for (const kernels::KernelSet& set : kernels::available()) {
            if (ImGui::Selectable(std::string(set.name).c_str(), set.name == in_use.kernels)) {
                wanted.kernels = std::string(set.name);
            }
            ImGui::SetItemTooltip("Uses %s on this machine.", set.instructions());
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The implementation of the inner loops (the forces between the bodies).\n"
                          "All of them give the same results to within rounding, which tests hold them to;\n"
                          "they differ in speed.\n"
                          "Which exist is decided when the program is built (STF_SIMD, STF_ENABLE_*).");
    text("Instructions: {}", kernels::active().instructions());
    ImGui::SetItemTooltip("The processor instructions these kernels use on this machine.");

    // --- Interface ----------------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Interface");
    if (font_names().size() >= 2) {
        ImGui::SetNextItemWidth(chooser);
        if (ImGui::BeginCombo("Typeface", std::string(font_title(in_use.typeface)).c_str())) {
            for (const std::string_view name : font_names()) {
                if (ImGui::Selectable(std::string(font_title(name)).c_str(), name == in_use.typeface)) {
                    wanted.typeface = std::string(name);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("Which exist is decided when the program is built (STF_FONTS).");
    } else {
        text("Typeface: {}", font_title(in_use.typeface));
        ImGui::SetItemTooltip("The one typeface this build contains (STF_FONTS).");
    }

    ImGui::EndTable();

    ImGui::Spacing();
    // The defaults name what the build starts with; where they name nothing (a caller that
    // gives none), what is in use stays.
    view::Preferences defaults = info.default_preferences;
    if (defaults.renderer.empty()) {
        defaults.renderer = in_use.renderer;
    }
    if (defaults.kernels.empty()) {
        defaults.kernels = in_use.kernels;
    }
    if (defaults.typeface.empty()) {
        defaults.typeface = in_use.typeface;
    }
    ImGui::BeginDisabled(in_use == defaults);
    if (ImGui::Button("Defaults")) {
        wanted = defaults;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Everything here as the program chooses it when nothing was ever chosen.");
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0F);
    if (info.preferences_file.empty()) {
        ImGui::TextDisabled("This run does not remember what is chosen here.");
    } else {
        ImGui::TextDisabled("Remembered between runs, in %s", std::string(info.preferences_file).c_str());
    }
    ImGui::PopTextWrapPos();

    ImGui::End();
    if (wanted != in_use) {
        requested_preferences_ = std::move(wanted);
    }
}

void Workspace::draw_physics_panel(view::Session& session) {
    if (!ImGui::Begin(physics_title, &show_physics_)) {
        ImGui::End();
        return;
    }
    const Simulation& simulation = session.simulation();
    const std::span<const BodyInfo> bodies = simulation.bodies();
    const bool relativistic = simulation.model() == GravityModel::relativistic;

    ImGui::SeparatorText("Law of gravity");
    if (relativistic) {
        paragraph("Einstein's general relativity, in its first correction to Newton's gravity (first "
                  "post-Newtonian order: the Einstein-Infeld-Hoffmann equations for point masses). This is the "
                  "form NASA/JPL uses for its DE440 tables of where the planets are (Park et al. 2021, eq. 27). "
                  "Each body is pulled as Newton says, plus small corrections of about the size of "
                  "(speed / speed of light)\u00b2 and GM/rc\u00b2.");
        const PpnParameters ppn = simulation.ppn();
        paragraph(std::format("PPN parameters (two numbers that tell general relativity apart from theories "
                              "close to it): beta = {:.6g}, gamma = {:.6g}{}",
                              ppn.beta, ppn.gamma,
                              ppn == PpnParameters{} ? " (general relativity)" : " (not general relativity)"));
    } else {
        paragraph("Newton's inverse-square law, without relativity: for comparison.");
    }

    // The shapes of the bodies, where they act.
    if (simulation.acting(Effect::figures)) {
        ImGui::SeparatorText("The shapes of the bodies");
        std::string shaped;
        for (const BodyInfo& body : bodies) {
            if (!body.figure.empty()) {
                shaped += std::format("{}{}", shaped.empty() ? "" : " and ", body.name);
            }
        }
        paragraph(std::format("{} pull as the bodies they are, not as points: through the zonal harmonics of "
                              "their fields (their flattening and its finer unevenness, as in JPL's DE440), about "
                              "axes that are prescribed (the Earth's turns as precession and nutation turn it). "
                              "The spins that would take up what the orbits gain or lose are not modelled.",
                              shaped));
    }

    // How relativistic the system is: the largest slowing of a body's clock.
    const std::span<const double> clock_rates = simulation.clock_rates();
    if (!clock_rates.empty() && clock_rates.size() <= bodies.size()) {
        const auto largest = std::ranges::max_element(clock_rates);
        const auto which = static_cast<std::size_t>(largest - clock_rates.begin());
        paragraph(
            std::format("Largest (v\u00b2/2 + GM/r)/c\u00b2 now: {} ({})", format_power(*largest), bodies[which].name));
        ImGui::SetItemTooltip("How relativistic the system is. The corrections of general relativity are of this\n"
                              "relative size; what first post-Newtonian order leaves out is of its square.");
        paragraph(std::format("Left out at second order: about {}", format_power(*largest * *largest)));
    }

    ImGui::SeparatorText("Integration");
    paragraph("The motion is moved on in fixed steps of time, by an implicit Gauss-Legendre Runge-Kutta method "
              "(4 stages, order 8). It treats both directions of time alike, so the energy does not drift. The step "
              "never changes with the frame rate; it is "
              "halved only while two bodies pass so close that it would be too coarse. What is shown between "
              "two steps is interpolated for display only.");
    paragraph(std::format("Step {}, last one solved in {} iterations", format_duration(simulation.step_size()),
                          simulation.last_step().iterations));

    // The scenarios of the solar system are in its own coordinates; the others in those of
    // their own centre of mass, laid out as the system is seen on the sky.
    const Scenario& scenario = simulation.scenario();
    const std::string_view group = scenario_group(scenario.key);
    const bool solar_system = group == "Solar system";
    ImGui::SeparatorText("Coordinates and data");
    if (solar_system) {
        paragraph("Barycentric coordinates along the axes of the ecliptic of J2000; time is barycentric dynamical "
                  "time (TDB). SI units in double precision.");
    } else if (!group.empty()) {
        paragraph("Harmonic coordinates (the standard ones for these equations) in which the system's centre "
                  "of mass is at rest, laid out as the system "
                  "is seen from here: x to the west on the sky, y to the north, z towards us. Time is that of a "
                  "clock at rest far from the system. SI units in double precision.");
    } else {
        paragraph("Harmonic coordinates and their time, as the scenario gives them. SI units in double precision.");
    }
    if (!scenario.source.empty()) {
        paragraph(scenario.source);
    }
    paragraph(std::format("It starts at {} TDB.", format_date(scenario.epoch_jd_tdb)));

    ImGui::SeparatorText("The sheet");
    paragraph("A standard teaching picture, drawn as a graph: its depth is the fraction by which clocks run "
              "slow there, the sum of GM/rc\u00b2 over the bodies (the leading part of the time component of the "
              "metric, the mathematical description of spacetime; IAU 2000, Resolution B1.3). It is not the "
              "shape of space. Inside a body the potential of a uniform sphere is drawn; the motion never uses "
              "it.");
    paragraph("Its scale runs as deep as a well can be seen: under a body too small to see, to where the well is "
              "as wide as the dot the body is drawn as. Close to a neutron star or a black hole the sum is up to "
              "a fifth more than the exact slowing (8 % at a neutron star's surface); at a horizon both say "
              "that clocks stand still, as seen from far away. So close to a black hole, these equations are no "
              "longer accurate.");

    ImGui::SeparatorText("The shells");
    paragraph("The same quantity as the depth of the sheet, in space: each shell is a surface on which the sum of "
              "GM/rc\u00b2 has one value. Nothing is exaggerated. They are found in double precision, every "
              "corner on its shell to rounding error; a plane cuts them in the contour lines of the sheet over "
              "that plane.");

    ImGui::SeparatorText("The lattice");
    paragraph("An illustration made for this program, not a standard picture of physics: the effect it shows "
              "is real, the way of drawing it is this program's own.");
    paragraph("By the space part of the metric a cell of coordinates holds more space than in flat space, by the "
              "fraction 3 gamma GM/rc\u00b2. Each node of a regular grid is drawn nearer the bodies, so that every "
              "cell of the grid holds the same amount of space. Exact around one body; among several, exact to "
              "first order in their pulls, which is what the real ones are.");

    ImGui::SeparatorText("Not modelled");
    if (std::ranges::any_of(bodies, [](const BodyInfo& body) { return body.kind == BodyKind::spacecraft; })) {
        bullet("What moves a spacecraft besides gravity: sunlight, and its own thrusters and leaking gas. A "
               "spacecraft here has no mass and falls freely. Ulysses, moved by gravity alone, is 125 km from "
               "the path it was tracked on after a month and 21 000 km after a year: for a spacecraft this is "
               "the largest error by far.");
    }
    if (solar_system) {
        if (simulation.acting(Effect::figures)) {
            bullet("The Moon's own shape and turning, and the tides: with the Earth's shape the Moon is 0.5 km from "
                   "where JPL has it after a year, relative to the Earth, and 6 km after ten. This is the largest "
                   "error for the Moon.");
        } else {
            bullet("The shapes of the bodies and their tides: every body is a point. Without the Earth's bulge the "
                   "Moon is about 2 km from where JPL has it after a month and 23 km after a year. Switch on "
                   "\"Shapes of the bodies\" in the Simulation panel to have it.");
        }
        bullet("Asteroids and the moons of other planets (each of those planets stands for its whole system).");
        bullet("Spin: frame dragging by the Sun's.");
        bullet("Second post-Newtonian order, gravitational radiation.");
        ImGui::TextDisabled("The README (Validation) compares the result with JPL's ephemeris.");
    } else {
        bullet("Second post-Newtonian order and beyond. What is left out is of the size given above under \"Left "
               "out at second order\": small for stars and pulsars, not small for black holes that pass close.");
        bullet("Gravitational waves, which carry energy off and bring the bodies of a close pair together.");
        bullet("Spin and frame dragging; the shapes of the bodies, their tides, and gas passing between them.");
        bullet("Whatever else is there: other stars, gas, the galaxy around them.");
        ImGui::TextDisabled("docs/PHYSICS.md gives the measurements each system is made from and checked against.");
    }
    ImGui::End();
}

} // namespace stf::ui
