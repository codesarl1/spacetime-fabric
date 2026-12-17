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
#include <numeric>
#include <span>
#include <vector>

module stf.gfx;

import stf.core;

namespace stf::gfx {

std::uint32_t Color::packed() const {
    const auto byte = [](float value) {
        return static_cast<std::uint32_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
    };
    return byte(r) | (byte(g) << 8U) | (byte(b) << 16U) | (byte(a) << 24U);
}

SceneBuilder::SceneBuilder(SceneFrame& frame, const OrbitCamera& camera, std::uint32_t width, std::uint32_t height)
    : frame_(frame), camera_(camera), eye_(camera.eye()), forward_(camera.forward()) {
    frame_.width = std::max<std::uint32_t>(width, 1);
    frame_.height = std::max<std::uint32_t>(height, 1);

    Mat4 rotation = Mat4::Identity();
    rotation.block<3, 3>(0, 0) = camera.view_rotation();
    frame_.view_rotation = to_gpu(rotation);
    frame_.projection = to_gpu(camera.projection(static_cast<double>(frame_.width) / frame_.height));
    frame_.depth_rule = static_cast<float>(camera.depth_rule());
    frame_.light = {};
    frame_.spheres.clear();
    frame_.line_points.clear();
    frame_.line_strips.clear();
    frame_.sheet.enabled = false;
    frame_.lattice.enabled = false;
    frame_.sheet.patches.clear();
    frame_.shells.enabled = false;
    frame_.shells.vertices.clear();
    frame_.shells.indices.clear();
    frame_.shells.patch_count = 0;
}

std::array<float, 3> SceneBuilder::relative(const Vec3& world) const {
    const Vec3 offset = world - eye_; // in doubles: this subtraction is the point of the class
    return {static_cast<float>(offset.x()), static_cast<float>(offset.y()), static_cast<float>(offset.z())};
}

void SceneBuilder::set_light(const Vec3& world_position) {
    const std::array<float, 3> position = relative(world_position);
    frame_.light = {position[0], position[1], position[2], 1.0F};
}

double SceneBuilder::add_sphere(const Vec3& center, double radius, Color color, bool emissive,
                                double min_pixel_radius) {
    double drawn_radius = radius;
    if (min_pixel_radius > 0.0) {
        // Size on screen goes with the distance along the viewing direction, not with the
        // straight-line distance: a perspective picture magnifies towards its edges. (An
        // orthographic one has the same scale everywhere, behind the eye too.)
        const double range = (center - eye_).dot(forward_);
        if (range > 0.0 || camera_.orthographic) {
            drawn_radius = std::max(radius, min_pixel_radius * camera_.metres_per_pixel(range, frame_.height));
        }
    }
    frame_.spheres.push_back({.center = relative(center),
                              .radius = static_cast<float>(drawn_radius),
                              .color = {color.r, color.g, color.b, color.a},
                              .emissive = emissive ? 1.0F : 0.0F,
                              .unused = {}});
    return drawn_radius;
}

void SceneBuilder::add_polyline(ConstVec3ArrayView points, std::size_t count, const Vec3& offset, Color color,
                                float oldest_alpha, bool on_sheet) {
    add_polyline(points, count, offset, std::span<const Color>(&color, 1), oldest_alpha, on_sheet);
}

void SceneBuilder::add_polyline(ConstVec3ArrayView points, std::size_t count, const Vec3& offset,
                                std::span<const Color> colors, float oldest_alpha, bool on_sheet) {
    count = std::min(count, points.size());
    if (colors.empty()) {
        return;
    }
    const bool one_color = colors.size() == 1; // (the form with one colour for the whole line)
    if (!one_color) {
        count = std::min(count, colors.size());
    }
    if (count < 2) {
        return;
    }
    frame_.line_strips.push_back({.first = static_cast<std::uint32_t>(frame_.line_points.size()),
                                  .count = static_cast<std::uint32_t>(count),
                                  .on_sheet = on_sheet});
    const Vec3 shift = offset - eye_;
    for (std::size_t i = 0; i < count; ++i) {
        const float age = static_cast<float>(i) / static_cast<float>(count - 1); // 0 oldest, 1 newest
        const Color& color = colors[one_color ? 0 : i];
        const float alpha = color.a * (oldest_alpha + (1.0F - oldest_alpha) * age);
        frame_.line_points.push_back(
            {.position = {static_cast<float>(points.x[i] + shift.x()), static_cast<float>(points.y[i] + shift.y()),
                          static_cast<float>(points.z[i] + shift.z())},
             .color = color.with_alpha(alpha).packed()});
    }
}

void SceneBuilder::set_sheet(const SheetDescription& sheet) {
    SheetFrame& out = frame_.sheet;
    out = SheetFrame{};
    out.enabled = true;
    out.origin = relative(sheet.origin);
    const auto as_floats = [](const Vec3& v) {
        return std::array<float, 3>{static_cast<float>(v.x()), static_cast<float>(v.y()), static_cast<float>(v.z())};
    };
    out.normal = as_floats(sheet.normal);
    out.axis_u = as_floats(sheet.axis_u);
    out.axis_v = as_floats(sheet.axis_v);
    out.radius = static_cast<float>(sheet.radius);
    out.depth_scale = static_cast<float>(sheet.depth_scale);
    out.deepest = static_cast<float>(std::max(sheet.deepest, 1.0e-30));
    out.tilt = {static_cast<float>(sheet.trend.gradient.dot(sheet.axis_u) / sheet.reference),
                static_cast<float>(sheet.trend.gradient.dot(sheet.axis_v) / sheet.reference)};
    out.logarithmic = sheet.logarithmic;
    out.flatten = sheet.flatten;
    out.grid_spacing = static_cast<float>(sheet.grid_spacing);
    out.grid_minor_strength = static_cast<float>(std::clamp(sheet.grid_minor_strength, 0.0, 1.0));
    // The lines repeat every hundred spacings: the nearest such place serves, and is a small
    // number whatever the anchor is.
    const double repeat = 100.0 * sheet.grid_spacing;
    for (std::size_t axis = 0; axis < 2; ++axis) {
        out.grid_anchor[axis] =
            repeat > 0.0 ? static_cast<float>(std::remainder(sheet.grid_anchor[axis], repeat)) : 0.0F;
    }
    out.grid_main_strength = static_cast<float>(std::clamp(sheet.grid_main_strength, 0.0, 1.0));
    out.grid_strength = static_cast<float>(std::clamp(sheet.grid_strength, 0.0, 1.0));
    out.opacity = static_cast<float>(std::clamp(sheet.opacity, 0.0, 1.0));
    out.flat_grid_strength = static_cast<float>(std::clamp(sheet.flat_grid_strength, 0.0, 1.0));
    out.flat_grid_onset = static_cast<float>(std::max(sheet.flat_grid_onset, 0.0));
    out.shading = sheet.shading;
    out.rings = std::max<std::uint32_t>(sheet.rings, 2);
    out.sectors = std::max<std::uint32_t>(sheet.sectors, 3);

    // The finest detail drawn; also the size given to masses that have none.
    const double base_inner = std::clamp(sheet.finest_detail, 1.0e-6 * sheet.radius, 0.1 * sheet.radius);

    // The sources, heaviest first if there are too many, in the plane's own axes relative to
    // the origin: along u, along v, height above the plane.
    std::vector<std::size_t> order(sheet.sources.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    if (order.size() > max_sheet_sources) {
        std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
            return sheet.sources[a].gm_over_c2 > sheet.sources[b].gm_over_c2;
        });
        order.resize(max_sheet_sources);
        std::ranges::sort(order);
    }
    struct InPlane {
        double u, v, height, gm, radius;
    };
    std::vector<InPlane> sources;
    std::vector<SheetSource> used;
    for (const std::size_t index : order) {
        SheetSource source = sheet.sources[index];
        if (!(source.radius > 0.0)) {
            source.radius = base_inner;
        }
        const Vec3 offset = source.position - sheet.origin;
        sources.push_back({offset.dot(sheet.axis_u), offset.dot(sheet.axis_v), offset.dot(sheet.normal),
                           source.gm_over_c2, source.radius});
        used.push_back(source);
        out.source_radii[sources.size() - 1] = static_cast<float>(source.radius);
        out.drawn_radii[sources.size() - 1] = static_cast<float>(std::max(source.radius, source.drawn_radius));
    }
    out.source_count = static_cast<std::uint32_t>(sources.size());

