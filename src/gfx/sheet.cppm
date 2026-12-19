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

export module stf.gfx:sheet;

import stf.core;

// The sheet: a surface drawn over a plane through the scene, pushed down where clocks run
// slow. This file holds what a renderer needs to draw it and the code that prepares that.
//
// The physics is in one function, the clock slowing at a point (the sum over the masses of
// GM / (c^2 r)), and it is evaluated exactly at every vertex and for every pixel's shading.
// The one approximation is where the vertices are: a polar grid around the centre of the
// sheet, with rings spaced logarithmically, and a finer polar patch around each body. That
// is sampling density (level of detail), not physics.

export namespace stf::gfx {

/// The most masses a sheet takes into account; with more, the heaviest are used.
inline constexpr std::size_t max_sheet_sources = 16;

/// A mass that shapes the sheet.
struct SheetSource {
    Vec3 position = Vec3::Zero(); ///< [m], world coordinates
    double gm_over_c2 = 0.0;      ///< GM / c^2 [m]: the clock slowing at distance r is this over r
    /// [m]. Inside, the slowing is that within a uniform sphere, so that the well has a bottom.
    /// A point mass has an infinitely deep well, which cannot be drawn: give it the radius at
    /// which to round the well off.
    double radius = 0.0;
    /// The radius the body is drawn with [m], if that is larger: a body shown enlarged, or as
    /// a dot because it would be too small to see. Its well is then narrower than the body
    /// looks, perhaps narrower than a pixel, and a dot at its bottom would hang far below the
    /// sheet that can be seen. So what is placed on the sheet (see embed_in_sheet) is placed
    /// as if the body had this radius: where its well is as wide as it is drawn. The sheet
    /// itself is not affected; this is where to put things, not the field.
    double drawn_radius = 0.0;
    /// A black hole: its well ends at its horizon (`radius`), where clocks stand still, and
    /// what is computed here of the sheet is level with that inside it. (The GPU draws the
    /// inside rounded off as any body's; it is narrower than the horizon, which is seen as a
    /// disc in black.)
    bool ends_at_horizon = false;
};

/// A linear function of position: value + gradient . (point - about).
struct SheetTrend {
    Vec3 about = Vec3::Zero();    ///< [m]
    double value = 0.0;           ///< clock slowing at `about`
    Vec3 gradient = Vec3::Zero(); ///< [1/m]
    [[nodiscard]] double at(const Vec3& point) const { return value + gradient.dot(point - about); }
};

/// How the sheet is coloured.
enum class SheetShading : std::uint32_t {
    surface = 0, ///< lit surface with grid lines
    /// Depth / deepest depth and nothing else, for checking against a reference. Red holds it
    /// coarsely; green and blue hold its place within each 64th of the range, as the triangle
    /// waves |2 frac(x) - 1| of x = 64 depth / deepest and of x + 1/4. Decoded in
    /// tests/renderers/test_sheet.cpp to about 2e-5 of the range.
    value = 1,
};

/// The sheet to draw, in world coordinates and double precision.
struct SheetDescription {
    // The plane.
    Vec3 origin = Vec3::Zero();  ///< centre of the sheet; a point of its plane [m]
    Vec3 normal = Vec3::UnitZ(); ///< unit normal of the plane ("up"); depth is drawn downwards
    Vec3 axis_u = Vec3::UnitX(); ///< unit vectors in the plane at right angles to each other and to
    Vec3 axis_v = Vec3::UnitY(); ///< the normal; grid lines run along them
    double radius = 1.0;         ///< the sheet is a disc of this radius [m]; it fades out towards its edge

    // From clock slowing to depth: depth = depth_scale * f(max(0, slowing - floor) / reference)
    // with f(x) = x or ln(1 + x); see SheetMapping in stf.spacetime.
    bool logarithmic = true;
    double floor = 0.0;
    double reference = 1.0;
    double depth_scale = 0.0; ///< [m]
    double deepest = 1.0;     ///< the largest depth in view [m]; scales the colouring only

    std::span<const SheetSource> sources;

