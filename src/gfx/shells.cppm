// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

export module stf.gfx:shells;

import stf.core;

// The shells: the surfaces on which clocks run equally slow, drawn as see-through surfaces
// one inside the other (see level_surfaces in stf.spacetime, which finds them). This file
// holds what a renderer needs to draw them and the code that prepares that.
//
// Where the surfaces are is worked out before they come here, in double precision: their
// corners lie on them to rounding error. What the renderer adds is how they are shown: how
// bright from which side, cut open or not, and how the shells found on the finer grid around
// a body pass into those found on the coarser grid around the whole view.

export namespace stf::gfx {

/// The most balls in which shells are found on a grid of their own; with more, the first
/// and the largest of the others are used.
inline constexpr std::size_t max_shell_patches = 16;

/// One shell in a patch: these of the patch's corners are on it, and this is its colour.
struct ShellPart {
    std::uint32_t first_vertex = 0;
    std::uint32_t vertex_count = 0;
    std::array<float, 3> color{1.0F, 1.0F, 1.0F}; ///< red, green, blue in non-linear sRGB, 0 to 1
};

/// A ball in which the shells were found on a grid of its own: around the whole view, or
/// more finely around one body.
struct ShellPatch {
    Vec3 center = Vec3::Zero();               ///< [m], world coordinates
    double radius = 0.0;                      ///< [m]
    std::span<const Vec3> positions;          ///< the corners [m], world coordinates
    std::span<const Vec3> normals;            ///< at each corner: a unit vector square to the shell, outwards
    std::span<const std::uint32_t> triangles; ///< three corners each
    std::span<const ShellPart> parts;         ///< corners that are in none of them are not drawn
};

/// The shells to draw, in world coordinates and double precision.
struct ShellDescription {
    /// Each patch is drawn in its ball and fades out towards the ball's edge. Where a smaller
    /// ball lies in a larger one, the shells in it are those of the smaller: found on the
    /// finer grid. Across its edge the two pass into each other (see shell_share). The first
    /// patch is the whole view.
    std::span<const ShellPatch> patches;
    /// 0 to 1: how bright a shell is where the line of sight grazes it. Where it is seen
    /// face on it is a quarter as bright, so that the shells behind it show.
    double opacity = 0.5;

    // The plane the shells are compared with: that of the sheet which shows the same field
    // over one plane. Each shell crosses it in the line that is a contour of that sheet.
    Vec3 plane_origin = Vec3::Zero();  ///< a point of it [m]
    Vec3 plane_normal = Vec3::UnitZ(); ///< unit normal: "up"
    /// Draw only what is below the plane: the shells cut open, as bowls one inside the other.
    bool cut = false;
    double plane_line = 1.0; ///< 0 to 1: how strongly the line is drawn in which a shell crosses the plane
};

/// The fraction of a ball's radius within which a patch is all there; from there to the edge
/// of the ball it fades out.
inline constexpr double shell_core = 0.8;

/// How much of a patch there is at a distance from the centre of its ball: 1 in the core,
/// falling smoothly to 0 at the ball's edge and beyond.
[[nodiscard]] double shell_presence(double distance, double radius);

/// Whether patch `finer` takes the place of patch `coarser` where their balls overlap: its
/// ball is the smaller, or as large and it is listed later.
[[nodiscard]] bool shell_patch_is_finer(std::span<const ShellPatch> patches, std::size_t finer, std::size_t coarser);

/// The share (0 to 1) with which the shells of a patch are drawn at `point`: the patch's
/// presence there, less what the finer patches present there take of it,
///
///   presence(patch) * product over finer patches of (1 - presence(finer)).
///
/// The shares of all patches add up to 1 wherever any ball has its core, and to the presence
/// of the first patch if all other balls lie inside its core: what two grids found of one
/// shell is drawn once, not twice. (Shells add their light to the picture, so shares add.)
[[nodiscard]] double shell_share(std::span<const ShellPatch> patches, std::size_t patch, const Vec3& point);

/// How bright (0 to 1) the shell is drawn at a place where the unit vector square to it
/// makes the cosine `facing` with the line of sight: `opacity` where the line of sight grazes
/// it (0), a quarter of that where it is seen face on (1 or -1).
[[nodiscard]] double shell_brightness(double facing, double opacity);

// --- What the GPU receives ---------------------------------------------------------------------

/// One corner of a shell, as the GPU receives it.
struct ShellVertex {
    std::array<float, 3> position{}; ///< relative to the eye, world axes [m]
    std::array<float, 3> normal{};   ///< unit vector, outwards
    /// Four bytes: the colour (red, green, blue, non-linear sRGB) and the number of the
    /// corner's patch, an entry of ShellFrame::balls.
    std::uint32_t color_and_patch = 0;
};

/// The shells as a renderer receives them: one list of triangles for all patches.
struct ShellFrame {
    bool enabled = false;
    std::vector<ShellVertex> vertices;
    std::vector<std::uint32_t> indices; ///< three to a triangle
    std::uint32_t patch_count = 0;
    /// The ball of each patch: its centre relative to the eye [m] and its radius [m].
    std::array<std::array<float, 4>, max_shell_patches> balls{};
    std::array<float, 3> plane_origin{}; ///< relative to the eye [m]
    std::array<float, 3> plane_normal{0.0F, 0.0F, 1.0F};
    bool cut = false;
    float opacity = 0.0F;
    float plane_line = 0.0F;
};

/// Fills `frame` from a description, for an eye at `eye`: positions become relative to the
/// eye, in single precision. Triangles of which nothing would be drawn are left out: those
/// wholly in the core of a finer patch's ball, wholly outside their own patch's ball, or,
/// of shells cut open, wholly above the plane.
void fill_shell_frame(const ShellDescription& shells, const Vec3& eye, ShellFrame& frame);

} // namespace stf::gfx
