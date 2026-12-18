// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The Graph panel: any quantity of a body against time, or against another, over the
// recorded past.
module;

#include <imgui.h>
#include <implot.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

module stf.ui;

import stf.core;
import stf.scenario;
import stf.sim;
import stf.view;
import :plots;
import :widgets;

namespace stf::ui {

namespace {

// The quantities a graph offers: those of the trails, but the bodies' own colours.
bool graphable(const view::TrailQuantity& quantity) {
    return quantity.color != view::TrailColor::body;
}

// The name of a series: whose, what, and from what; with its unit.
// What an axis or a series shows, with the unit it is in, if it is given one.
std::string name_of(const Workspace::GraphAxis& axis, std::span<const BodyInfo> bodies, std::string_view unit) {
    std::string name = "time";
    if (!axis.time) {
        const view::TrailQuantity& quantity = view::trail_quantity(axis.quantity);
        name = std::format("{}: {}", body_name(bodies, axis.body, "?"), quantity.name);
        if (quantity.from_a_body) {
            name += std::format(" from {}", body_name(bodies, axis.from, "the barycentre"));
        }
    }
    if (!unit.empty()) {
        name += std::format(" [{}]", unit);
    }
    return name;
}

// The choice of one axis or series: what (time, where allowed, or a quantity), whose, and
// from what. True if anything changed.
bool choose_axis(Workspace::GraphAxis& axis, std::span<const BodyInfo> bodies, bool time_allowed) {
    bool changed = false;
    const float wide = 9.0F * ImGui::GetFontSize();
    const float narrow = 6.5F * ImGui::GetFontSize();
    ImGui::SetNextItemWidth(wide);
    const std::string current = axis.time ? std::string("Time") : std::string(view::trail_quantity(axis.quantity).name);
    if (ImGui::BeginCombo("##what", current.c_str())) {
        if (time_allowed && ImGui::Selectable("Time", axis.time)) {
            axis.time = true;
            changed = true;
        }
        for (const view::TrailQuantity& quantity : view::trail_quantities()) {
            if (!graphable(quantity)) {
                continue;
            }
            if (ImGui::Selectable(std::string(quantity.name).c_str(), !axis.time && axis.quantity == quantity.color)) {
                axis.time = false;
                axis.quantity = quantity.color;
                changed = true;
            }
            ImGui::SetItemTooltip("%s", std::string(quantity.meaning).c_str());
        }
        ImGui::EndCombo();
    }
    if (axis.time) {
        return changed;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("of");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(narrow);
    changed |= body_combo("##body", bodies, axis.body, nullptr);
    if (view::trail_quantity(axis.quantity).from_a_body) {
        ImGui::SameLine();
        ImGui::TextUnformatted("from");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(narrow);
        changed |= body_combo("##from", bodies, axis.from);
    }
    return changed;
}

} // namespace

void Workspace::draw_graph_panel(view::Session& session) {
    if (!ImGui::Begin(graph_title, &show_graph_)) {
        ImGui::End();
        return;
    }
    const Simulation& simulation = session.simulation();
    const std::span<const BodyInfo> bodies = simulation.bodies();
    const std::size_t count = bodies.size();

    // A new system starts with one series: the orbit the Diagnostics panel looks at, as
    // distance against time.
    if (graph_for_ != simulation.scenario().key || graph_bodies_ != count) {
        graph_for_ = simulation.scenario().key;
        graph_bodies_ = count;
        const view::ViewSettings& settings = session.settings();
        GraphAxis first{.time = false, .quantity = view::TrailColor::distance, .body = 0, .from = view::barycenter};
        const auto spacecraft = std::ranges::find(bodies, BodyKind::spacecraft, &BodyInfo::kind);
        if (spacecraft != bodies.end() && settings.focus_body >= 0) {
            // A mission: how far the (first) spacecraft is from what it passes.
            first.body = static_cast<int>(spacecraft - bodies.begin());
            first.from = settings.focus_body;
        } else if (settings.orbit_body >= 0 && static_cast<std::size_t>(settings.orbit_body) < count) {
            first.body = settings.orbit_body;
            first.from = settings.orbit_around;
        } else if (count >= 2) {
            first.body = 1;
            first.from = 0;
        }
        graph_x_ = GraphAxis{};
        graph_y_ = {first};
    }

    // What is plotted against what.
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Across:");
    ImGui::SameLine();
    ImGui::PushID("x");
    choose_axis(graph_x_, bodies, true);
    ImGui::PopID();
    ImGui::SameLine();
    ImGui::Checkbox("Logarithmic", &graph_logarithmic_);
    ImGui::SetItemTooltip("Upwards in powers of ten: for quantities that span many of them,\n"
                          "and to see small changes in something that never comes near zero.");
    std::size_t remove = graph_y_.size();
    for (std::size_t i = 0; i < graph_y_.size(); ++i) {
        ImGui::PushID(std::format("up{}", i).c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(i == 0 ? "Up:" : "and:");
        ImGui::SameLine();
        choose_axis(graph_y_[i], bodies, false);
        if (graph_y_.size() > 1) {
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) {
                remove = i;
            }
            ImGui::SetItemTooltip("Take this series away");
        }
        ImGui::PopID();
    }
    if (remove < graph_y_.size()) {
        graph_y_.erase(graph_y_.begin() + static_cast<std::ptrdiff_t>(remove));
    }
    ImGui::SameLine();
    if (graph_y_.size() < 8 && ImGui::SmallButton("Add a series")) {
        graph_y_.push_back(graph_y_.back());
    }
    ImGui::SetItemTooltip("Another quantity on the same graph. A click on a name in the legend hides it\n"
                          "and shows it again.");

    // The numbers, over the whole recorded past.
    const History& history = simulation.history();
    const std::span<const double> gm = simulation.gm();
    graph_xs_.resize(history.size());
    if (graph_x_.time) {
        for (std::size_t k = 0; k < history.size(); ++k) {
            graph_xs_[k] = history.time(k);
        }
    } else {
        view::quantity_series(history, gm, graph_x_.quantity, static_cast<std::size_t>(std::max(graph_x_.body, 0)),
                              graph_x_.from, graph_xs_);
    }
    graph_ys_.resize(graph_y_.size());
    graph_labels_.resize(graph_y_.size());
    for (std::size_t i = 0; i < graph_y_.size(); ++i) {
        const GraphAxis& axis = graph_y_[i];
        view::quantity_series(history, gm, axis.quantity, static_cast<std::size_t>(std::max(axis.body, 0)), axis.from,
                              graph_ys_[i]);
    }

    // Each axis in the unit that suits its numbers: the values are divided by it, and the
    // readout multiplies them back. Up the side, one unit if all the series measure the same.
    const auto largest = [](std::span<const double> values) {
        double most = 0.0;
        for (const double value : values) {
            if (std::isfinite(value)) {
                most = std::max(most, std::abs(value));
            }
        }
        return most;
    };
    const view::Measure x_measure = graph_x_.time ? view::Measure::time : view::measure_of(graph_x_.quantity);
    const view::Unit x_unit = view::unit_for(x_measure, largest(graph_xs_));
    for (double& value : graph_xs_) {
        value /= x_unit.size;
    }
    const view::Measure y_measure = view::measure_of(graph_y_.front().quantity);
    const bool one_measure = std::ranges::all_of(
        graph_y_, [y_measure](const GraphAxis& axis) { return view::measure_of(axis.quantity) == y_measure; });
    double y_largest = 0.0;
    for (const std::vector<double>& ys : graph_ys_) {
        y_largest = std::max(y_largest, largest(ys));
    }
    const view::Unit y_unit = one_measure ? view::unit_for(y_measure, y_largest) : view::Unit{};
    for (std::vector<double>& ys : graph_ys_) {
        for (double& value : ys) {
            value /= y_unit.size;
        }
    }
    for (std::size_t i = 0; i < graph_y_.size(); ++i) {
        // The unit is on the axis when the series share it; otherwise each is in its SI unit,
        // and says so. Two series alike would share a name, and ImPlot would take them for one.
        const std::string_view own_unit = view::trail_quantity(graph_y_[i].quantity).unit;
        graph_labels_[i] = std::format("{}##{}", name_of(graph_y_[i], bodies, one_measure ? "" : own_unit), i);
    }

    const ImPlotAxisFlags fit = watch_plot("##graph", graph_view_);
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const std::string x_name = name_of(graph_x_, bodies, x_unit.name);
    const std::string y_name = y_unit.name.empty() ? std::string() : std::format("[{}]", y_unit.name);
    if (ImPlot::BeginPlot("##graph", ImVec2(-1.0F, std::max(room.y, 8.0F * ImGui::GetFontSize())),
                          ImPlotFlags_NoMouseText)) {
        ImPlot::SetupAxes(x_name.c_str(), y_name.empty() ? nullptr : y_name.c_str(), fit, fit);
        ImPlot::SetupAxisFormat(ImAxis_X1, plain_mark);
        ImPlot::SetupAxisFormat(ImAxis_Y1, plain_mark);
        if (graph_logarithmic_) {
            ImPlot::SetupAxisScale(ImAxis_Y1, ImPlotScale_Log10);
        }
        ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Outside | ImPlotLegendFlags_Horizontal);
        std::vector<PlotSeries> series;
        series.reserve(graph_y_.size());
        for (std::size_t i = 0; i < graph_y_.size(); ++i) {
            const view::TrailColor quantity = graph_y_[i].quantity;
            series.push_back({graph_labels_[i].c_str(), graph_xs_, graph_ys_[i], [quantity, y_unit](double value) {
                                  return view::describe_trail_value(quantity, value * y_unit.size);
                              }});
        }
        const GraphAxis across = graph_x_;
        plot_series(series, graph_view_, graph_x_.time ? "after" : "at",
                    [across, x_unit](double value) {
                        return across.time ? format_duration(value * x_unit.size)
                                           : view::describe_trail_value(across.quantity, value * x_unit.size);
                    },
                    {});
        ImPlot::EndPlot();
    }
    ImGui::End();
}

} // namespace stf::ui
