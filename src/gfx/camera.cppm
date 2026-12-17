// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <array>
#include <optional>

export module stf.gfx:camera;

import stf.core;

export namespace stf::gfx {

/// A camera that orbits a point of interest. Double precision throughout.
///
/// World axes are those of the simulation (ecliptic of J2000: x-y is the plane of the Earth's
/// orbit, z points to the north ecliptic pole). The camera looks at `focus` from `distance`
/// away; `yaw` turns it around the z axis and `pitch` raises it above the x-y plane. Another
/// plane can take the place of the x-y plane for that: see `ground`.
///
/// Scales in the solar system span metres to 1e13 m, far more than single-precision floats can
/// hold. Positions are therefore kept in doubles and made relative to the camera's eye on the
/// CPU; only those small differences are converted to floats for the GPU. Depth uses a
/// reversed, infinite projection (1 at the near plane, 0 at infinity), which with a
/// floating-point depth buffer resolves depth to the same relative accuracy at any distance.
///
/// The picture is in perspective, as an eye sees, or orthographic: every line of sight has
/// the camera's direction, and a thing has the same size in the picture however far away it
/// is, so that lengths across the picture can be measured off it. Seen straight from above,
/// from the side or from the isometric direction, that is the plan, the elevation and the
/// isometric view of a technical drawing. What is as far away as the focus has the same size
/// in both kinds of picture.
struct OrbitCamera {
    Vec3 focus = Vec3::Zero(); ///< the point looked at [m]
    double distance = 1.0e9;   ///< from the eye to the focus [m]
    double yaw = 0.6;          ///< [rad]
    double pitch = 0.5;        ///< [rad], between -pitch_limit and +pitch_limit
    double vertical_fov = 0.7; ///< full vertical field of view [rad]
    bool orthographic = false; ///< a parallel projection instead of perspective
    /// The ground the angles are counted from, as a rotation whose columns are, in world axes:
    /// the direction yaw is counted from, the direction a quarter turn on from it, and the
    /// pole, which pitch raises the camera towards and which is up in the picture. The
    /// identity is the ecliptic and its pole. With the axes of a sheet here, "from above" is
    /// straight down on that sheet however it lies in space, and the sheet is level in the
    /// picture.
    Mat3 ground = Mat3::Identity();

    /// Straight down, or up. The camera's "right" is taken from the yaw alone, so the view
    /// along the pole is as well defined as any other: the yaw turns the picture.
    static constexpr double pitch_limit = 1.5707963267948966;
    static constexpr double min_distance = 10.0; // [m]
    /// [m]: 10.6 light-years. The sheet reaches three times as far, and the renderers square
    /// distances in single precision, which holds 3.4e38: this leaves a thousandfold to spare.
    static constexpr double max_distance = 1.0e17;
    /// An orthographic picture shows what is within this many camera's distances before and
    /// behind the focus. Depth is spread evenly over that, so it cannot be endless: this
    /// resolves depth to a hundredth of a pixel's width or so, and takes in the whole sheet.
    static constexpr double orthographic_reach = 100.0;

    /// Position of the eye [m].
    [[nodiscard]] Vec3 eye() const;

    /// Unit vectors of the camera in world axes.
    [[nodiscard]] Vec3 forward() const; ///< from the eye towards the focus
    [[nodiscard]] Vec3 right() const;
    [[nodiscard]] Vec3 up() const;

    /// Rotation from world axes to eye axes (x right, y up, z towards the viewer).
    [[nodiscard]] Mat3 view_rotation() const;

    /// Distance of the near clipping plane in front of the eye [m]. In perspective a fixed
    /// small fraction of the viewing distance. In an orthographic picture it is negative:
    /// what is behind the eye is drawn too, as far as the picture reaches (the eye is only
    /// where depth is counted from; no line of sight starts there).
    [[nodiscard]] double near_plane() const;
    /// Distance of the far clipping plane [m]: infinite in perspective.
    [[nodiscard]] double far_plane() const;

    /// Projection from eye axes to clip space for a viewport of the given aspect ratio
    /// (width / height). Depth is reversed and between 0 and 1: 1 at the near plane; in
    /// perspective 0 at infinity (depth is the near distance over the distance), in an
    /// orthographic picture 0 at the far plane, falling evenly with the distance.
    [[nodiscard]] Mat4 projection(double aspect) const;

    /// Size [m] that one pixel covers at `range` metres in front of the eye, for a viewport
    /// `viewport_height` pixels high. In an orthographic picture it is the same at any range:
    /// what it is in perspective at the camera's distance.
    [[nodiscard]] double metres_per_pixel(double range, double viewport_height) const;

    /// How depth goes with distance, in the one number shaders need to know it by. Positive
    /// in perspective: the distance of the near plane [m]. Negative in an orthographic
    /// picture: minus the depth that one camera's distance makes.
    [[nodiscard]] double depth_rule() const;

    /// Turns the camera around the focus by the given angles [rad]; pitch stays within limits.
    void orbit(double delta_yaw, double delta_pitch);

    /// Moves the focus, and the eye with it, by the given amounts [m] along the camera's
    /// right and up: the scene moves the other way in the picture.
    void pan(double right_metres, double up_metres);

    /// Multiplies the viewing distance by `factor` (less than 1 moves closer).
    void zoom(double factor);
};

/// Where a point in the world appears on screen.
struct ScreenPoint {
    double x = 0.0;     ///< pixels from the left edge
    double y = 0.0;     ///< pixels from the top edge
    double range = 0.0; ///< distance in front of the eye, along the viewing direction [m]
};

/// Projects a world position into a viewport of `width` x `height` pixels. Empty if the point
/// is behind the near plane (or, in an orthographic picture, beyond the far one). Points
/// outside the edges of the viewport are returned (with coordinates outside 0..width,
/// 0..height) so that callers can decide what to do with them.
[[nodiscard]] std::optional<ScreenPoint> project_to_screen(const OrbitCamera& camera, const Vec3& world, double width,
                                                           double height);

/// A line of sight: the points origin + t * direction.
struct Ray {
    Vec3 origin = Vec3::Zero();     ///< [m]
    Vec3 direction = Vec3::UnitX(); ///< unit vector, away from the viewer
};

/// The line of sight through the point (x, y) [pixels from the left and the top edge] of a
/// viewport of `width` x `height` pixels: what project_to_screen puts there. In perspective it
/// starts at the eye; in an orthographic picture in the plane through the eye, across the view.
[[nodiscard]] Ray sight_line(const OrbitCamera& camera, double x, double y, double width, double height);

/// A 4x4 matrix as the 16 floats a GPU expects, column after column.
using Matrix4f = std::array<float, 16>;

[[nodiscard]] Matrix4f to_gpu(const Mat4& matrix);

} // namespace stf::gfx
