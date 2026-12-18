// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What every graph of the interface does alike: it follows its data until a person zooms or
// moves it (scroll, drag, a box drawn with the right button), and goes back to following on
// a double-click; under the mouse it reads off every series it shows; a series is hidden and
// shown again by a click on its name in the legend (ImPlot's own).
module;

#include <imgui.h>
#include <implot.h>
#include <implot_internal.h> // the plot as last laid out, and whether a series is shown

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <format>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.ui:plots;

namespace stf::ui {

/// How a graph is looked at: following its data (all of it, as it changes), or held where a
/// person has zoomed or moved it.
struct PlotView {
    bool following = true;
};

/// One series of a graph, as it is drawn: `label` is its name in the legend.
/// A value in words, with its unit, for the readout under the mouse.
using Describe = std::function<std::string(double)>;

struct PlotSeries {
    const char* label;
    std::span<const double> x;
    std::span<const double> y;
    Describe describe_y = {}; ///< its values in words, if not the plot's own way
    /// Another value at each x, said after the plotted one under the mouse ("(1.2e-16 relative)")
    std::span<const double> also = {};
    Describe describe_also = {};
    ImVec4 color = IMPLOT_AUTO_COL; ///< the colour of its line; the next of the colour map unless given
};

/// Writes a mark of an axis as a plain number (ImPlotFormatter): the axes are in units chosen
/// so that their numbers need no powers of ten. What rounding leaves of a mark at zero is 0.
inline int plain_mark(double value, char* buffer, int size, void* /*unused*/) {
    if (std::abs(value) < 1.0e-12) {
        value = 0.0;
    }
    return std::snprintf(buffer, static_cast<std::size_t>(size), "%g", value);
}

inline std::string plain_number(double value) {
    return std::isfinite(value) ? std::format("{:.4g}", value) : std::string("-");
}

/// To be called just before ImPlot::BeginPlot(id, ...): notes whether the person is zooming or
/// moving the plot (as it was laid out last), and returns the flags its axes take: fitted to
/// the data while following, as left otherwise.
inline ImPlotAxisFlags watch_plot(const char* id, PlotView& view) {
    if (const ImPlotPlot* plot = ImPlot::GetPlot(id); plot != nullptr && plot->Hovered) {
        const ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            view.following = true;
        } else if (io.MouseWheel != 0.0F || ImGui::IsMouseDragging(ImGuiMouseButton_Left) ||
                   ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
            view.following = false;
        }
    }
    return view.following ? ImPlotAxisFlags_AutoFit : ImPlotAxisFlags_None;
}

/// Whether the series of that label is shown (not hidden from the legend), in the plot being drawn.
inline bool series_shown(const char* label) {
    const ImPlotItem* item = ImPlot::GetCurrentPlot()->Items.GetItem(label);
    return item == nullptr || item->Show;
}

/// Inside a plot that is held where a person put it: a word in its corner on how to follow the
/// data again.
inline void held_note(const PlotView& view) {
    if (view.following) {
        return;
    }
    const char* note = "held: double-click to follow";
    const ImVec2 corner = ImPlot::GetPlotPos();
    const ImVec2 size = ImPlot::GetPlotSize();
    const float width = ImGui::CalcTextSize(note).x;
    ImPlot::GetPlotDrawList()->AddText(
        ImVec2(corner.x + size.x - width - 4.0F, corner.y + size.y - ImGui::GetTextLineHeight() - 2.0F),
        ImGui::GetColorU32(ImGuiCol_TextDisabled), note);
}

namespace detail {

// The value of a series at x, along its straight segments; not a number outside it.
inline double value_at(const PlotSeries& series, double x) {
    const std::size_t n = std::min(series.x.size(), series.y.size());
    if (n == 0 || !(x >= series.x[0] && x <= series.x[n - 1])) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto after = std::upper_bound(series.x.begin(), series.x.begin() + static_cast<std::ptrdiff_t>(n), x);
    const auto i = static_cast<std::size_t>(std::max<std::ptrdiff_t>(after - series.x.begin(), 1));
    if (i >= n) {
        return series.y[n - 1];
    }
    const double x0 = series.x[i - 1];
    const double x1 = series.x[i];
    const double f = x1 > x0 ? (x - x0) / (x1 - x0) : 0.0;
    return series.y[i - 1] + f * (series.y[i] - series.y[i - 1]);
}

inline bool increasing(std::span<const double> x) {
    return std::ranges::is_sorted(x);
}

} // namespace detail

