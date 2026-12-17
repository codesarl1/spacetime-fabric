// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>
#include <span>
#include <vector>

export module stf.spacetime:fabric;

import stf.core;
import :field;

export namespace stf {

// ---------------------------------------------------------------------------------------------
// The sheet: the familiar picture of a rubber sheet with wells under the masses.
//
// What its depth shows is the slowing of clocks, s = w / c^2: the fraction by which a clock at
// rest at that place runs slow compared with one far away. This is the "curvature of time",
// the part of the geometry that makes slow bodies orbit; it is a graph of a real quantity,
// not a picture of the shape of space. In the solar system s is 1e-8 or less, so the graph
// needs a scale; the scale is always shown.
// ---------------------------------------------------------------------------------------------

/// How clock slowing is converted to depth.
enum class DepthTransform {
    linear,      ///< depth proportional to slowing: true proportions, small wells vanish
    logarithmic, ///< compressed: proportional for shallow wells, logarithmic for deep ones
};

/// The conversion between clock slowing (dimensionless) and depth of the sheet [m].
///
///   linear:       depth = depth_scale * (s - floor) / reference
///   logarithmic:  depth = depth_scale * ln(1 + (s - floor) / reference)
struct SheetMapping {
    DepthTransform transform = DepthTransform::logarithmic;
    double floor = 0.0;        ///< slowing drawn at depth zero (the shallowest place in view)
    double reference = 1.0e-9; ///< slowing above the floor at which the scale sets in; > 0
    double depth_scale = 1.0;  ///< [m]

    /// Depth [m] at which a place with the given clock slowing is drawn. Places shallower
    /// than the floor are drawn at depth zero.
    [[nodiscard]] double depth(double slowing) const;

