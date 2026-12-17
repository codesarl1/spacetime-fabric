// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <cstdint>
#include <vector>

export module stf.gfx:mesh;

export namespace stf::gfx {

/// A triangle mesh: positions and a list of triangles as indices into them.
struct Mesh {
    std::vector<std::array<float, 3>> positions;
    std::vector<std::uint32_t> indices; ///< three per triangle, counter-clockwise seen from outside
};

/// A sphere of radius 1 centred on the origin, made by subdividing an icosahedron: all
/// triangles are nearly equal, with no poles. `subdivisions` = 4 gives 5120 triangles, whose
/// outline is within 0.1 % of a circle. Positions double as surface normals.
[[nodiscard]] Mesh unit_icosphere(int subdivisions);

} // namespace stf::gfx
