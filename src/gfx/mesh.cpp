// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

module stf.gfx;

namespace stf::gfx {

namespace {

std::array<float, 3> normalised(double x, double y, double z) {
    const double length = std::sqrt(x * x + y * y + z * z);
    return {static_cast<float>(x / length), static_cast<float>(y / length), static_cast<float>(z / length)};
}

} // namespace

Mesh unit_icosphere(int subdivisions) {
    Mesh mesh;

    // The twelve corners of an icosahedron: three golden rectangles at right angles.
    const double t = 0.5 * (1.0 + std::sqrt(5.0));
    const double corners[12][3] = {{-1, t, 0},  {1, t, 0},  {-1, -t, 0}, {1, -t, 0}, {0, -1, t},  {0, 1, t},
                                   {0, -1, -t}, {0, 1, -t}, {t, 0, -1},  {t, 0, 1},  {-t, 0, -1}, {-t, 0, 1}};
    for (const auto& corner : corners) {
        mesh.positions.push_back(normalised(corner[0], corner[1], corner[2]));
    }
    mesh.indices = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4,  11, 10, 2,  10, 7, 6, 7, 1, 8,
                    3, 9,  4, 3, 4, 2, 3, 2, 6, 3, 6, 8,  3, 8,  9,  4, 9, 5, 2, 4,  11, 6,  2,  10, 8,  6, 7, 9, 8, 1};

    // Each pass splits every triangle into four, pushing the new corners out to the sphere.
    for (int pass = 0; pass < subdivisions; ++pass) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> midpoints;
        const auto midpoint = [&](std::uint32_t a, std::uint32_t b) {
            const std::pair key = a < b ? std::pair{a, b} : std::pair{b, a};
            if (const auto found = midpoints.find(key); found != midpoints.end()) {
                return found->second;
            }
            const auto& pa = mesh.positions[a];
            const auto& pb = mesh.positions[b];
            const auto index = static_cast<std::uint32_t>(mesh.positions.size());
            mesh.positions.push_back(normalised(double{pa[0]} + double{pb[0]}, double{pa[1]} + double{pb[1]},
                                                double{pa[2]} + double{pb[2]}));
            midpoints.emplace(key, index);
            return index;
        };

        std::vector<std::uint32_t> refined;
        refined.reserve(mesh.indices.size() * 4);
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const std::uint32_t a = mesh.indices[i];
            const std::uint32_t b = mesh.indices[i + 1];
            const std::uint32_t c = mesh.indices[i + 2];
            const std::uint32_t ab = midpoint(a, b);
            const std::uint32_t bc = midpoint(b, c);
            const std::uint32_t ca = midpoint(c, a);
            refined.insert(refined.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        mesh.indices = std::move(refined);
    }
    return mesh;
}

} // namespace stf::gfx
