// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.spacetime;

namespace stf::view {

namespace {

constexpr double margin = 1.0 / 3.0; // of the distance between the two bodies, before and beyond them
constexpr std::size_t even_samples = 240;
constexpr double growth = 1.15; // between neighbouring samples going away from a body

// The foot of a place in the sheet's plane.
Vec3 foot(const gfx::SheetDescription& sheet, const Vec3& position) {
    return position - (position - sheet.origin).dot(sheet.normal) * sheet.normal;
}

std::optional<Vec3> position_of(const State& shown, int body) {
    if (body < 0 || static_cast<std::size_t>(body) >= shown.size()) {
        return std::nullopt;
    }
    return Vec3(shown.position[static_cast<std::size_t>(body)]);
}

// Whether the sheet's trend has a part of this mass in it: with the field graphed as it is
// found falling with a body, every mass but that body's own has.
bool in_trend(const SheetPlan& sheet, std::size_t source) {
    return sheet.legend.local_to >= 0 && source < sheet.bodies.size() &&
           sheet.bodies[source] != static_cast<std::size_t>(sheet.legend.local_to);
}

} // namespace

double sheet_share(const SheetPlan& sheet, std::size_t source, const Vec3& point) {
    if (source >= sheet.sources.size()) {
        return 0.0;
    }
    const std::span<const gfx::SheetSource> alone(&sheet.sources[source], 1);
    double share = gfx::sheet_slowing(alone, point);
    if (in_trend(sheet, source)) {
        const Vec3& about = sheet.layout.trend.about;
        share -= gfx::sheet_slowing(alone, about) + gfx::sheet_slowing_gradient(alone, about).dot(point - about);
    }
    return share;
}

SheetSection cut_sheet(const SheetPlan& plan, const State& shown, const SectionSettings& settings) {
    const gfx::SheetDescription sheet = plan.description();
    SheetSection section;

    // --- The line ----------------------------------------------------------------------------
    const std::optional<Vec3> first = position_of(shown, settings.body_a);
    const std::optional<Vec3> second = position_of(shown, settings.body_b);
    section.start = first ? foot(sheet, *first) : sheet.origin;
    section.direction = sheet.axis_u;
    double from = -0.5 * sheet.radius;
    double to = 0.5 * sheet.radius;
    section.through_a = first ? settings.body_a : -1;
    if (first && second) {
        const Vec3 line = foot(sheet, *second) - section.start;
        const double length = line.norm();
        if (length > 1.0e-9 * sheet.radius) {
            section.direction = line / length;
            from = -margin * length;
            to = (1.0 + margin) * length;
            section.through_b = settings.body_b;
        }
    }

    // --- Where to sample ---------------------------------------------------------------------
    std::vector<double>& along = section.along;
    for (std::size_t i = 0; i <= even_samples; ++i) {
        along.push_back(from + (to - from) * static_cast<double>(i) / static_cast<double>(even_samples));
    }
    for (std::size_t source = 0; source < plan.sources.size(); ++source) {
        // The sheet changes fastest where the cut passes the mass: within its radius, or
        // within its distance from the cut if that is larger.
        const Vec3 offset = foot(sheet, plan.sources[source].position) - section.start;
        const double nearest = offset.dot(section.direction);
        const double aside = (offset - nearest * section.direction).norm();
        const double height = std::abs((plan.sources[source].position - sheet.origin).dot(sheet.normal));
        const double width = std::max({plan.sources[source].radius, aside, height});
        if (nearest < from - width || nearest > to + width || !(width > 0.0)) {
            continue;
        }
        for (const double part : {0.0, 0.2, 0.4, 0.6, 0.8, 0.9}) {
            along.push_back(nearest - part * width);
            along.push_back(nearest + part * width);
        }
        for (double step = width; step < to - from; step *= growth) {
            along.push_back(nearest - step);
            along.push_back(nearest + step);
        }
        if (source < plan.bodies.size()) {
            section.marks.push_back({.body = plan.bodies[source], .along = nearest, .aside = aside});
        }
    }
    std::erase_if(along, [&](double distance) { return distance < from || distance > to; });
    std::ranges::sort(along);
    along.erase(std::ranges::unique(along).begin(), along.end());

    // --- The sheet along it ------------------------------------------------------------------
    std::optional<std::size_t> left_out;
    for (std::size_t source = 0; source < plan.bodies.size(); ++source) {
        if (settings.without >= 0 && plan.bodies[source] == static_cast<std::size_t>(settings.without)) {
            left_out = source;
            section.without = settings.without;
        }
    }
    section.level.reserve(along.size());
    section.depth.reserve(along.size());
    for (const double distance : along) {
        const Vec3 point = section.point(distance);
        const double level = gfx::sheet_level(sheet, point);
        section.level.push_back(level);
        section.depth.push_back(gfx::sheet_depth(sheet, level));
        if (left_out) {
            section.depth_without.push_back(gfx::sheet_depth(sheet, level - sheet_share(plan, *left_out, point)));
        }
    }

    // --- The bodies along it: those it runs through, and those whose wells it crosses -----------
    std::erase_if(section.marks, [&](const SectionMark& mark) {
        const bool chosen =
            static_cast<int>(mark.body) == section.through_a || static_cast<int>(mark.body) == section.through_b;
        return mark.along < from || mark.along > to || (!chosen && mark.aside > 0.02 * (to - from));
    });
    std::ranges::sort(section.marks, {}, &SectionMark::along);
    for (SectionMark& mark : section.marks) {
        mark.level = gfx::sheet_level(sheet, section.point(mark.along));
        mark.depth = gfx::sheet_depth(sheet, mark.level);
    }
    return section;
}

SectionReading read_section(const SheetPlan& plan, const SheetSection& section, double along) {
    const gfx::SheetDescription sheet = plan.description();
    const Vec3 point = section.point(along);
    SectionReading reading;
    reading.along = along;
    reading.level = gfx::sheet_level(sheet, point);
    reading.depth = gfx::sheet_depth(sheet, reading.level);
    for (std::size_t source = 0; source < plan.bodies.size(); ++source) {
        reading.shares.push_back({.body = plan.bodies[source], .share = sheet_share(plan, source, point)});
    }
    std::ranges::stable_sort(reading.shares, std::ranges::greater{},
                             [](const SectionShare& s) { return std::abs(s.share); });
    return reading;
}

double roundest_between(double low, double high) {
    if (!(high >= low)) {
        return low;
    }
    if (low <= 0.0 && high >= 0.0) {
        return 0.0; // nothing is rounder
    }
    if (high < 0.0) {
        return -roundest_between(-high, -low);
    }
    // With one significant digit if there is such a number in the range, else with two, and
    // so on. Numbers of n digits between 10^e and 10^(e+1) are the multiples of
    // 10^(e - n + 1); the range may reach across several such decades.
    const double middle = 0.5 * (low + high);
    const int first_decade = static_cast<int>(std::floor(std::log10(low)));
    const int last_decade = static_cast<int>(std::floor(std::log10(high)));
    for (int digits = 1; digits <= 15; ++digits) {
        std::optional<double> best;
        for (int decade = first_decade; decade <= last_decade; ++decade) {
            const double step = std::pow(10.0, decade - digits + 1);
            const double from = std::max(low, std::pow(10.0, decade));
            const double to = std::min(high, std::pow(10.0, decade + 1));
            // The multiples of the step from `from` to `to`, give or take the rounding of
            // the powers of ten; of those, the one nearest the middle.
            const double least = std::ceil(from / step * (1.0 - 1.0e-13));
            const double most = std::floor(to / step * (1.0 + 1.0e-13));
            if (least > most) {
                continue;
            }
            const double candidate = std::clamp(std::round(middle / step), least, most) * step;
            if (!best || std::abs(candidate - middle) < std::abs(*best - middle)) {
                best = candidate;
            }
        }
        if (best) {
            return std::clamp(*best, low, high);
        }
    }
    return middle;
}

std::vector<LevelTick> level_ticks(const SheetMapping& mapping, double deepest, std::size_t most, double per) {
    std::vector<LevelTick> ticks;
    ticks.push_back({.level = mapping.floor, .depth = 0.0});
    if (!(deepest > 0.0) || most == 0 || !(per > 0.0)) {
        return ticks;
    }
    // One near each of `most` places spread evenly over the depth, free to move a third of
    // the way towards its neighbours for the sake of a round number.
    const double room = deepest / static_cast<double>(most);
    for (std::size_t i = 1; i <= most; ++i) {
        const double place = room * static_cast<double>(i);
        const double low = mapping.slowing(place - room / 3.0) * per;
        const double high = mapping.slowing(std::min(place + room / 3.0, deepest)) * per;
        const double level = roundest_between(low, high) / per;
        ticks.push_back({.level = level, .depth = mapping.depth(level)});
    }
    return ticks;
}

} // namespace stf::view
