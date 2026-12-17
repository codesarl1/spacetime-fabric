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

export module stf.view:shells;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.spacetime;
import :fabric;
import :settings;

export namespace stf::view {

/// What the shells in a picture show: what is needed to label them.
struct ShellLegend {
    /// One shell: the surface on which clocks run slow by this much.
    struct Shell {
        double slowing = 0.0;
        std::array<float, 3> color{}; ///< what it is drawn in: red, green, blue in non-linear sRGB
    };

    bool shown = false;
    std::vector<Shell> shells; ///< the outermost first: in rising order of the slowing
    /// The body in whose freely falling frame the field is taken, or -1 if it is the field of
    /// the simulation's own coordinates. In the first case slowings are differences from a
    /// clock falling with that body, far enough from it not to feel it.
    int local_to = -1;
    double radius = 0.0;         ///< of the ball the shells are drawn in [m]
    bool cut = false;            ///< they are cut open along the plane
    Vec3 normal = Vec3::UnitZ(); ///< of that plane
};

/// Everything worked out about the shells for one frame.
struct ShellPlan {
    /// A ball in which the shells were looked for on a grid of its own.
    struct Region {
        int body = -1;       ///< the body it is around, or -1: the whole view
        double radius = 0.0; ///< of the ball [m]
        ShellGrid grid;      ///< reaches a little further than the ball
        LevelSurfaces surfaces;
        std::vector<gfx::ShellPart> parts;
    };

    ShellPlan() = default;
    // What the renderer is given refers to this plan's own lists: one plan, one place.
    ShellPlan(const ShellPlan&) = delete;
    ShellPlan& operator=(const ShellPlan&) = delete;
    ShellPlan(ShellPlan&&) = default;
    ShellPlan& operator=(ShellPlan&&) = default;

    // The masses: those of the bodies that have any, where they are.
    std::vector<double> gm;
    Vec3Array positions;
    std::vector<double> radii;
    std::vector<std::size_t> bodies; ///< which body each of them is
    FieldTrend trend;                ///< what is taken off their field: see FieldFrame::local

    std::vector<double> levels;  ///< the clock slowing on each shell, rising
    std::vector<Region> regions; ///< the first is the whole view
    ShellLegend legend;

    /// The field the shells are surfaces of equal value of. Refers to this plan.
    [[nodiscard]] SlowingField field() const;
    /// What the renderer needs. Refers to this plan: use it while the plan is alive and unchanged.
    [[nodiscard]] gfx::ShellDescription description() const;

    gfx::ShellDescription layout;         ///< the same without the patches
    std::vector<gfx::ShellPatch> patches; ///< one for each region
};

/// Works out the shells for a view of the bodies at the positions in `shown`: in a ball
/// around the camera's focus whose size follows the camera's distance, the surfaces on which
/// clocks run slow by round amounts, from what is found at the ball's edge up to what is
/// found just outside the bodies as they are drawn. Around each body that is not at the
/// centre they are looked for again on a finer grid of its own. The field is the one the
/// sheet graphs (see FabricSettings::frame), with every body where it is; the plane the
/// shells are cut along and compared with is the sheet's.
[[nodiscard]] ShellPlan plan_shells(const ViewSettings& settings, std::span<const BodyInfo> bodies,
                                    std::span<const double> gm, const State& shown, const gfx::OrbitCamera& camera,
                                    std::uint32_t viewport_height);

/// The colour of shell number `index` of `count`, the outermost first: from blue, where
/// clocks run least slow, through green to a warm white.
[[nodiscard]] std::array<float, 3> shell_color(std::size_t index, std::size_t count);

} // namespace stf::view
