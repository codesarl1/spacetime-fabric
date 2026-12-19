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
#include <cstdint>
#include <span>
#include <vector>

module stf.gfx;

import stf.core;

namespace stf::gfx {

double sheet_slowing(std::span<const SheetSource> sources, const Vec3& point) {
    double slowing = 0.0;
    for (const SheetSource& source : sources) {
        const double r = (point - source.position).norm();
        const double radius = source.radius;
        if (r >= radius) {
            if (r > 0.0) {
                slowing += source.gm_over_c2 / r;
            }
        } else if (source.ends_at_horizon) {
            slowing += source.gm_over_c2 / radius;
        } else {
            slowing += source.gm_over_c2 * (3.0 * radius * radius - r * r) / (2.0 * radius * radius * radius);
        }
    }
    return slowing;
}

Vec3 sheet_slowing_gradient(std::span<const SheetSource> sources, const Vec3& point) {
    Vec3 gradient = Vec3::Zero();
    for (const SheetSource& source : sources) {
        const Vec3 offset = point - source.position;
        const double r = offset.norm();
        const double radius = source.radius;
        if (r >= radius) {
            if (r > 0.0) {
                gradient -= source.gm_over_c2 / (r * r * r) * offset;
            }
        } else if (!source.ends_at_horizon) {
            gradient -= source.gm_over_c2 / (radius * radius * radius) * offset;
        }
    }
    return gradient;
}

double sheet_level(const SheetDescription& sheet, const Vec3& point) {
    return sheet_slowing(sheet.sources, point) - sheet.trend.at(point);
}

double sheet_depth(const SheetDescription& sheet, double level) {
    const double x = std::max(0.0, (level - sheet.floor) / sheet.reference);
    return sheet.depth_scale * (sheet.logarithmic ? std::log1p(x) : x);
}

namespace {

// GM / (c^2 r) for a unit of GM / c^2, or its continuation inside a uniform sphere.
double shape(double r, double radius) {
    return r >= radius ? 1.0 / r : (3.0 * radius * radius - r * r) / (2.0 * radius * radius * radius);
}

} // namespace

double sheet_placement_level(const SheetDescription& sheet, const Vec3& point) {
    double level = sheet_level(sheet, point);
    for (const SheetSource& source : sheet.sources) {
        const double r = (point - source.position).norm();
        if (source.drawn_radius > source.radius && r < source.drawn_radius) {
            level += source.gm_over_c2 * (shape(r, source.drawn_radius) - shape(r, std::max(source.radius, 1.0e-300)));
        }
    }
    return level;
}

Vec3 embed_in_sheet(const SheetDescription& sheet, const Vec3& point) {
    const double height = (point - sheet.origin).dot(sheet.normal);
    const Vec3 foot = point - height * sheet.normal;
    const double depth = sheet_depth(sheet, sheet_placement_level(sheet, foot));
    return (sheet.flatten ? foot : point) - depth * sheet.normal;
}

std::vector<std::uint32_t> polar_grid_indices(std::uint32_t rings, std::uint32_t sectors) {
    std::vector<std::uint32_t> indices;
    if (rings == 0 || sectors < 3) {
        return indices;
    }
    indices.reserve(std::size_t{6} * (rings - 1) * sectors + std::size_t{3} * sectors);
    const std::uint32_t centre = rings * sectors;
    for (std::uint32_t sector = 0; sector < sectors; ++sector) {
        const std::uint32_t next = (sector + 1) % sectors;
        indices.insert(indices.end(), {centre, sector, next}); // the fan that closes the middle
        for (std::uint32_t ring = 0; ring + 1 < rings; ++ring) {
            const std::uint32_t a = ring * sectors + sector;
            const std::uint32_t b = ring * sectors + next;
            const std::uint32_t c = (ring + 1) * sectors + next;
            const std::uint32_t d = (ring + 1) * sectors + sector;
            indices.insert(indices.end(), {a, d, c, a, c, b});
        }
    }
    return indices;
}

} // namespace stf::gfx
