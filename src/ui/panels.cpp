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
#include <tuple>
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

// Why the shaders' arithmetic is not what was chosen.
constexpr const char* not_chosen_here = "The arithmetic chosen cannot be chosen with this renderer and GPU API.\n"
                                        "It can be asked of Metal, and with Dawn of Direct3D too. bgfx's shaders\n"
                                        "for Direct3D are exact; Vulkan and OpenGL leave it to the driver.";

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

// A plot of values against time: all of them, unless a person has zoomed in or moved it. Its
// axes are marked in plain numbers, in the units their labels name.
// A small plot has its legend inside, in a corner.
bool begin_time_plot(const char* id, float height, const std::string& x_label, const std::string& y_label,
                     PlotView& view, bool small = false) {
    const ImPlotAxisFlags fit = watch_plot(id, view);
    if (!ImPlot::BeginPlot(id, ImVec2(-1.0F, height), ImPlotFlags_NoMouseText)) {
        return false;
    }
    ImPlot::SetupAxes(x_label.c_str(), y_label.c_str(), fit, fit);
    ImPlot::SetupAxisFormat(ImAxis_X1, plain_mark);
    ImPlot::SetupAxisFormat(ImAxis_Y1, plain_mark);
    if (small) {
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_None);
    } else {
        ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Outside | ImPlotLegendFlags_Horizontal);
    }
    return true;
}

// The largest of the values in size; 0 if there are none.
double largest(std::span<const double> values) {
    double most = 0.0;
    for (const double value : values) {
        if (std::isfinite(value)) {
            most = std::max(most, std::abs(value));
        }
    }
    return most;
}

// The values in a unit `unit` of theirs large, kept in `into` for plotting.
std::span<const double> in_unit(std::span<const double> values, double unit, std::vector<double>& into) {
    into.resize(values.size());
    std::ranges::transform(values, into.begin(), [unit](double value) { return value / unit; });
    return into;
}

