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
#include <optional>
#include <span>
#include <string_view>
#include <vector>

export module stf.view:scene;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import :fabric;
import :section;
import :settings;
import :shells;
import :trails;

export namespace stf::view {

/// Where a body ended up in the picture, for labels and for picking with the mouse.
struct BodyMarker {
    std::size_t body = 0;
    bool in_front = false;      ///< false if the body is behind the camera (the rest is then meaningless)
    gfx::ScreenPoint screen;    ///< position in the picture [pixels] and range [m]
    double radius_pixels = 0.0; ///< radius as drawn
    bool is_marker = false;     ///< drawn larger than true size so that it stays visible
};

/// Composes pictures of a simulation. Keeps working memory between frames; one per viewport.
class SceneComposer {
public:
    /// Fills `frame` with the bodies of `simulation` at the positions in `shown` (the state to
    /// display, usually interpolated to `display_time`) and with their trails up to that time.
    ///
    /// With the sheet shown, bodies and trails are drawn on it: each where the sheet's surface
    /// is under (or over) its true place. The camera then looks at where its focus is drawn.
    /// With the lattice or the shells shown instead, everything is where it is and they are
    /// around the camera's focus.
    void compose(const Simulation& simulation, const State& shown, double display_time, const gfx::OrbitCamera& camera,
                 const ViewSettings& settings, std::uint32_t width, std::uint32_t height, gfx::SceneFrame& frame);

    /// One entry per body, in order, for the picture composed last.
    [[nodiscard]] std::span<const BodyMarker> markers() const noexcept { return markers_; }
    /// The camera the last picture was drawn with: the one given, looking at where its focus was drawn.
    [[nodiscard]] const gfx::OrbitCamera& camera() const noexcept { return camera_; }
    /// The scale of the sheet in the last picture; `shown` is false if there was no sheet.
    [[nodiscard]] const FabricLegend& legend() const noexcept { return legend_; }

    /// What the lattice in the last picture showed; `shown` is false if there was none.
    [[nodiscard]] const LatticeLegend& lattice_legend() const noexcept { return lattice_legend_; }
    /// What the shells in the last picture showed; `shown` is false if there were none.
    [[nodiscard]] const ShellLegend& shell_legend() const noexcept { return shell_legend_; }
    /// What the trails were coloured by in the last picture; `shown` is false if by their bodies.
    [[nodiscard]] const TrailLegend& trail_legend() const noexcept { return trail_legend_; }
    /// Those shells as they were worked out, if the picture had any: the surfaces themselves,
    /// for whoever wants to draw them another way.
    [[nodiscard]] const std::optional<ShellPlan>& shells() const noexcept { return shells_; }
    /// How many times the shells have been worked out. They are kept from one picture to
    /// the next while nothing they depend on changes: looking around a paused scene costs
    /// nothing.
    [[nodiscard]] std::size_t shells_worked_out() const noexcept { return shells_worked_out_; }
    /// Where the last picture drew a thing that is at `position`: on the sheet, if there was one.
    [[nodiscard]] Vec3 drawn_position(const Vec3& position) const;
    /// The sheet of the last picture as it was worked out, if there was one.
    [[nodiscard]] const std::optional<SheetPlan>& sheet() const noexcept { return sheet_; }
    /// The cut through it, if the settings asked for one and there was a sheet to cut.
    [[nodiscard]] const std::optional<SheetSection>& section() const noexcept { return section_; }

private:
    // Works out the quantity the trails are coloured by along them, and its scale.
    void color_trails(const Simulation& simulation, const State& shown, std::size_t samples,
                      const ViewSettings& settings);

    Vec3Array trail_;
    std::vector<BodyMarker> markers_;
    gfx::OrbitCamera camera_;
    FabricLegend legend_;
    LatticeLegend lattice_legend_;
    ShellLegend shell_legend_;
    TrailLegend trail_legend_;
    std::vector<std::vector<double>> trail_values_; // of the quantity, at each point of each trail
    std::vector<gfx::Color> trail_colors_;
    std::vector<Vec3> sample_position_, sample_velocity_; // all bodies at one sample of the history
    // The shells and what they were worked out for: they are kept from picture to picture
    // while none of that changes (a paused scene, looked at from all sides).
    struct ShellInputs {
        FabricSettings fabric;
        int focus_body = 0;
        double body_scale = 0.0;
        double min_body_pixels = 0.0;
        Vec3 focus = Vec3::Zero();
        double metres_per_pixel = 0.0;
        double distance = 0.0;
        std::vector<double> gm;
        std::vector<double> radii;
        std::vector<double> x, y, z;
        [[nodiscard]] bool operator==(const ShellInputs&) const = default;
    };
    std::optional<ShellPlan> shells_;
    ShellInputs shell_inputs_;
    std::size_t shells_worked_out_ = 0;
    std::optional<SheetPlan> sheet_;
    std::optional<SheetSection> section_;
    Vec3Array cut_line_;
    Vec3Array stem_;
    std::optional<SlowingRange> held_range_;
};

/// The point the camera should look at: the position of the focus body in `shown` (or the
/// origin), and from there as far as the view has been panned.
[[nodiscard]] Vec3 focus_position(const State& shown, const ViewSettings& settings);

/// A direction to look from, with the kind of picture that goes with it. "The plane" is the
/// camera's ground: the ecliptic, or the plane of the sheet where that is laid through bodies.
enum class Outlook {
    oblique,   ///< in perspective, from 30 degrees above the plane: how a scenario is first seen
    above,     ///< orthographic, straight down on the plane: a plan
    side,      ///< orthographic, along the plane: an elevation, the sheet seen edge-on
    isometric, ///< orthographic, from where the plane's two axes and its normal look equally long
};

/// Turns the camera to look from there. Its focus and distance are kept, and so is the side
/// it looks from: the yaw (for the isometric view, the nearest of the four that qualify).
void look_from(gfx::OrbitCamera& camera, Outlook outlook);

/// How far to move what the camera looks at [m] for the picture to follow the mouse by
/// (dx, dy) pixels, to the right and downwards, in a viewport `viewport_height` pixels high.
/// With `plane_normal` (a unit vector) the focus stays in the plane with that normal, as when
/// a map is dragged: what is under the mouse stays under it, except that in a view nearly
/// along the plane the focus moves five times the mouse's distance at most. Without it the
/// focus moves across the view. Exact for what is as far away as the focus.
[[nodiscard]] Vec3 pan_shift(const gfx::OrbitCamera& camera, double dx, double dy, double viewport_height,
                             const std::optional<Vec3>& plane_normal = std::nullopt);

/// A camera placed to show the whole of `state` around the focus body: every body is in the
/// picture, seen from 30 degrees above the plane of the coordinates. With `framed` not zero,
/// only that many bodies, counted from the first, are sure to be (Scenario::framed).
[[nodiscard]] gfx::OrbitCamera frame_bodies(const State& state, const ViewSettings& settings, std::size_t framed = 0);

/// The index of the body with the given key ("sun", "earth", ...) in the scenario, or `barycenter`.
[[nodiscard]] int find_body_index(const Scenario& scenario, std::string_view key);

/// Settings suited to a scenario: focus on the body everything else orbits (the heaviest).
[[nodiscard]] ViewSettings default_settings(const Scenario& scenario);

} // namespace stf::view
