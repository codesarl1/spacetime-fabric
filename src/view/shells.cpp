// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <limits>
#include <numbers>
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

bool body_exists(int index, std::size_t count) {
    return index >= 0 && static_cast<std::size_t>(index) < count;
}

// The most balls around bodies in which the shells are looked for again: with the whole
// view, as many as a renderer draws.
constexpr std::size_t most_body_regions = gfx::max_shell_patches - 1;

// A grid from `inner` out to a cell and a half beyond `ball`, with cells as long as they
// are wide.
ShellGrid grid_around(const Vec3& center, const Vec3& axis, double inner, double ball, std::uint32_t parallels) {
    constexpr std::uint32_t most_layers = 200;
    ShellGrid grid;
    grid.center = center;
    grid.axis = axis;
    grid.to_center = true;
    grid.parallels = parallels;
    grid.meridians = 2 * parallels;
    const double step = std::numbers::pi / parallels; // of the radius' logarithm, from sphere to sphere
    grid.outer_radius = ball * std::exp(1.5 * step);
    const double layers = std::ceil(std::log(grid.outer_radius / inner) / step);
    grid.layers = static_cast<std::uint32_t>(std::clamp(layers, 4.0, static_cast<double>(most_layers)));
    grid.inner_radius = grid.outer_radius * std::exp(-step * grid.layers);
    return grid;
}

} // namespace

std::array<float, 3> shell_color(std::size_t index, std::size_t count) {
    constexpr std::array<std::array<float, 3>, 3> stops = {
        {{0.30F, 0.52F, 1.00F}, {0.42F, 0.92F, 0.80F}, {1.00F, 0.86F, 0.58F}}};
    const float along =
        count > 1 ? static_cast<float>(std::min(index, count - 1)) / static_cast<float>(count - 1) : 0.5F;
    const float scaled = along * 2.0F;
    const std::size_t first = scaled < 1.0F ? 0 : 1;
    const float share = scaled - static_cast<float>(first);
    std::array<float, 3> color{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        color[channel] = stops[first][channel] + share * (stops[first + 1][channel] - stops[first][channel]);
    }
    return color;
}

SlowingField ShellPlan::field() const {
    return {.sources = {.gm = gm, .position = positions.view(), .velocity = {}, .radius = radii}, .trend = trend};
}

gfx::ShellDescription ShellPlan::description() const {
    gfx::ShellDescription result = layout;
    result.patches = patches;
    return result;
}

