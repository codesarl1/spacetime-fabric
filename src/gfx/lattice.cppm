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

export module stf.gfx:lattice;

import stf.core;

// The lattice: a grid of lines in three dimensions, regular in flat space and drawn in towards
// the masses by as much as there is more space around them than flat space has (see LatticeMap
// in stf.spacetime, which defines where its nodes are drawn; a test holds the renderer to it).
// This file holds what a renderer needs to draw it.
//
// As with the sheet, the rule is evaluated exactly at every point of every line; the one
// approximation is that lines are drawn as short straight pieces. That is sampling density
// (level of detail), not physics.

export namespace stf::gfx {

/// The most bodies a lattice takes into account; with more, the heaviest are used.
inline constexpr std::size_t max_lattice_sources = 16;

/// A body that shapes the lattice: by pulling it in, and by what it adds to the quantity the
/// lines are coloured by.
struct LatticeSource {
    /// The pull (see LatticePull in stf.spacetime). The sources are given in the order in
    /// which they pull, and each pull is described by where the centre of the lattice is when
    /// its turn comes, relative to the place it pulls towards [m]; with the amplitude and the
    /// body's radius that is all the renderer needs, and it keeps the numbers near the
    /// picture's centre small and exact.
    Vec3 center_offset = Vec3::Zero();
    double amplitude = 0.0; ///< [m]; zero: this body does not pull
    double radius = 0.0;    ///< of the body [m]; zero: a point mass
    /// How far the pull moves the centre of the lattice [m]: lattice_shift for the length of
    /// `center_offset`. Worked out in double precision by whoever describes the lattice.
    double center_shift = 0.0;

    Vec3 position = Vec3::Zero(); ///< where the body is [m], world coordinates: for the colouring
    /// GM / c^2 [m]: what the body adds to the coloured quantity goes by this. (Less than the
    /// body's own, if part of its field is to be left out of the colours.)
    double gm_over_c2 = 0.0;
};

/// What the lines of the lattice are coloured by.
enum class LatticeColoring : std::uint32_t {
    /// How strongly spacetime is curved: the size of the tidal field, sqrt(E_ij E_ij) [1/s^2],
    /// where E_ij = -d^2 w / dx_i dx_j is what stretches and squeezes a freely falling thing.
    /// For one body it is sqrt(6) GM / r^3. Unlike the potential it cannot be made to vanish
    /// by falling freely: it is the curvature itself (the Riemann tensor's R_0i0j = E_ij / c^2).
    curvature = 0,
    slowing = 1, ///< how much clocks run slow: the sum of GM / (c^2 r), as on the sheet
};

/// The lattice to draw, in world coordinates and double precision.
struct LatticeDescription {
    Vec3 center = Vec3::Zero(); ///< where the node at the centre of the lattice is drawn [m]
    /// The lattice is a ball of this radius [m] in flat space; it fades out towards its edge.
    double radius = 1.0;
    /// Distance between neighbouring lines in flat space [m]. Lines run along the three axes
    /// of the coordinates through the nodes at whole multiples of the spacing from the centre.
    double spacing = 1.0;
    /// 0 to 1: how strongly the lines through nodes at odd multiples are drawn. The others
    /// are those that remain when the spacing doubles.
    double fine_strength = 1.0;
    std::uint32_t subdivisions = 8;         ///< straight pieces each line is drawn in between two nodes
    std::span<const LatticeSource> sources; ///< in the order in which they pull: the lightest first

    // Colour: bright where the quantity is large. The brightness is
    // ln(1 + max(0, value - floor) / reference) / ln(1 + (top - floor) / reference), at most 1.
    // (Besides that, lines are drawn fainter towards the edge of the ball and on its far
    // side, to keep the picture readable; that says nothing about the field.)
    LatticeColoring coloring = LatticeColoring::curvature;
    double color_floor = 0.0;
    double color_reference = 1.0;
    double color_top = 1.0;

    double opacity = 0.7;    ///< 0 to 1
    double line_width = 1.2; ///< [pixels]
};

/// The quantity the lattice described is coloured by, at a point: clock slowing
/// (dimensionless) or tidal curvature [1/s^2]. Inside a body, that within a uniform sphere.
[[nodiscard]] double lattice_field(const LatticeDescription& lattice, const Vec3& point);

/// How bright (0 to 1) the lattice described draws a place where that quantity has the given value.
[[nodiscard]] double lattice_brightness(const LatticeDescription& lattice, double value);

/// How many lines there are each side of the centre along each axis, and how many straight
/// pieces each line is drawn in. Lines are 2 * lines_each_side spacings long.
struct LatticeCounts {
    std::uint32_t lines_each_side = 0;
    std::uint32_t pieces = 0;
    /// The number of pieces in all: three directions, (2 n + 1)^2 lines in each.
    [[nodiscard]] std::uint32_t instances() const {
        const std::uint32_t across = 2 * lines_each_side + 1;
        return 3 * across * across * pieces;
    }
};
[[nodiscard]] LatticeCounts lattice_counts(const LatticeDescription& lattice);

// --- What the GPU receives ---------------------------------------------------------------------

/// The lattice as a renderer receives it: lengths in units of the lattice's radius, places
/// relative to its centre. How the numbers are to be combined is spelled out in
/// tests/gfx/test_lattice.cpp (`shader_node`), which checks that single precision suffices.
struct LatticeFrame {
    struct Source {
        std::array<float, 3> center_offset{};
        float amplitude = 0.0F;
        float radius = 0.0F;
        float center_shift = 0.0F;
        std::array<float, 3> place{}; ///< the body relative to where the centre of the lattice is drawn
        /// What the body adds to the coloured quantity at distance 1, over the top of the
        /// colour scale: GM / (c^2 radius) for clock slowing, GM / radius^3 for curvature.
        float weight = 0.0F;
    };

    bool enabled = false;
    std::array<float, 3> center{}; ///< relative to the eye, world axes [m]
    float radius = 0.0F;           ///< [m]
    float spacing = 0.0F;
    float fine_strength = 1.0F;
    float opacity = 1.0F;
    float line_width = 1.0F; ///< [pixels]
    LatticeCounts counts;
    LatticeColoring coloring = LatticeColoring::curvature;
    float color_floor = 0.0F;     ///< over the top of the colour scale
    float color_reference = 1.0F; ///< likewise
    float color_scale = 1.0F;     ///< 1 / ln(1 + (top - floor) / reference)
    std::uint32_t source_count = 0;
    std::array<Source, max_lattice_sources> sources{};
};

} // namespace stf::gfx
