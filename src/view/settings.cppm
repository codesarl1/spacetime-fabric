// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>

export module stf.view:settings;

import stf.core;
import stf.spacetime;

// How the scene is presented: every choice the user can make about the view. None of it
// changes the physics.

export namespace stf::view {

/// The plane the sheet is drawn over.
enum class SheetPlane {
    ecliptic,   ///< the x-y plane of the coordinates (the ecliptic of J2000), through the camera's focus
    two_bodies, ///< through two chosen bodies, and otherwise as close to the ecliptic as that allows
    /// Through the first of two chosen bodies, square to the line from it to the second: the
    /// second is then straight above the first, as far above the plane as the two are apart.
    /// Any plane through a body shows the same well of that body; this one makes the point.
    across_two_bodies,
};

/// The form the fabric is drawn in.
enum class FabricForm {
    none,
    /// A sheet over one plane, pushed down where clocks run slow: the familiar picture. It
    /// graphs the curvature of time, which is what makes things fall and orbit.
    sheet,
    /// A grid of lines through the space around the bodies, drawn in towards them by as much
    /// as there is more space there than flat space has. It shows the curvature of space.
    lattice,
    /// The surfaces through space on which clocks run equally slow: what the sheet graphs
    /// over one plane, in all three dimensions. Around a body they are shells, one inside
    /// the other; the sheet's contour lines are where they cross its plane.
    shells,
};

/// What the lines of the lattice are coloured by.
enum class LatticeColor {
    curvature,     ///< how strongly spacetime is curved there: the size of the tidal field
    clock_slowing, ///< how much clocks run slow there, as the depth of the sheet shows
};

/// What the trails are coloured by: each body's own colour, or a quantity at each point of
/// its path, read on a colour scale. The quantities that involve another body are measured
/// from the one chosen (ViewSettings::trail_measured_from), or from the barycentre.
enum class TrailColor {
    body,             ///< the body's own colour
    distance,         ///< from the body measured from [m]
    speed,            ///< relative to it [m/s]
    radial_speed,     ///< towards (negative) or away from it (positive) [m/s]
    acceleration,     ///< by gravity, relative to it (Newton's law) [m/s^2]
    kinetic_energy,   ///< v^2/2 relative to it, per kilogram of the body [J/kg]
    potential_energy, ///< -GM/r of that body, or of all the others from the barycentre, per kilogram [J/kg]
    orbital_energy,   ///< the two together: negative while the body is bound to it [J/kg]
    eccentricity,     ///< of the orbit around it through the body's position and velocity: 0 a circle, 1 a parabola
    clock_slowing,    ///< how much slower than coordinate time the body's clock runs (motion and gravity)
};

/// Whose view of the field the sheet graphs.
enum class FieldFrame {
    /// The field as it is in the coordinates of the simulation, at rest with the barycentre:
    /// the clock slowing due to every body, whole.
    barycentric,
    /// The field as an observer falling freely with the body the camera follows finds it.
    /// That observer cannot feel the part of the other bodies' field that is the same all
    /// over the neighbourhood: its value at the body and its slope there (the pull that makes
    /// the body and the observer fall together). What is left of the other bodies is how their
    /// field differs across the neighbourhood: the tide. This is the potential of the IAU's
    /// local reference systems (Resolution B1.3 of 2000; Soffel et al. 2003, section 3.2);
    /// near the Earth it is what the rate of clocks on the ground is reckoned from.
    local,
};

/// How the fabric is presented. None of it changes the physics: it chooses the slice of the
/// field that is graphed and the scale of the graph.
struct FabricSettings {
    FabricForm form = FabricForm::sheet;
    /// For the sheet, see FieldFrame. For the lattice the same idea in its own terms: with
    /// `local`, a body far outside the lattice, which pulls all of it in almost alike (a
    /// shift, an even squeeze and an even bend, and a tide far too small to see), is left
    /// out, and comes in gradually as the view widens to reach it.
    FieldFrame frame = FieldFrame::local;
    SheetPlane plane = SheetPlane::ecliptic;
    int plane_body_a = 0; ///< the two bodies for SheetPlane::two_bodies and across_two_bodies
    int plane_body_b = 1;
    /// Bodies are rarely all in one plane. true: each is shown at its foot in the plane, with
    /// its well under it, like a map (distances across the plane are true, heights above it
    /// are dropped). false: a true slice; bodies off the plane float above it or hang below,
    /// and dent it only as much as they slow clocks down in the plane itself.
    bool flatten = true;
    DepthTransform transform = DepthTransform::logarithmic;
    double dynamic_range = 1000.0; ///< for the logarithmic transform: see fit_sheet_mapping
    /// Depth of the deepest well, as a fraction of the camera's distance. Deep wells are
    /// narrow at the bottom, and seen from the side their near wall hides the body in them;
    /// an eighth keeps most bodies in sight from 30 degrees above the plane.
    double depth = 0.125;
    double extent = 3.0; ///< radius of the sheet, as a multiple of the camera's distance
    /// true: the scale is fitted to what is in view every frame. false: the range of clock
    /// slowing fitted last is kept, so that changes in the field show as changes in depth.
    bool auto_range = true;
    int detail = 1; ///< how finely the surface is sampled: 0 coarse, 1 medium, 2 fine
    bool show_grid = true;
    /// Draw, faintly, the same grid lines in the plane itself as well: the sheet as it would
    /// lie with no well in it (the level its depth is measured from), to compare the sheet
    /// with. Each of its lines is straight above the line of the sheet that it becomes.
    bool show_flat_grid = true;
    double opacity = 0.8; ///< of the surface between the grid lines; below 1 bodies show through it

