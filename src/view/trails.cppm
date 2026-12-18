// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.view:trails;

import stf.core;
import stf.gfx;
import stf.sim;
import :settings;
import :units;

// Trails coloured by a quantity: its value at each point of a body's path, and the colour
// scale it is read on.

export namespace stf::view {

/// What is to be said about a quantity trails can be coloured by.
struct TrailQuantity {
    TrailColor color;
    std::string_view key;     ///< as programs and the command line name it: "radial_speed"
    std::string_view name;    ///< as the interface lists it: "Speed"
    std::string_view meaning; ///< a sentence on what it shows
    std::string_view unit;    ///< SI, in plain letters: "m/s^2"; empty for a pure number
    bool from_a_body;         ///< it is measured from a body (or the barycentre); clock slowing is not
    bool two_sided;           ///< it has a sign that matters: read on a scale with zero in the middle
};

/// Every quantity, in the order in which the interface lists them (the body's own colour first).
[[nodiscard]] std::span<const TrailQuantity> trail_quantities() noexcept;
[[nodiscard]] const TrailQuantity& trail_quantity(TrailColor color) noexcept;
/// The quantity of that key, if there is one.
[[nodiscard]] const TrailQuantity* trail_quantity(std::string_view key) noexcept;

/// The value of `color`'s quantity for `body`, at an instant at which the bodies, of the given
/// GM [m^3/s^2], are at `position` with `velocity` (barycentric). It is measured from the body
/// numbered `from`, or from the barycentre if that is `barycenter`; see TrailColor for each.
/// Not a number for the body it is measured from, and for the body's colour.
///
/// Accelerations and energies go by Newton's law: the corrections of relativity to them are a
/// hundred-millionth part in the solar system, far below what a colour can show. Clock slowing
/// is the first-order relativistic rate of clock_rate_offsets, the body's own field left out.
[[nodiscard]] double trail_value(TrailColor color, std::span<const double> gm, std::span<const Vec3> position,
                                 std::span<const Vec3> velocity, std::size_t body, int from);

/// The quantity for `body`, measured from `from`, at each sample of `history`, oldest first
/// (`out` is resized to the number of samples). `gm` are the bodies' GM [m^3/s^2].
void quantity_series(const History& history, std::span<const double> gm, TrailColor color, std::size_t body, int from,
                     std::vector<double>& out);

/// A value of the quantity in words, with its unit: "1.02 km/s", "-0.393 MJ/kg".
[[nodiscard]] std::string describe_trail_value(TrailColor color, double value);

/// What the quantity measures, for the unit an axis of it is marked in: lengths, speeds,
/// accelerations, energies per kilogram; none for an eccentricity or a clock's slowing (a
/// fraction).
[[nodiscard]] Measure measure_of(TrailColor color) noexcept;

/// The colour of the scale at `along`, from 0 (lowest) to 1 (highest). A one-sided scale goes
/// from blue through green and yellow to red; a two-sided one from blue (negative: coming
/// closer) through grey (zero) to red (positive: going away), as light is shifted.
[[nodiscard]] gfx::Color trail_scale_color(double along, bool two_sided);

/// What the trails are coloured by in the picture composed last, for its legend.
struct TrailLegend {
    bool shown = false; ///< false while trails have their bodies' colours, or nothing is coloured
    TrailColor color = TrailColor::body;
    int measured_from = barycenter; ///< the body the quantity is measured from, or the barycentre
    int colored = every_body;       ///< whose trail is coloured, or every body's
    bool two_sided = false;
    double lowest = 0.0;  ///< the value at the bottom of the scale (blue)
    double highest = 0.0; ///< and at its top (red); a two-sided scale is as far below zero as above
    double least = 0.0;   ///< the smallest value along the coloured trails
    double most = 0.0;    ///< and the largest
};

} // namespace stf::view
