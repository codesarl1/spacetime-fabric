// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

import stf.gfx;

using Catch::Matchers::WithinAbs;

namespace {

std::array<double, 3> as_doubles(const std::array<float, 3>& p) {
    return {static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2])};
}

} // namespace

TEST_CASE("an icosphere is a closed surface of outward-facing triangles on the unit sphere", "[gfx][mesh]") {
    std::size_t triangles = 20;
    for (int subdivisions = 0; subdivisions <= 4; ++subdivisions, triangles *= 4) {
        const stf::gfx::Mesh mesh = stf::gfx::unit_icosphere(subdivisions);
        CAPTURE(subdivisions);

        // Counts of a subdivided icosahedron; Euler's formula V - E + F = 2 with E = 3F/2.
        CHECK(mesh.indices.size() == 3 * triangles);
        CHECK(mesh.positions.size() == triangles / 2 + 2);

        bool on_sphere = true;
        for (const auto& position : mesh.positions) {
            const auto p = as_doubles(position);
            const double r = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            on_sphere = on_sphere && std::abs(r - 1.0) < 1e-6;
        }
        CHECK(on_sphere);

        // Every edge is used once in each direction: the surface is closed and consistently wound.
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
        bool indices_valid = true;
        bool outward = true;
        double area = 0.0;
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const std::array<std::uint32_t, 3> t = {mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]};
            for (int k = 0; k < 3; ++k) {
                indices_valid = indices_valid && t[static_cast<std::size_t>(k)] < mesh.positions.size();
                ++edges[{t[static_cast<std::size_t>(k)], t[static_cast<std::size_t>((k + 1) % 3)]}];
            }
            if (!indices_valid) {
                break;
            }
            const auto a = as_doubles(mesh.positions[t[0]]);
            const auto b = as_doubles(mesh.positions[t[1]]);
            const auto c = as_doubles(mesh.positions[t[2]]);
            const double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
            const double ac[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
            const double normal[3] = {ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2],
                                      ab[0] * ac[1] - ab[1] * ac[0]};
            const double centre[3] = {a[0] + b[0] + c[0], a[1] + b[1] + c[1], a[2] + b[2] + c[2]};
            outward = outward && (normal[0] * centre[0] + normal[1] * centre[1] + normal[2] * centre[2]) > 0.0;
            area += 0.5 * std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        }
        REQUIRE(indices_valid);
        CHECK(outward);
        bool closed = edges.size() == 3 * triangles;
        for (const auto& [edge, count] : edges) {
            closed = closed && count == 1 && edges.contains({edge.second, edge.first});
        }
        CHECK(closed);

        // The area approaches that of the sphere, 4 pi, from below.
        const double sphere = 4.0 * 3.141592653589793;
        CHECK(area < sphere);
        if (subdivisions == 4) {
            CHECK_THAT(area / sphere, WithinAbs(1.0, 2e-3));
        }
    }
}

TEST_CASE("a negative subdivision count gives the plain icosahedron", "[gfx][mesh]") {
    CHECK(stf::gfx::unit_icosphere(-3).indices.size() == 60);
}