/// To be called inside the plot, after its series are drawn and before ImPlot::EndPlot. Under
/// the mouse: where every series that is shown passes the mouse's x, when all go forwards in x
/// (series against time); otherwise the nearest point of any. And, while the plot is held, a
/// word in its corner on how to follow the data again.
inline void plot_readout(std::span<const PlotSeries> series, const PlotView& view, const char* x_name,
                         const Describe& describe_x, const Describe& describe_y) {
    const auto say_x = [&](double x) { return describe_x ? describe_x(x) : plain_number(x); };
    const auto say_y = [&](double y, const PlotSeries* of = nullptr) {
        if (of != nullptr && of->describe_y) {
            return of->describe_y(y);
        }
        return describe_y ? describe_y(y) : plain_number(y);
    };
    ImDrawList* list = ImPlot::GetPlotDrawList();
    ImPlot::PushPlotClipRect();
    held_note(view);
    if (ImPlot::IsPlotHovered()) {
        const ImPlotPoint mouse = ImPlot::GetPlotMousePos();
        const bool all_forwards =
            std::ranges::all_of(series, [](const PlotSeries& s) { return detail::increasing(s.x); });
        if (all_forwards) {
            // A line down the plot at the mouse, and every series' value there.
            const float top = ImPlot::GetPlotPos().y;
            const ImVec2 at = ImPlot::PlotToPixels(mouse.x, mouse.y);
            list->AddLine(ImVec2(at.x, top), ImVec2(at.x, top + ImPlot::GetPlotSize().y), IM_COL32(255, 255, 255, 70));
            struct Reading {
                const PlotSeries* series;
                double value;
                ImVec4 color;
            };
            std::vector<Reading> readings;
            for (const PlotSeries& one : series) {
                if (!series_shown(one.label)) {
                    continue;
                }
                const double value = detail::value_at(one, mouse.x);
                if (!std::isfinite(value)) {
                    continue;
                }
                const ImPlotItem* item = ImPlot::GetCurrentPlot()->Items.GetItem(one.label);
                readings.push_back(
                    {&one, value, item != nullptr ? ImGui::ColorConvertU32ToFloat4(item->Color) : ImVec4(1, 1, 1, 1)});
                list->AddCircleFilled(ImPlot::PlotToPixels(mouse.x, value), 3.5F,
                                      ImGui::ColorConvertFloat4ToU32(readings.back().color));
            }
            if (ImGui::BeginTooltip()) {
                ImGui::TextUnformatted(std::format("{} {}", x_name, say_x(mouse.x)).c_str());
                for (const Reading& reading : readings) {
                    const std::string_view label(reading.series->label);
                    const std::string shown(label.substr(0, label.find("##"))); // without what keeps it apart
                    ImGui::TextColored(reading.color, "%s", shown.c_str());
                    ImGui::SameLine();
                    std::string said = say_y(reading.value, reading.series);
                    if (const PlotSeries& one = *reading.series; !one.also.empty() && one.describe_also) {
                        const double also = detail::value_at({.label = one.label, .x = one.x, .y = one.also}, mouse.x);
                        if (std::isfinite(also)) {
                            said += ' ';
                            said += one.describe_also(also);
                        }
                    }
                    ImGui::TextUnformatted(said.c_str());
                }
                ImGui::TextDisabled("scroll: zoom  drag: move  right-drag: a box  double-click: all");
                ImGui::EndTooltip();
            }
        } else {
            // The point of any series nearest the mouse, if it is close.
            const ImVec2 mouse_px = ImGui::GetIO().MousePos;
            float best = 12.0F * 12.0F;
            const PlotSeries* nearest = nullptr;
            std::size_t nearest_i = 0;
            for (const PlotSeries& one : series) {
                if (!series_shown(one.label)) {
                    continue;
                }
                const std::size_t n = std::min(one.x.size(), one.y.size());
                for (std::size_t i = 0; i < n; ++i) {
                    if (!std::isfinite(one.x[i]) || !std::isfinite(one.y[i])) {
                        continue;
                    }
                    const ImVec2 p = ImPlot::PlotToPixels(one.x[i], one.y[i]);
                    const float dx = p.x - mouse_px.x;
                    const float dy = p.y - mouse_px.y;
                    if (dx * dx + dy * dy < best) {
                        best = dx * dx + dy * dy;
                        nearest = &one;
                        nearest_i = i;
                    }
                }
            }
            if (ImGui::BeginTooltip()) {
                if (nearest != nullptr) {
                    list->AddCircle(ImPlot::PlotToPixels(nearest->x[nearest_i], nearest->y[nearest_i]), 5.0F,
                                    IM_COL32(255, 255, 255, 200), 0, 1.5F);
                    const std::string_view label(nearest->label);
                    ImGui::TextUnformatted(std::string(label.substr(0, label.find("##"))).c_str());
                    ImGui::TextUnformatted(std::format("{} {}", x_name, say_x(nearest->x[nearest_i])).c_str());
                    ImGui::TextUnformatted(say_y(nearest->y[nearest_i], nearest).c_str());
                } else {
                    ImGui::TextUnformatted(std::format("{} {}", x_name, say_x(mouse.x)).c_str());
                    ImGui::TextUnformatted(say_y(mouse.y).c_str());
                }
                ImGui::TextDisabled("scroll: zoom  drag: move  right-drag: a box  double-click: all");
                ImGui::EndTooltip();
            }
        }
    }
    ImPlot::PopPlotClipRect();
}

/// Draws the series as lines, then the readout: the usual body of a plot.
inline void plot_series(std::span<const PlotSeries> series, const PlotView& view, const char* x_name,
                        const Describe& describe_x, const Describe& describe_y) {
    for (const PlotSeries& one : series) {
        ImPlotSpec spec;
        spec.LineColor = one.color;
        ImPlot::PlotLine(one.label, one.x.data(), one.y.data(), static_cast<int>(std::min(one.x.size(), one.y.size())),
                         spec);
    }
    plot_readout(series, view, x_name, describe_x, describe_y);
}

} // namespace stf::ui