// What an axis shows and in what: "energy [TJ]".
std::string axis_label(std::string_view quantity, const view::Unit& unit) {
    return unit.name.empty() ? std::string(quantity) : std::format("{} [{}]", quantity, unit.name);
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
    // Time along the bottom of every plot here, in the unit that suits how much has passed.
    const view::Unit time_unit = view::unit_for(view::Measure::time, largest(conservation_.days) * constants::day);
    const std::string time_label = std::string(time_unit.name);
    const std::span<const double> times = in_unit(conservation_.days, time_unit.size / constants::day, plotted_[0]);
    const Describe describe_time = [time_unit](double time) { return format_duration(time * time_unit.size); };

    ImGui::TextUnformatted("Conserved quantities: change since the start");
    ImGui::SetItemTooltip("Total energy, momentum and angular momentum of the system, each as defined by the law\n"
                          "of gravity in use. They should not change at all: what is plotted is the error of the\n"
                          "integration. Under the mouse each change is also given relative to the quantity, which\n"
                          "should stay near 1e-16, the precision of the numbers themselves.\n"
                          "Changing the law of gravity starts the comparison again.");
    {
        // One above the other, each in its own unit.
        struct Conserved {
            const char* id;
            const char* name;
            view::Measure measure;
            std::span<const double> change;
            std::span<const double> relative;
            PlotView& plot_view;
        };
        const std::array<Conserved, 3> conserved = {{
            {"##energy", "energy", view::Measure::energy, conservation_.energy_change, conservation_.energy,
             conservation_view_},
            {"##momentum", "momentum", view::Measure::momentum, conservation_.momentum_change, conservation_.momentum,
             momentum_view_},
            {"##angular-momentum", "angular momentum", view::Measure::angular_momentum,
             conservation_.angular_momentum_change, conservation_.angular_momentum, angular_momentum_view_},
        }};
        const float spacing = ImGui::GetStyle().ItemSpacing.y;
        // They share the height the other columns give one plot; below four lines each, the
        // panel scrolls.
        const float each = std::max((tall + (side_by_side ? 2.0F * line : 0.0F) - 2.0F * spacing) / 3.0F, 4.0F * line);
        for (std::size_t k = 0; k < conserved.size(); ++k) {
            const Conserved& one = conserved[k];
            const view::Unit unit = view::unit_for(one.measure, largest(one.change));
            // The unit alone on the axis (the legend names the quantity), which is short.
            if (begin_time_plot(one.id, each, k + 1 == conserved.size() ? time_label : std::string("##time"),
                                std::string(unit.name), one.plot_view, true)) {
                const view::Measure measure = one.measure;
                const std::array<PlotSeries, 1> series = {
                    {{.label = one.name,
                      .x = times,
                      .y = in_unit(one.change, unit.size, plotted_[1 + k]),
                      .describe_y = [measure,
                                     unit](double value) { return view::describe(measure, value * unit.size); },
                      .also = one.relative,
                      .describe_also = [](double relative) { return std::format("({:.2e} relative)", relative); },
                      .color = ImPlot::GetColormapColor(static_cast<int>(k))}}};
                plot_series(series, one.plot_view, "after", describe_time, {});
                ImPlot::EndPlot();
            }
        }
    }

    // --- The barycentre --------------------------------------------------------------------
    ImGui::TableNextColumn();
    ImGui::TextUnformatted("Barycentre: departure from uniform motion");
    ImGui::SetItemTooltip("The centre of mass of the system moves in a straight line at constant speed.\n"
                          "How far it has strayed from that line is another measure of the integration's error.");
    const view::Unit drift_unit = view::unit_for(view::Measure::length, largest(conservation_.barycenter));
    if (begin_time_plot("##barycentre", tall + (side_by_side ? 2.0F * line : 0.0F), time_label,
                        axis_label("distance", drift_unit), barycentre_view_)) {
        const std::array<PlotSeries, 1> series = {
            {{"barycentre", times, in_unit(conservation_.barycenter, drift_unit.size, plotted_[4])}}};
        plot_series(series, barycentre_view_, "after", describe_time,
                    [drift_unit](double value) { return view::describe_length(value * drift_unit.size); });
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
    const view::Unit turn_unit =
        view::unit_for(view::Measure::angle, std::max(largest(orbit_.periapsis_turn), largest(orbit_.predicted_turn)));
    if (begin_time_plot("##orbit", tall, time_label, axis_label("turn", turn_unit), orbit_view_)) {
        const std::span<const double> orbit_times = in_unit(orbit_.days, time_unit.size / constants::day, plotted_[5]);
        std::vector<PlotSeries> series = {
            {"turn", orbit_times, in_unit(orbit_.periapsis_turn, turn_unit.size, plotted_[6])}};
        if (!orbit_.predicted_turn.empty()) {
            series.push_back(
                {"relativity alone", orbit_times, in_unit(orbit_.predicted_turn, turn_unit.size, plotted_[7])});
        }
        plot_series(series, orbit_view_, "after", describe_time,
                    [turn_unit](double value) { return view::describe(view::Measure::angle, value * turn_unit.size); });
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
    // What the shaders do, which is what was asked for only where it can be chosen.
    const gfx::ShaderMath math = renderer.shader_math();
    const bool as_asked = math == info.preferences.shader_math;
    text("Shader arithmetic: {}{}", shader_math_title(math),
         as_asked ? "" : std::format(" (as {} has it)", gfx::to_string(adapter.api)));
    ImGui::SetItemTooltip("%s%s%s", std::string(shader_math_note(math)).c_str(), as_asked ? "" : "\n\n",
                          as_asked ? "" : not_chosen_here);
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
                          "It can be chosen on Metal, and with Dawn on Direct3D too. bgfx's shaders for\n"
                          "Direct3D are exact; Vulkan and OpenGL leave it to the driver.\n"
                          "Now: %s",
                          std::string(shader_math_note(in_use.shader_math)).c_str());
    if (const gfx::ShaderMath math_in_use = renderer.shader_math(); math_in_use != in_use.shader_math) {
        ImGui::TextDisabled("In use here: %s", shader_math_title(math_in_use));
        ImGui::SetItemTooltip("%s\n\n%s", std::string(shader_math_note(math_in_use)).c_str(), not_chosen_here);
    }

    ImGui::Checkbox("VSync", &wanted.vsync);
    ImGui::SetItemTooltip("In step with the display (vertical sync).\n"
                          "On: a picture is shown when the display is ready for one.\n"
                          "Off: pictures are drawn as fast as they can be, which is for measuring,\n"
                          "unless the frame rate is limited.");

    // A limit on pictures a second: one of the usual ones, or any other typed in.
    const auto limit_title = [](int limit) { return limit > 0 ? std::to_string(limit) : std::string("None"); };
    ImGui::SetNextItemWidth(chooser);
    if (ImGui::BeginCombo("Frame rate limit", limit_title(in_use.frame_limit).c_str())) {
        for (const int limit : {0, 30, 60, 90, 120, 144, 165, 240}) {
            if (ImGui::Selectable(limit_title(limit).c_str(), limit == in_use.frame_limit)) {
                wanted.frame_limit = limit;
            }
        }
        ImGui::Separator();
        int typed = in_use.frame_limit;
        ImGui::SetNextItemWidth(5.0F * ImGui::GetFontSize());
        // Taken when Enter is pressed, not at every key, which would pass through other limits.
        if (ImGui::InputInt("Other", &typed, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue)) {
            wanted.frame_limit = std::clamp(typed, 0, view::most_frames_a_second);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemTooltip("Any number of pictures a second up to %d; 0 for none. Enter takes it.",
                              view::most_frames_a_second);
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The most pictures drawn a second, with or without keeping step with the display:\n"
                          "below what the display takes, it spares the GPU and the battery pictures that\n"
                          "would hardly be seen. None: as many as the display takes, or, out of step\n"
                          "with it, as can be drawn.");

    // What is kept of the shaders compiled at earlier starts, which may be thrown away.
    if (!info.shader_cache.empty()) {
        if (ImGui::GetTime() - kept_shaders_counted_at_ > 2.0) {
            kept_shaders_ = gfx::kept_shaders(info.shader_cache);
            kept_shaders_counted_at_ = ImGui::GetTime();
        }
        text("Kept shaders: {}", kept_shaders_.description());
        const std::string where = info.shader_cache.string();
        ImGui::SetItemTooltip("%s", std::format("What Dawn compiled for the GPU at earlier starts, kept so that later\n"
                                                "starts with the same GPU, driver and settings need not compile it\n"
                                                "again (bgfx's shaders are compiled with the program). In:\n{}",
                                                where)
                                        .c_str());
        ImGui::SameLine();
        ImGui::BeginDisabled(kept_shaders_.files == 0);
        if (ImGui::SmallButton("Delete")) {
            gfx::forget_shaders(info.shader_cache);
            kept_shaders_counted_at_ = -1.0e9; // counted again at once
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Deletes them. Nothing else is lost: the next start with Dawn compiles them\n"
                              "again, which takes a moment, or minutes through Direct3D 11.\n"
                              "From the command line: --clear-shader-cache");
    }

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

    // How the mouse works the camera over the picture.
    ImGui::SeparatorText("Mouse over the picture");
    const auto drag_title = [](view::Drag drag, bool for_shift) {
        switch (drag) {
        case view::Drag::turn:
            return "Turn";
        case view::Drag::move:
            return "Move";
        case view::Drag::zoom:
            return "Zoom";
        case view::Drag::nothing:
            return for_shift ? "As without Shift" : "Nothing";
        }
        return "Nothing";
    };
    const std::array<std::tuple<const char*, view::Drag view::MouseControls::*, bool>, 4> drags{{
        {"Left drag", &view::MouseControls::left, false},
        {"Right drag", &view::MouseControls::right, false},
        {"Middle drag", &view::MouseControls::middle, false},
        {"Shift + drag", &view::MouseControls::shift, true},
    }};
    for (const auto& [label, member, for_shift] : drags) {
        ImGui::SetNextItemWidth(chooser);
        if (ImGui::BeginCombo(label, drag_title(in_use.controls.*member, for_shift))) {
            for (const view::Drag drag : view::all_drags) {
                if (ImGui::Selectable(drag_title(drag, for_shift), drag == in_use.controls.*member)) {
                    wanted.controls.*member = drag;
                }
            }
            ImGui::EndCombo();
        }
    }
    ImGui::SetItemTooltip("What dragging does with any button while Shift is held: one button is\n"
                          "enough to turn, move and zoom (a trackpad).");
    ImGui::Checkbox("Invert zoom", &wanted.controls.invert_zoom);
    ImGui::SetItemTooltip("Off: turning the wheel away from you, or dragging up, comes closer.\n"
                          "On: it goes further away.");
    ImGui::SetNextItemWidth(chooser);
    ImGui::SliderInt("Zoom step", &wanted.controls.zoom_step, view::least_zoom_step, view::most_zoom_step,
                     "%d%% a notch", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("How much closer a notch of the wheel brings the camera, as a share of its\n"
                          "distance (further: the same step back). A drag to zoom over a tenth of the\n"
                          "picture's height does as much.");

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
    // The missions fly in the solar system, in its coordinates and with its bodies.
    const bool solar_system = group == "Solar system" || group == "Spacecraft";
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
    const bool with_moon = std::ranges::any_of(bodies, [](const BodyInfo& body) { return body.key == "moon"; });
    if (solar_system) {
        if (!with_moon) {
            // A mission's scenario has the bodies that matter to it.
            bullet("The bodies this scenario leaves out: it has those whose pull matters most to what it shows.");
        }
        if (!simulation.acting(Effect::figures)) {
            bullet(std::format("The shapes of the bodies and their tides: every body is a point.{} Switch on "
                               "\"Shapes of the bodies\" in the Simulation panel to have them.",
                               with_moon ? " Without the Earth's bulge the Moon is about 2 km from where JPL has it "
                                           "after a month and 23 km after a year."
                                         : ""));
        } else if (with_moon) {
            bullet("The Moon's own shape and turning, and the tides: with the Earth's shape the Moon is 0.5 km from "
                   "where JPL has it after a year, relative to the Earth, and 6 km after ten. This is the largest "
                   "error for the Moon.");
        } else {
            bullet("The tides, and the shapes of bodies other than the Sun and the Earth.");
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