    // A patch around the point (u, v) of the plane. It starts from what the sheet graphs at
    // its centre, worked out here in double precision; the renderer adds the difference from
    // there to each vertex, which single precision holds well however far away the masses are.
    const auto make_patch = [&](double u, double v, double inner, double outer, std::int32_t owner) {
        SheetPatch patch;
        patch.center = {static_cast<float>(u), static_cast<float>(v)};
        patch.inner_radius = static_cast<float>(inner);
        patch.outer_radius = static_cast<float>(outer);
        patch.owner = owner;
        const Vec3 centre = sheet.origin + u * sheet.axis_u + v * sheet.axis_v;
        double baseline = sheet_slowing(used, centre) - sheet.trend.at(centre) - sheet.floor;
        for (std::size_t i = 0; i < sources.size(); ++i) {
            const double du = sources[i].u - u;
            const double dv = sources[i].v - v;
            const double height = sources[i].height;
            patch.sources[i] = {static_cast<float>(du), static_cast<float>(dv), static_cast<float>(height),
                                static_cast<float>(sources[i].gm / sheet.reference)};
            const double from_centre2 = du * du + dv * dv + height * height;
            patch.edges[i] = static_cast<float>(from_centre2 - sources[i].radius * sources[i].radius);
            if (sheet_takes_whole(patch.edges[i], out.source_radii[i], patch.outer_radius)) {
                // Its part at the centre comes off: the renderer adds the whole of it.
                const double radius = sources[i].radius;
                baseline -= sources[i].gm * (3.0 * radius * radius - from_centre2) / (2.0 * radius * radius) / radius;
            }
        }
        patch.baseline = static_cast<float>(baseline / sheet.reference);
        return patch;
    };