    /// The inverse: the clock slowing shown at a depth >= 0. Used to label the scale.
    [[nodiscard]] double slowing(double depth) const;
};

/// A mapping that draws clock slowings from `min_slowing` to `max_slowing` at depths from 0 to
/// `max_depth` [m].
///
/// For the logarithmic transform, `dynamic_range` is the ratio between the deepest slowing and
/// the slowing at which compression sets in: 1000 shows three decades of wells clearly.
[[nodiscard]] SheetMapping fit_sheet_mapping(DepthTransform transform, double min_slowing, double max_slowing,
                                             double max_depth, double dynamic_range = 1000.0);

// ---------------------------------------------------------------------------------------------
// The lattice: a three-dimensional grid that shows the curvature of space.
//
// Around a mass there is more room than Euclid allows: the proper volume of a coordinate cell
// is larger than its coordinate volume by the fraction 3 gamma w / c^2. A lattice whose nodes
// are equally spaced in proper distance therefore looks denser near masses when drawn in
// coordinates. The displacement field below moves the nodes of a regular grid to do that:
//
//   div u = -exaggeration * 3 gamma w / c^2
//
// With exaggeration = 1 this is the real effect (parts in 1e8); the factor used is shown.
// ---------------------------------------------------------------------------------------------

/// Displacement [m] of the lattice node at `point`: the sum over the bodies of a radial
/// displacement towards each,
///
///   outside:  u = -A (1 - R^2 / (5 r^2)) n        A = exaggeration * 3 gamma GM / (2 c^2)
///   inside:   u = -A (r / R) (1 - r^2 / (5 R^2)) n
///
/// with n the unit vector away from the body and R its radius (zero for a point mass). It is
/// continuous, and zero at the centre of each body.
[[nodiscard]] Vec3 lattice_displacement(const FieldSources& sources, const Vec3& point, double exaggeration,
                                        PpnParameters ppn = {}, double inverse_c2 = 1.0 / constants::c2);

// ---------------------------------------------------------------------------------------------
// The lattice as it is drawn.
//
// The displacement above is the effect to first order: right for the real thing, where it is
// millimetres to kilometres. To be seen it has to be exaggerated until it is as large as the
// distances in the picture, and there a first-order formula would carry nodes through the
// body and out the other side. What follows is the same thing done exactly for one body.
//
// Take a lattice that is regular in flat space, centred on the body, and draw each node
// nearer the body, at the distance r at which the ball around the body holds as much
// (exaggerated) space as the ball out to the node, of radius rho, holds in flat space:
//
//   outside the body:  rho^3 = r^3 + 3 A (r^2 - R^2 / 5)        A = exaggeration * 3 gamma GM / (2 c^2)
//   inside it:         rho^3 = r^3 + 3 A (r^3 / R - r^5 / (5 R^3))
//
// (the proper volume of a ball of coordinate radius r, for a body of uniform density and
// radius R). Every cell of the lattice as drawn then holds the same amount of space, however
// large A is, and no two nodes are drawn at one place. Far from the body, or with A small,
// rho - r is the displacement above.
//
// For several bodies the lattice is drawn in by one body after another, the lightest first:
// each pulls in the lattice as the lighter ones have left it. Where the pulls are small, as
// the real ones are, that is the sum of them, in any order. Where they are not, it is still a
// lattice: every pull keeps nodes in their order, so cells are squeezed but never folded
// over, which adding strong pulls would do. Around each body its own law of equal volumes
// then holds for the lattice it was given; for the whole it holds to first order, and exactly
// around a body on its own. (Two bodies of the same mass are not treated quite alike: the
// difference is of second order in the pulls.)
// ---------------------------------------------------------------------------------------------

/// The amplitude A [m] of a body's pull on the lattice: exaggeration * 3 gamma GM / (2 c^2).
[[nodiscard]] double lattice_amplitude(double gm, double exaggeration, PpnParameters ppn = {},
                                       double inverse_c2 = 1.0 / constants::c2);

/// How much nearer a body a node of the lattice is drawn [m] than it is in the flat lattice:
/// rho - r for the node at the distance `flat_distance` = rho. Between zero (at the centre,
/// and for no amplitude) and the amplitude, which it approaches far away.
[[nodiscard]] double lattice_shift(double flat_distance, double amplitude, double body_radius = 0.0);

/// The same for the node that is drawn at the distance `distance` = r from the body.
[[nodiscard]] double lattice_shift_at(double distance, double amplitude, double body_radius = 0.0);

/// A body that pulls the lattice in.
struct LatticeBody {
    Vec3 position = Vec3::Zero(); ///< where the body is [m]
    double amplitude = 0.0;       ///< see lattice_amplitude [m]; zero or less: it does not pull
    double radius = 0.0;          ///< [m]; zero: a point mass
    /// 0 to 1: how much of its pull is applied. A body far outside a picture pulls all of it
    /// in almost evenly; with this it can be left out, gradually. The order in which bodies
    /// pull goes by the amplitude alone.
    double share = 1.0;
};

/// One body's turn at drawing the lattice in.
struct LatticePull {
    std::size_t body = 0;       ///< which one: an index into LatticeMap::bodies()
    Vec3 center = Vec3::Zero(); ///< the place it pulls towards, in the lattice as the lighter bodies left it [m]
    double amplitude = 0.0;     ///< what it pulls with: the body's amplitude times its share [m]
    double radius = 0.0;        ///< the body's radius [m]
};

/// A node on its way through the pulls: what one pull does to it.
struct LatticeStep {
    Vec3 offset = Vec3::Zero(); ///< the node relative to the pull's centre, when the pull's turn comes [m]
    double shift = 0.0;         ///< how far the pull then moves it towards that centre [m]
};

/// Where the nodes of a flat lattice are drawn among several bodies: x = P_1(P_2(... P_n(y)))
/// for the node at the place y of the flat lattice, where P_n is the pull of the lightest body,
///
///   P(y) = y - lattice_shift(|y - c|) * (y - c) / |y - c|
///
/// about its centre c. The centres are such that each body is drawn where it is.
class LatticeMap {
public:
    LatticeMap() = default;
    explicit LatticeMap(std::span<const LatticeBody> bodies);

    /// Where the node at `flat` is drawn.
    [[nodiscard]] Vec3 drawn(const Vec3& flat) const;

    /// The reverse: the place in the flat lattice of the node that is drawn at `position`.
    [[nodiscard]] Vec3 flat(const Vec3& position) const;

    [[nodiscard]] std::span<const LatticeBody> bodies() const noexcept { return bodies_; }

    /// The pulls in the order in which they are applied: the lightest body's first.
    [[nodiscard]] std::span<const LatticePull> pulls() const noexcept { return pulls_; }

    /// What each pull in turn does to the node at `flat`: one entry per pull, in their order.
    /// A renderer that draws the lattice around that node needs just this of it.
    [[nodiscard]] std::vector<LatticeStep> steps(const Vec3& flat) const;

private:
    std::vector<LatticeBody> bodies_;
    std::vector<LatticePull> pulls_;
};

} // namespace stf