    // The lattice.
    double lattice_extent = 0.5; ///< radius of the lattice, as a multiple of the camera's distance
    /// How hard the bodies pull the lattice in, as a multiple of what is fitted to the view:
    /// at 1, the body that pulls hardest in the picture draws the lattice in by about one
    /// cell, and no body pulls in more than half of its distance from the centre.
    double lattice_strength = 1.0;
    LatticeColor lattice_color = LatticeColor::curvature;
    double lattice_opacity = 0.85;

    // The shells. Their field is the sheet's (see `frame`) and their plane is the sheet's.
    double shell_extent = 1.0; ///< radius of the ball they are drawn in, as a multiple of the camera's distance
    /// How many shells at most. They are drawn at round amounts of clock slowing, as many as
    /// fit between what is found at the edge of the ball and just outside the bodies.
    int shell_count = 7;
    /// Leave out what is above the plane, to see inside: the cut edges are the contour lines
    /// of the sheet over that plane.
    bool shell_cut = false;
    double shell_opacity = 0.5; ///< how bright they are drawn, from 0 to 1

    [[nodiscard]] bool operator==(const FabricSettings&) const = default;
};

/// A cut through the sheet, to look at in profile: its depth along a straight line in its
/// plane. See cut_sheet.
struct SectionSettings {
    bool shown = false; ///< work the cut out with every picture, and draw its line on the sheet
    int body_a = -1;    ///< it starts at the foot of this body in the plane
    int body_b = -1;    ///< and runs through the foot of this one
    /// Work the sheet out along the cut a second time without this body, to compare: the
    /// difference is what the body does to the sheet. -1: not asked for.
    int without = -1;
};

/// The range a setting is kept to, whoever sets it.
struct Range {
    double least;
    double most;
};

/// The ranges of the settings that have one. The sliders of the interface go by these, and
/// so do the commands of stf.control (whose schemas a test holds to them): what a person can
/// set and what a program can set are the same.
namespace limits {
inline constexpr Range body_scale{1.0, 1000.0};    ///< times the true radius
inline constexpr Range min_body_pixels{0.0, 10.0}; ///< [pixels]
inline constexpr Range trail_fade{0.0, 1.0};
inline constexpr Range line_width{1.0, 5.0};       ///< [pixels]
inline constexpr Range dynamic_range{10.0, 1.0e6}; ///< of the sheet's logarithmic depth
inline constexpr Range depth{0.0, 1.0};            ///< of the sheet, in viewing distances
inline constexpr Range detail{0.0, 2.0};           ///< coarse, medium, fine
inline constexpr Range opacity{0.0, 1.0};          ///< of the sheet, the lattice and the shells
inline constexpr Range lattice_extent{0.1, 1.5};   ///< in viewing distances
inline constexpr Range lattice_strength{0.0, 4.0}; ///< of the fitted pull
inline constexpr Range shell_extent{0.25, 3.0};    ///< in viewing distances
inline constexpr Range shell_count{1.0, 12.0};
inline constexpr Range ppn{0.0, 2.0};         ///< beta and gamma
inline constexpr Range time_warp{1.0, 1.0e9}; ///< its size [simulated s per real s], either way
} // namespace limits

/// "No body": the barycentre of the system (the origin of the coordinates) instead.
inline constexpr int barycenter = -1;

/// "Not one body": the trails of every body are coloured by the quantity.
inline constexpr int every_body = -1;

/// How the scene is presented.
struct ViewSettings {
    int focus_body = 0; ///< the body the camera follows, or `barycenter`
    /// Where the camera looks, from the body it follows [m]: zero until the view is panned.
    /// The camera goes on following the body, looking this far beside it.
    Vec3 focus_offset = Vec3::Zero();
    double body_scale = 1.0;      ///< bodies are drawn this many times their true radius
    double min_body_pixels = 3.0; ///< bodies smaller than this on screen become markers of this radius
    bool show_trails = true;
    int trail_frame = barycenter; ///< trails show motion relative to this body, or to the barycentre
    float trail_fade = 0.1F;      ///< opacity of a trail's oldest end relative to its newest
    TrailColor trail_color = TrailColor::body;
    int trail_measured_from = barycenter; ///< the body the coloured quantity is measured from, or the barycentre
    int trail_colored = every_body;       ///< whose trail is coloured by it: one body's, or every body's
    float line_width = 1.5F;              ///< [pixels]
    FabricSettings fabric;
    SectionSettings section;
    /// The orbit the diagnostics plot: of this body around that one; -1 for none.
    int orbit_body = -1;
    int orbit_around = -1;
};

} // namespace stf::view
