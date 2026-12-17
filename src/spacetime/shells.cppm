// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

export module stf.spacetime:shells;

import stf.core;
import stf.kernels;
import :field;

export namespace stf {

// ---------------------------------------------------------------------------------------------
// Shells: the surfaces on which clocks run equally slow.
//
// The sheet graphs the slowing of clocks over one plane. In space the same quantity has
// surfaces of equal value. Around one body they are spheres, one inside the other like the
// layers of an onion: the well is there in every direction, and any plane through the body
// cuts the shells in the circles that are the contour lines of the well a sheet over that
// plane would show. Between two bodies the shells of each meet, at the place where their
// pulls balance, and from there outwards one shell holds both.
//
// What follows finds those surfaces: as triangles whose corners lie on the surface to
// rounding error. The one approximation is that between its corners a triangle is flat. That
// is sampling density (level of detail), not physics.
// ---------------------------------------------------------------------------------------------

/// A linear function of position: value + gradient . (point - about).
struct FieldTrend {
    Vec3 about = Vec3::Zero(); ///< [m]
    double value = 0.0;
    Vec3 gradient = Vec3::Zero(); ///< [1/m]
    [[nodiscard]] double at(const Vec3& point) const { return value + gradient.dot(point - about); }
};

/// The quantity the shells are surfaces of equal value of: the slowing of clocks at rest,
///
///   s(x) = sum_A GM_A / (c^2 |x - x_A|) - trend(x)
///
/// (inside a body with a radius, its part is that within a uniform sphere, as everywhere a
/// field is drawn). The trend is what an observer falling freely with one of the bodies
/// cannot feel of the others' field: its value and its slope where the body is. Without it,
/// s is the slowing itself, compared with a clock far from everything.
struct SlowingField {
    FieldSources sources{}; ///< velocities are not read
    FieldTrend trend{};
    double inverse_c2 = 1.0 / constants::c2;

    [[nodiscard]] double at(const Vec3& point) const;
    [[nodiscard]] Vec3 gradient(const Vec3& point) const; ///< [1/m]
};

/// Where surfaces are looked for, and how finely: a ball, divided into cells by spheres
/// around its centre, by cones around its axis and by half-planes through its axis (the
/// cells of spherical coordinates). The radii of the spheres grow in equal ratios, so that
/// everywhere the cells are as small compared with their distance from the centre: that
/// suits a field whose features are the smaller the nearer a body they are, around that body.
///
/// A surface is found where it passes through cells with neighbours all around; what is
/// found ends about half a cell short of the outermost sphere (and of the innermost, if
/// the cells do not reach the centre). Whoever wants surfaces up to a given distance asks
/// for a grid that reaches a cell or two further.
struct ShellGrid {
    Vec3 center = Vec3::Zero(); ///< [m]
    Vec3 axis = Vec3::UnitZ();  ///< unit vector: the poles of the grid are on it
    double inner_radius = 0.01; ///< of the innermost sphere [m]; more than zero
    double outer_radius = 1.0;  ///< of the outermost [m]; more than the inner
    /// Whether there are cells between the innermost sphere and the centre, so that the
    /// ball has no hole in the middle.
    bool to_center = true;
    std::uint32_t layers = 48;    ///< of cells between the innermost sphere and the outermost; at least 1
    std::uint32_t parallels = 24; ///< cells from pole to pole; at least 2
    std::uint32_t meridians = 48; ///< cells around the axis; at least 3

    /// The radius [m] of sphere number `sphere`, from 0 (the innermost) to `layers`.
    [[nodiscard]] double radius(std::uint32_t sphere) const;
};

/// Surfaces of equal value, as triangles.
struct LevelSurfaces {
    /// One surface: everything in the grid on which the field has one value. It may be in
    /// several pieces (one around each of two bodies, say).
    struct Surface {
        double level = 0.0;
        std::uint32_t first_vertex = 0; ///< its corners are these entries of `positions` and `normals`
        std::uint32_t vertex_count = 0;
        std::uint32_t first_index = 0; ///< and its triangles these entries of `triangles`
        std::uint32_t index_count = 0; ///< a multiple of three
    };

    std::vector<Vec3> positions; ///< [m]: each lies on its surface to rounding error
    /// Unit vectors square to the surface at each corner, towards where the value is less:
    /// outwards, around a body. From the field's gradient there, not from the triangles.
    std::vector<Vec3> normals;
    /// Three entries of `positions` to a triangle, counter-clockwise seen from where its
    /// corners' normals point.
    std::vector<std::uint32_t> triangles;
    std::vector<Surface> surfaces; ///< one for each level asked for, in the order asked
};

/// Finds the surfaces on which `field` has each of the values `levels`, in the cells of `grid`.
///
/// One corner is made in every cell a surface passes through, and moved onto the surface
/// along the field's gradient; corners of neighbouring cells are joined. So a piece of
/// surface smaller than a cell is not found, and two pieces closer than a cell may be joined
/// where they are closest. `kernels` selects the implementation that evaluates the field at
/// the corners of the cells; null means the active kernel set.
[[nodiscard]] LevelSurfaces level_surfaces(const SlowingField& field, const ShellGrid& grid,
                                           std::span<const double> levels, const kernels::KernelSet* kernels = nullptr);

/// Round values to draw shells at: those of 1, 1.5, 2, 3, 5 and 7 times the powers of ten
/// that lie between `lowest` and `highest` (both more than zero, neither included). If those
/// are more than `most`, fewer to the decade: 1, 2 and 5 times the powers of ten, then 1 and
/// 3 times, then the powers of ten, then every second, every third power, and so on.
///
/// Where `highest` is less than three times `lowest` those are few or none, and the values
/// are evenly spaced instead, as the marks of a ruler are: the whole multiples of 1, 2 or 5
/// times a power of ten that lie between the two, as close together as `most` allows.
///
/// In rising order. None if `lowest` is not more than zero, `highest` not more than
/// `lowest`, or `most` is zero.
[[nodiscard]] std::vector<double> round_levels(double lowest, double highest, std::size_t most);

} // namespace stf