    // The base patch: the whole sheet, rings from the finest detail at the centre outwards.
    out.patches.push_back(make_patch(0.0, 0.0, base_inner, sheet.radius, -1));

    // A finer patch around each body that is not at the centre. The cells of a patch are a
    // few hundredths of the distance from its centre in size, too coarse for the well of a
    // body out there. The body's patch reaches three tenths of the way to the nearest place
    // that is already fine: the centre of the sheet or a heavier body. From that far away its
    // well is smooth on the scale of the cells around it.
    //
    // A sheet drawn flat, as a map, has no wells to refine: it is one plane, and one patch
    // draws it. (Two patches in one plane would both be drawn where they overlap, and show
    // as a ring.)
    for (std::size_t i = 0; i < sources.size() && !sheet.flat; ++i) {
        double nearest = std::hypot(sources[i].u, sources[i].v);
        for (std::size_t j = 0; j < sources.size(); ++j) {
            const bool heavier = sources[j].gm > sources[i].gm || (sources[j].gm == sources[i].gm && j < i);
            if (heavier) {
                nearest = std::min(nearest, std::hypot(sources[i].u - sources[j].u, sources[i].v - sources[j].v));
            }
        }
        const double patch_radius = std::min(0.3 * nearest, 0.5 * sheet.radius);
        const bool reaches_sheet = std::hypot(sources[i].u, sources[i].v) - patch_radius < sheet.radius;
        const bool worth_it = patch_radius > 8.0 * base_inner; // more than a few pixels across
        if (!reaches_sheet || !worth_it) {
            continue;
        }
        // Rings start well inside the body, where the well is rounded off, if that is visible.
        const double inner = std::max(base_inner, std::min(0.03 * sources[i].radius, 1.0e-3 * patch_radius));
        out.patches.push_back(
            make_patch(sources[i].u, sources[i].v, inner, patch_radius, static_cast<std::int32_t>(i)));
    }
}

} // namespace stf::gfx
