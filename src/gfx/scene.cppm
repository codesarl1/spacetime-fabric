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

export module stf.gfx:scene;

import stf.core;
import :camera;
import :lattice;
import :sheet;
import :shells;

export namespace stf::gfx {

/// A colour as authored: red, green, blue in non-linear sRGB (what colour pickers show) and
/// opacity, each from 0 to 1.
struct Color {
    float r = 1.0F, g = 1.0F, b = 1.0F, a = 1.0F;

    [[nodiscard]] Color with_alpha(float alpha) const { return {r, g, b, alpha}; }
    /// Packed as four bytes, red first.
    [[nodiscard]] std::uint32_t packed() const;
};

/// One sphere, as the GPU receives it. Positions are relative to the camera's eye, in world
/// axes and metres.
struct SphereInstance {
    std::array<float, 3> center{};
    float radius = 0.0F;
    std::array<float, 4> color{};
    float emissive = 0.0F; ///< 1: glows by itself (a star); 0: lit by the light
    std::array<float, 3> unused{};
};

/// One corner of a line, as the GPU receives it.
struct LinePoint {
    std::array<float, 3> position{}; ///< relative to the eye, world axes, metres
    std::uint32_t color = 0;         ///< Color::packed()
};

/// A connected line: `count` consecutive entries of SceneFrame::line_points.
struct LineStrip {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
    /// Drawn on the sheet: the renderer moves each point to where embed_in_sheet would put it.
    /// Without a sheet in the frame it is an ordinary line.
    bool on_sheet = false;
};

/// Everything a renderer needs to draw one frame of the scene. Plain data, rebuilt every frame.
struct SceneFrame {
    std::uint32_t width = 1; ///< size of the picture [pixels]
    std::uint32_t height = 1;
    Matrix4f view_rotation{}; ///< world axes to eye axes (no translation: positions are eye-relative)
    Matrix4f projection{};
    /// How depth goes with distance in this projection (OrbitCamera::depth_rule), for lines:
    /// they are cut at the near plane of a perspective picture, and those on the sheet are
    /// drawn a little closer than they are.
    float depth_rule = 0.0F;
    /// Position of the light relative to the eye (xyz), and 1 in w if there is one. Without a
    /// light, bodies are lit from the camera.
    std::array<float, 4> light{};
    Color background{0.012F, 0.012F, 0.03F, 1.0F};
    float line_width = 1.5F; ///< [pixels]

    std::vector<SphereInstance> spheres;
    std::vector<LinePoint> line_points;
    std::vector<LineStrip> line_strips;

    /// The sheet, if there is one. Lines are then drawn on it: each of their points is moved
    /// down to the sheet's surface below (or above) it, by the renderer.
    SheetFrame sheet;

    /// The lattice, if there is one.
    LatticeFrame lattice;

    /// The shells, if there are any: see-through surfaces that add their light to the picture
    /// wherever no body is in front of them.
    ShellFrame shells;
};

/// Fills a SceneFrame from positions in world coordinates.
///
/// This is where double-precision world positions become single-precision numbers for the GPU:
/// each is first made relative to the camera's eye in doubles. What is near the camera, and
/// therefore large on screen, keeps full precision.
class SceneBuilder {
public:
    /// Starts a new frame in `frame` (clearing what it held) for the given camera and picture size.
    SceneBuilder(SceneFrame& frame, const OrbitCamera& camera, std::uint32_t width, std::uint32_t height);

    /// The light that illuminates non-emissive spheres, at a world position.
    void set_light(const Vec3& world_position);

    /// Adds a sphere of the given radius [m]. If it would be smaller on screen than
    /// `min_pixel_radius`, it is drawn that large instead, so that distant bodies remain
    /// visible as markers. Returns the radius [m] actually drawn.
    double add_sphere(const Vec3& center, double radius, Color color, bool emissive, double min_pixel_radius = 0.0);

    /// Adds a connected line through `count` points given as separate coordinate arrays, each
    /// shifted by `offset`. The line fades from `oldest_alpha` times the colour's opacity at
    /// the first point to full opacity at the last. With `on_sheet` the line is drawn on the
    /// sheet (see LineStrip); the points given are the true ones either way.
    void add_polyline(ConstVec3ArrayView points, std::size_t count, const Vec3& offset, Color color,
                      float oldest_alpha = 1.0F, bool on_sheet = false);
    /// The same with a colour for each point (`colors` has at least `count`), each faded likewise.
    void add_polyline(ConstVec3ArrayView points, std::size_t count, const Vec3& offset, std::span<const Color> colors,
                      float oldest_alpha = 1.0F, bool on_sheet = false);

    /// Adds the sheet. Works out the patches of its mesh (see sheet.cppm) and makes everything
    /// relative: the plane to the eye, the masses to the centre of each patch. Spheres are not
    /// moved onto the sheet by this; give add_sphere the position embed_in_sheet returns.
    void set_sheet(const SheetDescription& sheet);

    /// Adds the lattice: makes its numbers relative to its centre and its radius, and its
    /// centre relative to the eye.
    void set_lattice(const LatticeDescription& lattice);

    /// Adds the shells: makes their corners and the balls of their patches relative to the
    /// eye, and leaves out what would not be seen (see fill_shell_frame).
    void set_shells(const ShellDescription& shells);

    [[nodiscard]] const OrbitCamera& camera() const noexcept { return camera_; }

private:
    [[nodiscard]] std::array<float, 3> relative(const Vec3& world) const;

    SceneFrame& frame_;
    OrbitCamera camera_;
    Vec3 eye_;
    Vec3 forward_;
};

} // namespace stf::gfx