ShellPlan plan_shells(const ViewSettings& view, std::span<const BodyInfo> bodies, std::span<const double> gm,
                      const State& shown, const gfx::OrbitCamera& camera, std::uint32_t viewport_height) {
    const FabricSettings& settings = view.fabric;
    ShellPlan plan;
    const std::size_t count = std::min({bodies.size(), gm.size(), shown.size()});

    // --- Size and level of detail: from what the camera can see ---------------------------------
    const double distance = std::max(camera.distance, 1.0e-3);
    const double pixel = camera.metres_per_pixel(distance, std::max<std::uint32_t>(viewport_height, 1));
    const double radius = std::clamp(settings.shell_extent, 0.1, 10.0) * distance;
    const Vec3 center = camera.focus;
    const SheetAxes axes = sheet_axes(settings, shown);
    constexpr std::array<std::uint32_t, 3> cells = {16, 24, 40}; // from pole to pole
    const std::uint32_t parallels = cells[static_cast<std::size_t>(std::clamp(settings.detail, 0, 2))];

    // --- The masses ----------------------------------------------------------------------------
    for (std::size_t i = 0; i < count; ++i) {
        if (!(gm[i] > 0.0)) {
            continue; // a test particle slows no clocks
        }
        plan.gm.push_back(gm[i]);
        plan.positions.push_back(shown.position[i]);
        // A body without a size is given that of a pixel: its well has to end somewhere.
        plan.radii.push_back(bodies[i].radius > 0.0 ? bodies[i].radius : pixel);
        plan.bodies.push_back(i);
    }

    // --- Whose view of the field ---------------------------------------------------------------
    // Falling freely with the body the camera follows, the other bodies' field loses its value
    // and its slope at that body; see FieldFrame::local.
    int local_to = -1;
    if (settings.frame == FieldFrame::local && body_exists(view.focus_body, count)) {
        const auto followed = static_cast<std::size_t>(view.focus_body);
        std::vector<double> other_gm;
        Vec3Array other_positions;
        std::vector<double> other_radii;
        for (std::size_t k = 0; k < plan.bodies.size(); ++k) {
            if (plan.bodies[k] != followed) {
                other_gm.push_back(plan.gm[k]);
                other_positions.push_back(plan.positions[k]);
                other_radii.push_back(plan.radii[k]);
            }
        }
        const SlowingField others = {.sources = {.gm = other_gm,
                                                 .position = std::as_const(other_positions).view(),
                                                 .velocity = {},
                                                 .radius = other_radii},
                                     .trend = {}};
        const Vec3 about = shown.position[followed];
        plan.trend = {.about = about, .value = others.at(about), .gradient = others.gradient(about)};
        local_to = view.focus_body;
    }
    const SlowingField field = plan.field();

    // --- The shells: round values between what is found at the edge and at the bodies ------------
    // The least of the field a little inside the edge of the ball, where a shell is still
    // drawn whole.
    double lowest = std::numeric_limits<double>::infinity();
    double most_at_the_edge = -std::numeric_limits<double>::infinity();
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                if (x == 0 && y == 0 && z == 0) {
                    continue;
                }
                const Vec3 direction = Vec3(x, y, z).normalized();
                const double there = field.at(center + gfx::shell_core * radius * direction);
                lowest = std::min(lowest, there);
                most_at_the_edge = std::max(most_at_the_edge, there);
            }
        }
    }
    // The most: just outside each body in the ball as it is drawn. A shell inside what the
    // body is drawn as, a dot perhaps, could not be seen.
    double highest = lowest;
    for (std::size_t k = 0; k < plan.bodies.size(); ++k) {
        const Vec3 offset = plan.positions[k] - center;
        if (!(offset.norm() < radius)) {
            continue;
        }
        const double drawn = std::max(plan.radii[k] * view.body_scale, view.min_body_pixels * pixel);
        const Vec3 outwards = offset.norm() > 0.0 ? Vec3(offset.normalized()) : axes.normal;
        highest = std::max(highest, field.at(plan.positions[k] + 1.5 * drawn * outwards));
    }
    // Falling with a body, what is left of the others' field is their tide: far from the
    // body it rises in some directions and falls below nothing in others, and the surfaces
    // of the amounts found out there are open sheets, which crowd along the cone on which
    // the tide is nothing. The shells drawn are those that close around the bodies in view:
    // of more than is found anywhere at the edge. The tide shows in their shape.
    if (local_to >= 0) {
        lowest = std::max(lowest, most_at_the_edge);
    }
    const auto most = static_cast<std::size_t>(std::clamp(settings.shell_count, 1, 12));
    plan.levels = round_levels(lowest, highest, most);

    // --- Where they are looked for -------------------------------------------------------------
    // The whole view: a ball around the camera's focus, with cells from half a pixel in size
    // at the centre.
    plan.regions.push_back({.body = -1,
                            .radius = radius,
                            .grid = grid_around(center, axes.normal, 0.5 * pixel, radius, parallels),
                            .surfaces = {},
                            .parts = {}});

    // A finer grid around each body that is not at the centre: the cells of a grid are a
    // tenth or so of their distance from its centre in size, too coarse for the shells of a
    // body out there. The body's ball reaches three tenths of the way to the nearest place
    // that is already fine: the centre of the view or a heavier body. From that far away its
    // shells are smooth on the scale of the cells around them. (As with the sheet's patches.)
    std::vector<ShellPlan::Region> around_bodies;
    for (std::size_t k = 0; k < plan.bodies.size(); ++k) {
        const double from_center = (plan.positions[k] - center).norm();
        double nearest = from_center;
        for (std::size_t j = 0; j < plan.bodies.size(); ++j) {
            const bool heavier = plan.gm[j] > plan.gm[k] || (plan.gm[j] == plan.gm[k] && j < k);
            if (heavier) {
                nearest = std::min(nearest, (plan.positions[k] - plan.positions[j]).norm());
            }
        }
        const double ball = 0.3 * nearest; // so never half as large as the whole view's, if it reaches into it
        const bool reaches_view = from_center - ball < radius;
        const bool worth_it = ball > 12.0 * pixel; // more than a few pixels across
        if (!reaches_view || !worth_it) {
            continue;
        }
        // Cells from a quarter of the body's size at the centre, or from half a pixel.
        const double inner = std::max(0.25 * plan.radii[k], 0.5 * pixel);
        around_bodies.push_back({.body = static_cast<int>(plan.bodies[k]),
                                 .radius = ball,
                                 .grid = grid_around(plan.positions[k], axes.normal, inner, ball, parallels),
                                 .surfaces = {},
                                 .parts = {}});
    }
    if (around_bodies.size() > most_body_regions) {
        // The largest, in the order of the bodies.
        std::vector<double> sizes;
        for (const ShellPlan::Region& region : around_bodies) {
            sizes.push_back(region.radius);
        }
        std::ranges::sort(sizes, std::greater{});
        const double least = sizes[most_body_regions - 1];
        std::size_t kept = 0;
        std::erase_if(around_bodies, [&](const ShellPlan::Region& region) {
            const bool keep = region.radius >= least && kept < most_body_regions;
            kept += keep ? 1 : 0;
            return !keep;
        });
    }
    for (ShellPlan::Region& region : around_bodies) {
        plan.regions.push_back(std::move(region));
    }

    // --- The shells themselves -------------------------------------------------------------------
    // Each region is looked through on its own, and they share nothing but what they read:
    // all but the first are given a thread each, and the first is done here meanwhile. What
    // is found does not depend on it. (They are worked out anew for every picture while the
    // bodies move: with ten regions, as in the solar system, this is what keeps that to a
    // few milliseconds.)
    {
        std::vector<std::future<LevelSurfaces>> others;
        others.reserve(plan.regions.size() - 1);
        for (std::size_t r = 1; r < plan.regions.size(); ++r) {
            others.push_back(std::async(std::launch::async, [&field, &plan, r] {
                return level_surfaces(field, plan.regions[r].grid, plan.levels);
            }));
        }
        plan.regions.front().surfaces = level_surfaces(field, plan.regions.front().grid, plan.levels);
        for (std::size_t r = 1; r < plan.regions.size(); ++r) {
            plan.regions[r].surfaces = others[r - 1].get();
        }
    }
    for (ShellPlan::Region& region : plan.regions) {
        for (std::size_t level = 0; level < plan.levels.size(); ++level) {
            const LevelSurfaces::Surface& surface = region.surfaces.surfaces[level];
            if (surface.vertex_count > 0) {
                region.parts.push_back({.first_vertex = surface.first_vertex,
                                        .vertex_count = surface.vertex_count,
                                        .color = shell_color(level, plan.levels.size())});
            }
        }
    }
    for (const ShellPlan::Region& region : plan.regions) {
        plan.patches.push_back({.center = region.grid.center,
                                .radius = region.radius,
                                .positions = region.surfaces.positions,
                                .normals = region.surfaces.normals,
                                .triangles = region.surfaces.triangles,
                                .parts = region.parts});
    }

    plan.layout.opacity = std::clamp(settings.shell_opacity, 0.0, 1.0);
    // The plane is the sheet's: through the camera's focus, or through the body the settings name.
    const Vec3 through = axes.through.value_or(camera.focus);
    plan.layout.plane_origin = camera.focus - (camera.focus - through).dot(axes.normal) * axes.normal;
    plan.layout.plane_normal = axes.normal;
    plan.layout.cut = settings.shell_cut;
    plan.layout.plane_line = 1.0;

    plan.legend.shown = true;
    for (std::size_t level = 0; level < plan.levels.size(); ++level) {
        plan.legend.shells.push_back({.slowing = plan.levels[level], .color = shell_color(level, plan.levels.size())});
    }
    plan.legend.local_to = local_to;
    plan.legend.radius = radius;
    plan.legend.cut = settings.shell_cut;
    plan.legend.normal = axes.normal;
    return plan;
}

} // namespace stf::view
