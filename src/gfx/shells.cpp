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
#include <limits>
#include <numeric>
#include <span>
#include <vector>

module stf.gfx;

import stf.core;

namespace stf::gfx {

namespace {

// The point of the triangle a, b, c that is nearest to p. (C. Ericson, Real-Time Collision
// Detection, 2005, section 5.1.5: by the region of the triangle's plane that p is over.)
Vec3 nearest_of_triangle(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 ab = b - a;
    const Vec3 ac = c - a;
    const Vec3 ap = p - a;
    const double d1 = ab.dot(ap);
    const double d2 = ac.dot(ap);
    if (d1 <= 0.0 && d2 <= 0.0) {
        return a;
    }
    const Vec3 bp = p - b;
    const double d3 = ab.dot(bp);
    const double d4 = ac.dot(bp);
    if (d3 >= 0.0 && d4 <= d3) {
        return b;
    }
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        return a + d1 / (d1 - d3) * ab; // on the side a b
    }
    const Vec3 cp = p - c;
    const double d5 = ab.dot(cp);
    const double d6 = ac.dot(cp);
    if (d6 >= 0.0 && d5 <= d6) {
        return c;
    }
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        return a + d2 / (d2 - d6) * ac; // on the side a c
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && d4 - d3 >= 0.0 && d5 - d6 >= 0.0) {
        return b + (d4 - d3) / ((d4 - d3) + (d5 - d6)) * (c - b); // on the side b c
    }
    const double sum = va + vb + vc;
    return a + (vb / sum) * ab + (vc / sum) * ac; // inside
}

} // namespace

double shell_presence(double distance, double radius) {
    if (!(radius > 0.0)) {
        return 0.0;
    }
    const double t = std::clamp((distance / radius - shell_core) / (1.0 - shell_core), 0.0, 1.0);
    return 1.0 - t * t * (3.0 - 2.0 * t);
}

bool shell_patch_is_finer(std::span<const ShellPatch> patches, std::size_t finer, std::size_t coarser) {
    if (finer >= patches.size() || coarser >= patches.size() || finer == coarser) {
        return false;
    }
    const double a = patches[finer].radius;
    const double b = patches[coarser].radius;
    return a < b || (a == b && finer > coarser);
}

double shell_share(std::span<const ShellPatch> patches, std::size_t patch, const Vec3& point) {
    if (patch >= patches.size()) {
        return 0.0;
    }
    double share = shell_presence((point - patches[patch].center).norm(), patches[patch].radius);
    for (std::size_t other = 0; other < patches.size(); ++other) {
        if (shell_patch_is_finer(patches, other, patch)) {
            share *= 1.0 - shell_presence((point - patches[other].center).norm(), patches[other].radius);
        }
    }
    return share;
}

double shell_brightness(double facing, double opacity) {
    const double grazing = 1.0 - std::min(std::abs(facing), 1.0);
    return std::clamp(opacity, 0.0, 1.0) * (0.25 + 0.75 * grazing * grazing);
}