    /// Taken off the clock slowing before it becomes depth: the sheet graphs the slowing due
    /// to `sources` minus this. Zero graphs the slowing itself. An observer falling freely
    /// with a body cannot feel the part of the other bodies' field that is uniform across its
    /// neighbourhood (its value and its slope there); with that part here, the sheet shows the
    /// field as that observer finds it: the body's own well and the others' tides.
    SheetTrend trend;

    /// What happens to the height of things above or below the plane when they are placed on
    /// the sheet. false: kept, they float above the sheet or hang below it. true: dropped,
    /// everything is drawn on the sheet itself, like a map.
    bool flatten = false;
    /// The sheet is drawn without depth, as a map (its depths are then far below anything
    /// that shows): it is one plane, drawn as one patch.
    bool flat = false;

    // Level of detail and looks.
    double finest_detail = 1.0; ///< radius of the innermost ring around the centre [m]: about half a pixel
    std::uint32_t rings = 128;  ///< rings and sectors of each polar patch of the mesh
    std::uint32_t sectors = 160;
    /// Distance between grid lines [m]. Every tenth line is a main one, and every hundredth
    /// is always drawn at full strength.
    double grid_spacing = 1.0;
    /// Where the grid is: a place where two of the lines drawn at full strength cross, along
    /// axis_u and axis_v from the origin [m]. The origin follows what the camera looks at;
    /// this is what keeps the grid where it is while the camera only looks elsewhere.
    std::array<double, 2> grid_anchor{};
    double grid_minor_strength = 1.0; ///< 0 to 1: how strongly the lines between the main ones are drawn
    double grid_main_strength = 1.0;  ///< 0 to 1: how strongly the main ones are
    double grid_strength = 1.0;       ///< 0 to 1: how strongly lines are drawn at all
    /// 0 to 1. Below 1, what is behind the sheet shows through its nearest surface: bodies at
    /// the bottom of their wells, which the near wall would otherwise hide.
    double opacity = 1.0;
    /// 0 to 1: how strongly the flat grid is drawn, for comparing the sheet with. It is the
    /// same grid in the plane itself, at the level depth is measured from: where the sheet
    /// would lie with no well in it, each line straight above the line of the sheet that it
    /// becomes. Lines only, and only with SheetShading::surface.
    double flat_grid_strength = 0.0;
    /// The depth of the sheet [m] from which the flat grid has its full strength. Where the
    /// sheet is nearer the plane than this, its own lines are almost the flat grid's, which
    /// fades out there so as not to blur them. A few pixels' worth.
    double flat_grid_onset = 0.0;
    SheetShading shading = SheetShading::surface;
};

/// Clock slowing at `point` due to `sources`: the sum of GM / (c^2 r), or inside a body of
/// radius R the value within a uniform sphere, GM (3 R^2 - r^2) / (2 c^2 R^3).
[[nodiscard]] double sheet_slowing(std::span<const SheetSource> sources, const Vec3& point);

/// Its gradient [1/m].
[[nodiscard]] Vec3 sheet_slowing_gradient(std::span<const SheetSource> sources, const Vec3& point);

/// What the sheet graphs at `point`: the clock slowing due to its sources, less its trend.
[[nodiscard]] double sheet_level(const SheetDescription& sheet, const Vec3& point);

/// Depth [m] at which the sheet described draws a place where what it graphs has the given value.
[[nodiscard]] double sheet_depth(const SheetDescription& sheet, double level);

/// The same for placing things on the sheet: within the drawn radius of a body that is
/// drawn larger than it is, the body's part is that of a body of the drawn radius.
/// Everywhere else it is sheet_level.
[[nodiscard]] double sheet_placement_level(const SheetDescription& sheet, const Vec3& point);

/// Where a thing at `point` is drawn when it is placed on the sheet: moved down along the
/// normal by the depth for the placement level at its foot in the plane (and onto the sheet
/// itself if the sheet flattens). Bodies and trails are drawn at these places.
[[nodiscard]] Vec3 embed_in_sheet(const SheetDescription& sheet, const Vec3& point);

/// Triangles of a polar grid of `rings` x `sectors` vertices plus one at the centre, as
/// indices: vertex ring * sectors + sector for ring 0 (innermost) upwards, and rings *
/// sectors for the centre. Counter-clockwise seen from above.
[[nodiscard]] std::vector<std::uint32_t> polar_grid_indices(std::uint32_t rings, std::uint32_t sectors);

// --- What the GPU receives ---------------------------------------------------------------------

/// One polar patch of the sheet's mesh: rings from inner_radius to outer_radius around a
/// centre, spaced logarithmically, and a fan that closes the middle. A patch with a smaller
/// outer radius cuts a hole in those with a larger one.
struct SheetPatch {
    std::array<float, 2> center{}; ///< plane coordinates relative to the sheet's origin [m]
    float inner_radius = 0.0F;
    float outer_radius = 0.0F;
    /// (What the sheet graphs at the centre - floor) / reference, less the part of each mass
    /// the patch takes whole: see sheet_takes_whole.
    float baseline = 0.0F;
    std::int32_t owner = -1; ///< the source this patch refines the sheet around; -1: the whole sheet
    /// Each source relative to the centre, in the plane's axes: along u, along v, height above
    /// the plane [m], and GM / (c^2 * reference) [m].
    std::array<std::array<float, 4>, max_sheet_sources> sources{};
    /// Per source: (distance from the centre to the source)^2 - (radius of the source)^2 [m^2],
    /// worked out in double precision. Negative when the centre is inside the body.
    std::array<float, max_sheet_sources> edges{};
};

/// Whether a patch takes the part of a mass whole, GM / (c^2 r) and its continuation inside
/// the body, rather than as its difference from its value at the centre of the patch: when
/// that centre is inside the body (`edge`, see SheetPatch::edges, is negative) and the body is
/// small in the patch. The part is then left out of the patch's baseline.
///
/// The difference is what single precision needs for a mass far from the patch, whose part
/// is large and nearly constant across it. For a mass at the centre of the patch it is the
/// other way round: at the centre of a neutron star or a black hole its part is ten million
/// times the range of a sheet that shows the star's companion too, and the difference would
/// be that of two numbers single precision holds to a few parts in a thousand of that range.
[[nodiscard]] constexpr bool sheet_takes_whole(float edge, float radius, float outer_radius) {
    return edge < 0.0F && radius < 0.5F * outer_radius;
}

/// The sheet as a renderer receives it. How its numbers are to be combined is spelled out in
/// tests/gfx/test_sheet.cpp (`shader_value`), which checks that single precision suffices.
struct SheetFrame {
    bool enabled = false;
    std::array<float, 3> origin{}; ///< relative to the eye, world axes [m]
    std::array<float, 3> normal{};
    std::array<float, 3> axis_u{};
    std::array<float, 3> axis_v{};
    float radius = 0.0F;
    float depth_scale = 0.0F;
    float deepest = 1.0F;
    /// Slope of the trend along the plane's two axes, over the reference [1/m]. The trend's
    /// value at the centre of each patch is in the patch's baseline.
    std::array<float, 2> tilt{};
    bool logarithmic = true;
    bool flatten = false;
    float grid_spacing = 1.0F;
    /// The nearest crossing of two full-strength grid lines, in plane coordinates relative to
    /// the origin [m]: within fifty spacings of it.
    std::array<float, 2> grid_anchor{};
    float grid_minor_strength = 1.0F;
    float grid_main_strength = 1.0F;
    float grid_strength = 1.0F;
    float opacity = 1.0F;
    float flat_grid_strength = 0.0F; ///< 0 to 1; see SheetDescription
    float flat_grid_onset = 0.0F;    ///< [m], not negative
    SheetShading shading = SheetShading::surface;
    std::uint32_t rings = 0;
    std::uint32_t sectors = 0;
    std::uint32_t source_count = 0;
    std::array<float, max_sheet_sources> source_radii{}; ///< [m], all positive
    std::array<float, max_sheet_sources> drawn_radii{};  ///< [m], each at least the radius
    std::vector<SheetPatch> patches; ///< the first is centred on the origin and spans the whole sheet
};

} // namespace stf::gfx
