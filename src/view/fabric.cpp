// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.spacetime;

namespace stf::view {

namespace {

bool is_body(int index, std::size_t count) {
    return index >= 0 && static_cast<std::size_t>(index) < count;
}

// The part of `direction` at right angles to the unit vector `normal`, as a unit vector; or
// nothing if there is hardly any.
// How strongly the lines of the flat grid are drawn beside those of the sheet: to be seen,
// and not to be taken for the sheet.
constexpr double flat_grid_strength = 0.4;

std::optional<Vec3> across(const Vec3& direction, const Vec3& normal) {
    const Vec3 rest = direction - direction.dot(normal) * normal;
    const double length = rest.norm();
    if (length < 1.0e-6) {
        return std::nullopt;
    }
    return Vec3(rest / length);
}

} // namespace

double FabricLegend::exaggeration(double slowing) const {
    const double per_slowing = mapping.depth_scale / mapping.reference; // depth per unit of slowing, at the floor
    const double above_floor = std::max(0.0, (slowing - mapping.floor) / mapping.reference);
    const double rate = mapping.transform == DepthTransform::linear ? per_slowing : per_slowing / (1.0 + above_floor);
    return rate / view_size;
}

gfx::SheetDescription SheetPlan::description() const {
    gfx::SheetDescription result = layout;
    result.sources = sources;
    return result;
}

SheetAxes sheet_axes(const FabricSettings& settings, const State& shown) {
    SheetAxes axes;
    const bool through_bodies =
        settings.plane == SheetPlane::two_bodies || settings.plane == SheetPlane::across_two_bodies;
    if (!through_bodies || !is_body(settings.plane_body_a, shown.size()) ||
        !is_body(settings.plane_body_b, shown.size())) {
        return axes;
    }
    const Vec3 first = shown.position[static_cast<std::size_t>(settings.plane_body_a)];
    const Vec3 line = shown.position[static_cast<std::size_t>(settings.plane_body_b)] - first;
    if (!(line.norm() > 0.0)) {
        return axes;
    }
    const Vec3 along = line.normalized();
    axes.through = first;
    if (settings.plane == SheetPlane::two_bodies) {
        // The plane contains the line through the two; of all such planes, the one whose
        // normal is closest to the ecliptic's. (If one body is straight above the other,
        // any plane through them is as good; take the one facing x.) Its first axis is as
        // near the x axis as it can be: for bodies near the ecliptic, the ecliptic's own axes
        // almost.
        axes.normal = across(Vec3::UnitZ(), along).or_else([&] { return across(Vec3::UnitX(), along); }).value();
        axes.axis_u =
            across(Vec3::UnitX(), axes.normal).or_else([&] { return across(Vec3::UnitY(), axes.normal); }).value();
    } else {
        // The plane is square to the line: the second body is straight above the first. Its
        // first axis is as near the pole of the ecliptic as it can be, which for bodies near
        // the ecliptic stays put while the line between them turns.
        axes.normal = along;
        axes.axis_u = across(Vec3::UnitZ(), along).or_else([&] { return across(Vec3::UnitX(), along); }).value();
    }
    axes.axis_v = axes.normal.cross(axes.axis_u);
    return axes;
}

Mat3 view_ground(const ViewSettings& settings, const State& shown) {
    Mat3 ground = Mat3::Identity();
    if (settings.fabric.form == FabricForm::sheet || settings.fabric.form == FabricForm::shells) {
        const SheetAxes axes = sheet_axes(settings.fabric, shown);
        ground.col(0) = axes.axis_u;
        ground.col(1) = axes.axis_v;
        ground.col(2) = axes.normal;
    }
    return ground;
}

SheetPlan plan_sheet(const ViewSettings& view, std::span<const BodyInfo> bodies, std::span<const double> gm,
                     const State& shown, const gfx::OrbitCamera& camera, std::uint32_t viewport_height,
                     const std::optional<SlowingRange>& held) {
    const FabricSettings& settings = view.fabric;
    const int focus_body = view.focus_body;
    SheetPlan plan;
    gfx::SheetDescription& sheet = plan.layout;
    const std::size_t count = std::min({bodies.size(), gm.size(), shown.size()});

    // --- The plane -----------------------------------------------------------------------------
    const SheetAxes axes = sheet_axes(settings, shown);
    const Vec3 normal = axes.normal;
    const Vec3 through = axes.through.value_or(camera.focus);
    sheet.normal = normal;
    sheet.origin = camera.focus - (camera.focus - through).dot(normal) * normal;
    sheet.axis_u = axes.axis_u;
    sheet.axis_v = axes.axis_v;

    // --- Size and level of detail: from what the camera can see -----------------------------------
    const double distance = std::max(camera.distance, 1.0e-3);
    sheet.radius = std::max(settings.extent, 0.1) * distance;
    sheet.finest_detail = 0.5 * camera.metres_per_pixel(distance, std::max<std::uint32_t>(viewport_height, 1));
    constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 3> meshes = {{{64, 96}, {128, 160}, {256, 320}}};
    const auto [rings, sectors] = meshes[static_cast<std::size_t>(std::clamp(settings.detail, 0, 2))];
    sheet.rings = rings;
    sheet.sectors = sectors;

    // Grid lines a power of ten apart: between a hundredth and a tenth of the camera's
    // distance. Every tenth line is a main one, every hundredth is drawn at full strength.
    // Zooming out, each kind fades towards the strength of the kind below it, which it
    // becomes when the spacing steps up: lines never jump, and coarser ones always stand out.
    const double exponent = std::log10(0.1 * distance);
    const double whole = std::floor(exponent);
    const double crowding = exponent - whole; // 0 just after a step, 1 just before the next
    sheet.grid_spacing = std::pow(10.0, whole);
    // The grid belongs to the body the camera follows: lines cross at its foot, and stay
    // there when the view is panned.
    sheet.grid_anchor = {-view.focus_offset.dot(sheet.axis_u), -view.focus_offset.dot(sheet.axis_v)};
    sheet.grid_minor_strength = 0.5 * (1.0 - crowding);
    sheet.grid_main_strength = 1.0 - 0.5 * crowding;
    sheet.grid_strength = settings.show_grid ? 1.0 : 0.0;
    sheet.opacity = std::clamp(settings.opacity, 0.0, 1.0);
    // The flat grid to compare the sheet with: faint, and at full strength where the sheet is
    // six pixels or more below it (the finest detail is half a pixel at the camera's distance).
    sheet.flat_grid_strength = settings.show_flat_grid ? flat_grid_strength : 0.0;
    sheet.flat_grid_onset = 12.0 * sheet.finest_detail;

    // --- The masses ----------------------------------------------------------------------------
    sheet.flatten = settings.flatten;
    const auto on_sheet = [&](Vec3 position) {
        if (settings.flatten) {
            position -= (position - sheet.origin).dot(normal) * normal;
        }
        return position;
    };
    std::vector<gfx::SheetSource> others; // all but the body the camera follows
    for (std::size_t i = 0; i < count; ++i) {
        if (!(gm[i] > 0.0)) {
            continue; // a test particle slows no clocks
        }
        // A body without a size is given the finest detail drawn: its well has to end somewhere.
        const double radius = bodies[i].radius > 0.0 ? bodies[i].radius : sheet.finest_detail;
        // The size it is drawn with: enlarged, or a dot (twice the finest detail is a pixel).
        const double drawn = std::max(radius * view.body_scale, view.min_body_pixels * 2.0 * sheet.finest_detail);
        plan.sources.push_back({.position = on_sheet(shown.position[i]),
                                .gm_over_c2 = gm[i] / constants::c2,
                                .radius = radius,
                                .drawn_radius = drawn,
                                .ends_at_horizon = bodies[i].kind == BodyKind::black_hole && bodies[i].radius > 0.0});
        plan.bodies.push_back(i);
        if (static_cast<int>(i) != focus_body) {
            others.push_back(plan.sources.back());
        }
    }

    // --- Whose view of the field ---------------------------------------------------------------
    // Falling freely with the body the camera follows, the other bodies' field loses its value
    // and its slope at that body; see FieldFrame::local.
    int local_to = -1;
    if (settings.frame == FieldFrame::local && is_body(focus_body, count)) {
        const Vec3 about = on_sheet(shown.position[static_cast<std::size_t>(focus_body)]);
        sheet.trend = {.about = about,
                       .value = gfx::sheet_slowing(others, about),
                       .gradient = gfx::sheet_slowing_gradient(others, about)};
        local_to = focus_body;
    }

    // --- The scale: from the range of clock slowing on the sheet --------------------------------
    const auto within = [](double r, double radius) { // 1/r, or what continues it inside a uniform sphere
        return r >= radius ? 1.0 / r : (3.0 * radius * radius - r * r) / (2.0 * radius * radius) / radius;
    };
    const auto is_hole = [&](std::size_t source) { return bodies[plan.bodies[source]].kind == BodyKind::black_hole; };
    // What the scale is fitted to is the level things are placed at: the sheet's own, but under
    // a body its well as it would be if the body had the size it is drawn with
    // (SheetSource::drawn_radius). A body too small to see is drawn as a dot, and the bottom of
    // its well is narrower than the dot: with a neutron star and its companion both in view, a
    // hundred-thousandth of a pixel. Fitted to that, the whole depth of the sheet would go to
    // a place that cannot be seen, and the part of the well that can be would be left flat.
    // The well of a black hole ends at its horizon: clocks stand still there, and there is
    // nothing below it to graph.
    const auto level_at = [&](double u, double v, bool as_drawn) {
        const Vec3 point = sheet.origin + u * sheet.axis_u + v * sheet.axis_v;
        double level = -sheet.trend.at(point);
        for (std::size_t k = 0; k < plan.sources.size(); ++k) {
            const gfx::SheetSource& source = plan.sources[k];
            const double size = as_drawn ? std::max(source.radius, source.drawn_radius) : source.radius;
            const double part = within((point - source.position).norm(), size);
            level += source.gm_over_c2 * (is_hole(k) ? std::min(part, 1.0 / source.radius) : part);
        }
        return level;
    };
    const auto placed_at = [&](double u, double v) { return level_at(u, v, true); };
    // The shallowest place is usually on the edge and the deepest under a body, but not
    // always (the middle of a ring of bodies is a hollow's opposite): look around.
    double lowest = placed_at(0.0, 0.0);
    double highest = lowest;
    for (int ring = 1; ring <= 8; ++ring) {
        const double radius = sheet.radius * ring / 8.0;
        const int points = ring == 8 ? 64 : 32;
        for (int k = 0; k < points; ++k) {
            const double angle = 6.283185307179586 * k / points;
            const double level = placed_at(radius * std::cos(angle), radius * std::sin(angle));
            lowest = std::min(lowest, level);
            highest = std::max(highest, level);
        }
    }
    // What the legend states is the bottom itself: the centre of a body, or the horizon of a
    // black hole.
    double bottom = highest;
    bool at_horizon = false;
    for (std::size_t k = 0; k < plan.sources.size(); ++k) {
        const gfx::SheetSource& source = plan.sources[k];
        const Vec3 offset = source.position - sheet.origin;
        const double u = offset.dot(sheet.axis_u);
        const double v = offset.dot(sheet.axis_v);
        if (!(std::hypot(u, v) < sheet.radius)) {
            continue;
        }
        highest = std::max(highest, placed_at(u, v));
        const Vec3 foot = sheet.origin + u * sheet.axis_u + v * sheet.axis_v;
        const double above = (source.position - foot).norm(); // the body, over its foot on the sheet
        const double lowest_there_is = level_at(u, v, false);
        if (lowest_there_is >= bottom) {
            bottom = lowest_there_is;
            at_horizon = is_hole(k) && above < source.radius;
        }
    }
    bottom = std::max(bottom, highest);
    plan.fitted = {.lowest = lowest, .highest = highest};

    const SlowingRange range = held.value_or(plan.fitted);
    const double max_depth = std::max(settings.depth, 0.0) * distance;
    const SheetMapping mapping =
        fit_sheet_mapping(settings.transform, range.lowest, range.highest, std::max(max_depth, 1.0e-12 * distance),
                          std::max(settings.dynamic_range, 1.0));
    sheet.logarithmic = mapping.transform == DepthTransform::logarithmic;
    sheet.floor = mapping.floor;
    sheet.reference = mapping.reference;
    sheet.depth_scale = mapping.depth_scale;
    sheet.deepest = std::max(mapping.depth(highest), 1.0e-12 * distance);
    sheet.flat = !(max_depth > 0.0); // asked for without depth: a map

    plan.legend = {.shown = true,
                   .mapping = mapping,
                   .deepest_slowing = bottom,
                   .deepest = mapping.depth(highest),
                   .at_horizon = at_horizon,
                   .bottom_out_of_sight = bottom > highest * (1.0 + 1.0e-9),
                   .view_size = distance,
                   .grid_spacing = sheet.grid_spacing,
                   .sheet_radius = sheet.radius,
                   .flat_grid = settings.show_flat_grid,
                   .normal = normal,
                   .local_to = local_to};
    return plan;
}

} // namespace stf::view
