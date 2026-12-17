// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

export module stf.view:fabric;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.spacetime;
import :settings;

export namespace stf::view {

/// A range of clock slowing: what the scale of the sheet was fitted to.
struct SlowingRange {
    double lowest = 0.0;
    double highest = 0.0;
};

/// The scale of the sheet as drawn: what is needed to label it.
struct FabricLegend {
    bool shown = false;
    SheetMapping mapping; ///< between clock slowing and depth [m]
    /// The largest clock slowing on the sheet now: at the centre of a body, or at the horizon
    /// of a black hole.
    double deepest_slowing = 0.0;
    /// The depth of the deepest place a body is placed at [m]: what the scale is fitted to.
    /// It is the bottom of the well of a body large enough to see. One that is not is drawn
    /// as a dot, with the size of the dot for the bottom of its well; the bottom itself is
    /// then deeper and narrower than a pixel, and bottom_out_of_sight is set.
    double deepest = 0.0;
    bool at_horizon = false;          ///< the deepest place is the horizon of a black hole: clocks stand still
    bool bottom_out_of_sight = false; ///< see `deepest`
    double view_size = 1.0;           ///< what depths are compared with: the camera's distance [m]
    double grid_spacing = 0.0;        ///< between grid lines [m]; every tenth is a main one
    double sheet_radius = 0.0;        ///< [m]
    bool flat_grid = false;           ///< the flat grid is drawn with it: see FabricSettings::show_flat_grid
    Vec3 normal = Vec3::UnitZ();      ///< of the sheet's plane
    /// The body in whose freely falling frame the field is graphed, or `no_body` if it is the
    /// field of the simulation's own coordinates. In the first case slowings are differences
    /// from a clock falling with that body, far enough from it not to feel it.
    int local_to = -1;

    /// How much deeper the sheet is drawn than true proportion, for small changes around the
    /// given clock slowing. In true proportion a place where clocks run slow by the fraction s
    /// would lie s times the size of the view below the rest: in the solar system, a hundred
    /// millionth of the picture at most. Constant for the linear transform; for the
    /// logarithmic one largest at the level of the sheet and smaller in the wells.
    [[nodiscard]] double exaggeration(double slowing) const;
};

/// What the lattice in a picture shows: what is needed to label it.
struct LatticeLegend {
    bool shown = false;
    /// How many times harder than they do the bodies pull the lattice in. Zero if nothing
    /// pulls: no masses, or a theory of gravity in which space is flat.
    double exaggeration = 0.0;
    double gamma = 1.0;      ///< the PPN parameter the pull goes by: 1 in general relativity, 0 in Newton's gravity
    double spacing = 0.0;    ///< between neighbouring lines, in flat space [m]
    double radius = 0.0;     ///< of the lattice [m]
    int strongest = -1;      ///< the body whose pull as drawn is the largest, or -1 if none pulls
    double drawn_pull = 0.0; ///< that pull [m]: how much nearer that body the far nodes are drawn
    double real_pull = 0.0;  ///< and what it really is [m]
    int left_out = 0;        ///< how many bodies' pulls are left out, wholly or in part (FieldFrame::local)
    LatticeColor color = LatticeColor::curvature;
    double lowest = 0.0;  ///< the coloured quantity where the lines are dimmest: clock slowing or tidal field [1/s^2]
    double highest = 0.0; ///< and where they are brightest
};

/// Everything worked out about the lattice for one frame.
struct LatticePlan {
    std::vector<gfx::LatticeSource> sources; ///< the bodies, in the order in which they pull
    LatticeLegend legend;
    /// What the renderer needs. Refers to `sources`: use it while this plan is alive and unchanged.
    [[nodiscard]] gfx::LatticeDescription description() const;
    gfx::LatticeDescription layout; ///< the same without the sources
};

/// Works out the lattice for a view of the bodies at the positions in `shown`: a ball around
/// the camera's focus whose size and spacing follow the camera's distance, drawn in by the
/// bodies as hard as suits the view (see FabricSettings::lattice_strength), and the scale of
/// its colours from what is found in it. `gamma` is the PPN parameter of the theory of
/// gravity being simulated; zero for Newton's, in which space is flat and nothing is drawn in.
[[nodiscard]] LatticePlan plan_lattice(const ViewSettings& settings, std::span<const BodyInfo> bodies,
                                       std::span<const double> gm, const State& shown, const gfx::OrbitCamera& camera,
                                       std::uint32_t viewport_height, double gamma = 1.0);

/// The plane a sheet lies in.
struct SheetAxes {
    Vec3 normal = Vec3::UnitZ(); ///< unit normal: "up"; depth is drawn the other way
    Vec3 axis_u = Vec3::UnitX(); ///< unit vectors in the plane, at right angles to each other and to
    Vec3 axis_v = Vec3::UnitY(); ///< the normal, right-handed: axis_u x axis_v is the normal
    /// A point the plane goes through, where the settings say so (a body); otherwise it goes
    /// through whatever the camera looks at.
    std::optional<Vec3> through;
};

/// The plane the settings ask for, for bodies at the positions in `shown`. Where the settings
/// name bodies that do not exist, or two in the same place, it is the ecliptic.
[[nodiscard]] SheetAxes sheet_axes(const FabricSettings& settings, const State& shown);

/// The ground for the camera of a view (gfx::OrbitCamera::ground): the axes of the sheet's
/// plane where a sheet is drawn, or the shells that are cut along that plane, so that the
/// views from above and from the side are above and beside it; the ecliptic's otherwise.
[[nodiscard]] Mat3 view_ground(const ViewSettings& settings, const State& shown);

/// Everything worked out about the sheet for one frame.
struct SheetPlan {
    std::vector<gfx::SheetSource> sources; ///< the masses, where the sheet takes them to be
    std::vector<std::size_t> bodies;       ///< which body each of them is
    SlowingRange fitted;                   ///< the range of clock slowing found on the sheet
    FabricLegend legend;

    /// What the renderer needs. Refers to `sources`: use it while this plan is alive and unchanged.
    [[nodiscard]] gfx::SheetDescription description() const;

    gfx::SheetDescription layout; ///< the same without the sources
};

/// Works out the sheet for a view of the bodies at the positions in `shown`: its plane through
/// the camera's focus, its size and level of detail from the camera's distance, and its scale
/// from the range of clock slowing found on it (or from `held`, if given). The body the
/// camera follows (settings.focus_body) is the one FieldFrame::local refers to; the size
/// bodies are drawn with decides how far down their wells things are placed.
[[nodiscard]] SheetPlan plan_sheet(const ViewSettings& settings, std::span<const BodyInfo> bodies,
                                   std::span<const double> gm, const State& shown, const gfx::OrbitCamera& camera,
                                   std::uint32_t viewport_height,
                                   const std::optional<SlowingRange>& held = std::nullopt);

} // namespace stf::view
