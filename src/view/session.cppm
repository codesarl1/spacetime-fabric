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
#include <memory>
#include <optional>
#include <span>

export module stf.view:session;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import :fabric;
import :scene;
import :section;
import :settings;
import :shells;

export namespace stf::view {

/// A running session: a simulation, the pacer that drives it from real time, and the camera
/// and settings it is viewed with. This is the application without its window; the user
/// interface reads and changes it, and a renderer draws what compose() returns.
class Session {
public:
    explicit Session(Scenario scenario, const SimulationOptions& options = {});

    /// Starts over with another scenario: a new simulation at its initial state, seen with the
    /// default view of it. The pause state is kept, and so is the time warp as a multiple of
    /// the pace that suits the scenario (suggest_pace): a pace set to twice what suits the Moon
    /// becomes twice what suits the pair of pulsars loaded next.
    void load(Scenario scenario, const SimulationOptions& options = {});
    /// Goes on with a changed version of the system: a new simulation at the initial state of
    /// `scenario`, under the law of gravity of the present one. If it has the same bodies
    /// (by their keys), the step and the pace stay, and so does the view: the camera, what it
    /// follows and every setting. Otherwise the step is the scenario's own, the pace is
    /// carried over as load() carries it, and the view is the default one, as after load().
    void change(Scenario scenario);
    /// Whether the system has been changed since it was loaded.
    [[nodiscard]] bool changed() const noexcept { return original_.has_value(); }
    /// Goes back to the scenario as it was loaded, from its start, as change() goes to another.
    void revert();

    [[nodiscard]] Simulation& simulation() noexcept { return *simulation_; }
    [[nodiscard]] const Simulation& simulation() const noexcept { return *simulation_; }
    [[nodiscard]] Pacer& pacer() noexcept { return pacer_; }
    [[nodiscard]] const Pacer& pacer() const noexcept { return pacer_; }
    [[nodiscard]] ViewSettings& settings() noexcept { return settings_; }
    [[nodiscard]] const ViewSettings& settings() const noexcept { return settings_; }
    [[nodiscard]] gfx::OrbitCamera& camera() noexcept { return camera_; }
    [[nodiscard]] const gfx::OrbitCamera& camera() const noexcept { return camera_; }

    /// Lets `real_seconds` of real time pass: the pacer steps the simulation as far as the
    /// time warp asks, the state to display is interpolated, and the camera moves with the
    /// body it follows.
    Pacer::Result update(double real_seconds);
    /// What the last update did.
    [[nodiscard]] const Pacer::Result& last_update() const noexcept { return last_update_; }

    /// The state on display: the simulation at display_time().
    [[nodiscard]] const State& shown() const noexcept { return shown_; }
    /// The instant on display [s since the scenario's epoch]; between the simulation's last two steps.
    [[nodiscard]] double display_time() const noexcept { return pacer_.display_time(); }
    /// The same as a Julian date (TDB).
    [[nodiscard]] double display_julian_date() const noexcept;

    /// Returns the simulation to its initial state. The view is kept.
    void restart();
    /// Makes the camera follow a body, or the barycentre, and look straight at it; its
    /// direction and distance are kept.
    void focus_on(int body);
    /// Moves the camera to where it shows every body, looking at the one it follows.
    void frame_all();
    /// Moves what the camera looks at so that the picture follows the mouse by (dx, dy) pixels
    /// of a viewport `viewport_height` pixels high: along the plane of the sheet, if the last
    /// picture had one (see pan_shift). The camera goes on following its body from there.
    void pan(double dx, double dy, double viewport_height);
    /// Looks straight at the followed body again.
    void recentre();
    /// Points the camera at what the settings say it follows, now: after settings() has been
    /// changed as a whole. (An update does the same.)
    void refocus();
    /// Turns the camera to look from there; see Outlook.
    void look_from(Outlook outlook) { view::look_from(camera_, outlook); }

    /// Composes the picture of the present state for a viewport of the given size [pixels].
    const gfx::SceneFrame& compose(std::uint32_t width, std::uint32_t height);
    /// The camera the last picture was drawn with. With the sheet shown it looks at where the
    /// sheet puts the focus, which is below the focus itself.
    [[nodiscard]] const gfx::OrbitCamera& drawn_camera() const noexcept { return composer_.camera(); }
    /// The scale of the sheet in the picture composed last.
    [[nodiscard]] const FabricLegend& legend() const noexcept { return composer_.legend(); }
    /// That sheet as it was worked out, if the picture had one.
    [[nodiscard]] const std::optional<SheetPlan>& sheet() const noexcept { return composer_.sheet(); }
    /// The cut through that sheet, if the settings asked for one (SectionSettings::shown).
    [[nodiscard]] const std::optional<SheetSection>& section() const noexcept { return composer_.section(); }
    /// Where the picture composed last drew a thing that is at `position`: on the sheet, if it had one.
    [[nodiscard]] Vec3 drawn_position(const Vec3& position) const { return composer_.drawn_position(position); }

    /// What the lattice in the picture composed last shows.
    [[nodiscard]] const LatticeLegend& lattice_legend() const noexcept { return composer_.lattice_legend(); }
    /// What the shells in the picture composed last show.
    [[nodiscard]] const ShellLegend& shell_legend() const noexcept { return composer_.shell_legend(); }
    [[nodiscard]] const TrailLegend& trail_legend() const noexcept { return composer_.trail_legend(); }
    /// Those shells as they were worked out, if the picture had any.
    [[nodiscard]] const std::optional<ShellPlan>& shells() const noexcept { return composer_.shells(); }
    /// How many times the shells have been worked out (they are kept while nothing changes).
    [[nodiscard]] std::size_t shells_worked_out() const noexcept { return composer_.shells_worked_out(); }
    /// Where each body is in the picture composed last.
    [[nodiscard]] std::span<const BodyMarker> markers() const noexcept { return composer_.markers(); }
    /// The body drawn at point (x, y) of the picture composed last, or within `reach` pixels
    /// of it; the nearest if there are several.
    [[nodiscard]] std::optional<std::size_t> body_at(double x, double y, double reach = 8.0) const;

private:
    void carry_on_with(Scenario scenario); // a new simulation, the view kept if the bodies are the same
    void refresh();

    std::unique_ptr<Simulation> simulation_;
    std::optional<Scenario> original_; // the scenario as loaded, once it has been changed
    Pacer pacer_;
    ViewSettings settings_;
    gfx::OrbitCamera camera_;
    State shown_;
    Pacer::Result last_update_;
    SceneComposer composer_;
    gfx::SceneFrame frame_;
};

} // namespace stf::view