void fill_shell_frame(const ShellDescription& shells, const Vec3& eye, ShellFrame& frame) {
    frame.vertices.clear();
    frame.indices.clear();
    frame.balls = {};
    frame.enabled = true;
    frame.opacity = static_cast<float>(std::clamp(shells.opacity, 0.0, 1.0));
    frame.plane_line = static_cast<float>(std::clamp(shells.plane_line, 0.0, 1.0));
    frame.cut = shells.cut;
    const auto as_floats = [](const Vec3& v) {
        return std::array<float, 3>{static_cast<float>(v.x()), static_cast<float>(v.y()), static_cast<float>(v.z())};
    };
    const double normal_length = shells.plane_normal.norm();
    const Vec3 plane_normal = normal_length > 0.0 ? Vec3(shells.plane_normal / normal_length) : Vec3(Vec3::UnitZ());
    frame.plane_origin = as_floats(shells.plane_origin - eye);
    frame.plane_normal = as_floats(plane_normal);

    // The patches drawn: all of them, or the first and the largest of the others. In the
    // order given, which is what decides between balls of one size.
    std::vector<std::size_t> used(shells.patches.size());
    std::iota(used.begin(), used.end(), std::size_t{0});
    if (used.size() > max_shell_patches) {
        std::ranges::stable_sort(used.begin() + 1, used.end(), [&](std::size_t a, std::size_t b) {
            return shells.patches[a].radius > shells.patches[b].radius;
        });
        used.resize(max_shell_patches);
        std::ranges::sort(used);
    }
    std::vector<ShellPatch> patches;
    for (const std::size_t index : used) {
        patches.push_back(shells.patches[index]);
    }
    frame.patch_count = static_cast<std::uint32_t>(patches.size());
    for (std::size_t p = 0; p < patches.size(); ++p) {
        const std::array<float, 3> center = as_floats(patches[p].center - eye);
        frame.balls[p] = {center[0], center[1], center[2], static_cast<float>(std::max(patches[p].radius, 0.0))};
    }

    constexpr std::uint32_t not_used = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> place; // of each corner of a patch among the frame's, once it is used
    std::vector<std::uint32_t> colors;
    for (std::size_t p = 0; p < patches.size(); ++p) {
        const ShellPatch& patch = patches[p];
        const std::size_t corners = std::min(patch.positions.size(), patch.normals.size());

        // The colour of each corner: that of its shell.
        colors.assign(corners, not_used);
        for (const ShellPart& part : patch.parts) {
            const auto byte = [](float channel) {
                return static_cast<std::uint32_t>(std::lround(std::clamp(channel, 0.0F, 1.0F) * 255.0F));
            };
            const std::uint32_t packed = byte(part.color[0]) | (byte(part.color[1]) << 8U) |
                                         (byte(part.color[2]) << 16U) | (static_cast<std::uint32_t>(p) << 24U);
            const std::size_t end = std::min<std::size_t>(std::size_t{part.first_vertex} + part.vertex_count, corners);
            for (std::size_t corner = part.first_vertex; corner < end; ++corner) {
                colors[corner] = packed;
            }
        }

        place.assign(corners, not_used);
        for (std::size_t t = 0; t + 2 < patch.triangles.size(); t += 3) {
            const std::array<std::uint32_t, 3> corner = {patch.triangles[t], patch.triangles[t + 1],
                                                         patch.triangles[t + 2]};
            if (std::ranges::any_of(corner, [&](std::uint32_t c) { return c >= corners || colors[c] == not_used; })) {
                continue;
            }
            const std::array<Vec3, 3> at = {patch.positions[corner[0]], patch.positions[corner[1]],
                                            patch.positions[corner[2]]};
            const auto all = [&](const auto& holds) { return holds(at[0]) && holds(at[1]) && holds(at[2]); };

            // Nothing of it would be drawn: outside its own ball (its corners are, and so is
            // the place on it nearest to the ball's centre),
            if (all([&](const Vec3& point) { return (point - patch.center).norm() >= patch.radius; }) &&
                (nearest_of_triangle(patch.center, at[0], at[1], at[2]) - patch.center).norm() >= patch.radius) {
                continue;
            }
            // above the plane of shells cut open,
            if (shells.cut &&
                all([&](const Vec3& point) { return (point - shells.plane_origin).dot(plane_normal) > 0.0; })) {
                continue;
            }
            // or in the core of a finer patch's ball (a ball is convex: with its corners in
            // it, all of a triangle is).
            bool replaced = false;
            for (std::size_t other = 0; other < patches.size() && !replaced; ++other) {
                replaced = shell_patch_is_finer(patches, other, p) && all([&](const Vec3& point) {
                               return (point - patches[other].center).norm() <= shell_core * patches[other].radius;
                           });
            }
            if (replaced) {
                continue;
            }

            for (const std::uint32_t c : corner) {
                if (place[c] == not_used) {
                    place[c] = static_cast<std::uint32_t>(frame.vertices.size());
                    frame.vertices.push_back({.position = as_floats(patch.positions[c] - eye),
                                              .normal = as_floats(patch.normals[c]),
                                              .color_and_patch = colors[c]});
                }
                frame.indices.push_back(place[c]);
            }
        }
    }
}

void SceneBuilder::set_shells(const ShellDescription& shells) {
    fill_shell_frame(shells, eye_, frame_.shells);
}

} // namespace stf::gfx
