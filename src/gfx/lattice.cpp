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
#include <numeric>
#include <span>
#include <vector>

module stf.gfx;

import stf.core;

namespace stf::gfx {

double lattice_field(const LatticeDescription& lattice, const Vec3& point) {
    if (lattice.coloring == LatticeColoring::slowing) {
        double slowing = 0.0;
        for (const LatticeSource& source : lattice.sources) {
            const double r = (point - source.position).norm();
            const double radius = source.radius;
            if (r >= radius) {
                if (r > 0.0) {
                    slowing += source.gm_over_c2 / r;
                }
            } else {
                slowing += source.gm_over_c2 * (3.0 * radius * radius - r * r) / (2.0 * radius * radius * radius);
            }
        }
        return slowing;
    }

    // The tidal tensor: GM (1 - 3 n n) / r^3 outside a body, GM / R^3 times the unit tensor
    // within a uniform one.
    Mat3 tidal = Mat3::Zero();
    for (const LatticeSource& source : lattice.sources) {
        const Vec3 offset = point - source.position;
        const double r = offset.norm();
        const double gm = source.gm_over_c2 * constants::c2;
        if (r < source.radius) {
            tidal += gm / (source.radius * source.radius * source.radius) * Mat3::Identity();
        } else if (r > 0.0) {
            const Vec3 n = offset / r;
            tidal += gm / (r * r * r) * (Mat3::Identity() - 3.0 * n * n.transpose());
        }
    }
    return tidal.norm();
}

double lattice_brightness(const LatticeDescription& lattice, double value) {
    const double reference = std::max(lattice.color_reference, 1.0e-300);
    const double full = std::log1p(std::max(0.0, lattice.color_top - lattice.color_floor) / reference);
    if (!(full > 0.0)) {
        return 0.0;
    }
    return std::clamp(std::log1p(std::max(0.0, value - lattice.color_floor) / reference) / full, 0.0, 1.0);
}

LatticeCounts lattice_counts(const LatticeDescription& lattice) {
    if (!(lattice.radius > 0.0) || !(lattice.spacing > 0.0)) {
        return {};
    }
    // Enough lines to reach the edge of the ball, but not without limit, whatever is asked for.
    const double reach = std::ceil(lattice.radius / lattice.spacing - 1.0e-9);
    const auto each_side = static_cast<std::uint32_t>(std::clamp(reach, 1.0, 16.0));
    return {.lines_each_side = each_side,
            .pieces = 2 * each_side * std::clamp<std::uint32_t>(lattice.subdivisions, 1, 32)};
}

void SceneBuilder::set_lattice(const LatticeDescription& lattice) {
    LatticeFrame& out = frame_.lattice;
    out = LatticeFrame{};
    out.counts = lattice_counts(lattice);
    if (out.counts.instances() == 0) {
        return;
    }
    out.enabled = true;
    out.center = relative(lattice.center);
    out.radius = static_cast<float>(lattice.radius);
    out.spacing = static_cast<float>(lattice.spacing / lattice.radius);
    out.fine_strength = static_cast<float>(std::clamp(lattice.fine_strength, 0.0, 1.0));
    out.opacity = static_cast<float>(std::clamp(lattice.opacity, 0.0, 1.0));
    out.line_width = static_cast<float>(std::clamp(lattice.line_width, 0.25, 16.0));

    // The scale of the colours, in units of its top: single precision has no room for the
    // squares of numbers like 1e-30.
    out.coloring = lattice.coloring;
    const double top = lattice.color_top > 0.0 ? lattice.color_top : 1.0;
    const double reference = std::max(lattice.color_reference, 1.0e-30 * top);
    const double full = std::log1p(std::max(0.0, lattice.color_top - lattice.color_floor) / reference);
    out.color_floor = static_cast<float>(lattice.color_floor / top);
    out.color_reference = static_cast<float>(reference / top);
    out.color_scale = full > 0.0 ? static_cast<float>(1.0 / full) : 0.0F;

    // The heaviest if there are too many, in the order given: that is the order they pull in.
    std::vector<std::size_t> order(lattice.sources.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    if (order.size() > max_lattice_sources) {
        std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
            return lattice.sources[a].gm_over_c2 > lattice.sources[b].gm_over_c2;
        });
        order.resize(max_lattice_sources);
        std::ranges::sort(order);
    }
    const double radius = lattice.radius;
    const auto scaled = [&](const Vec3& v) {
        return std::array<float, 3>{static_cast<float>(v.x() / radius), static_cast<float>(v.y() / radius),
                                    static_cast<float>(v.z() / radius)};
    };
    for (const std::size_t index : order) {
        const LatticeSource& in = lattice.sources[index];
        LatticeFrame::Source& source = out.sources[out.source_count++];
        source.center_offset = scaled(in.center_offset);
        source.amplitude = static_cast<float>(std::max(in.amplitude, 0.0) / radius);
        source.radius = static_cast<float>(std::max(in.radius, 0.0) / radius);
        source.center_shift = static_cast<float>(in.center_shift / radius);
        source.place = scaled(in.position - lattice.center);
        const double at_unit_distance = lattice.coloring == LatticeColoring::slowing
                                            ? in.gm_over_c2 / radius
                                            : in.gm_over_c2 * constants::c2 / (radius * radius * radius);
        source.weight = static_cast<float>(at_unit_distance / top);
    }
}

} // namespace stf::gfx
