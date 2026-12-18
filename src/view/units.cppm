// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The units numbers are shown in, on the axes of the graphs and beside them: chosen for the
// size of the numbers, so that they need no powers of ten.

module;

#include <cstdint>
#include <string>
#include <string_view>

export module stf.view:units;

export namespace stf::view {

/// What a quantity measures, which decides the units it can be shown in.
enum class Measure : std::uint8_t {
    none,         ///< a pure number (a ratio, an eccentricity): shown as it is
    time,         ///< [s]: ns, µs, ms, s, min, hours, days, years, centuries
    length,       ///< [m]: Å, nm, µm, mm, m, km, light-seconds, million km, au, light-days, light-months, light-years
    angle,        ///< [arcsec]: µas, mas, arcsec, arcmin, degrees
    speed,        ///< [m/s]: nm/s to km/s
    acceleration, ///< [m/s²]: fm/s² to km/s²
    energy,       ///< [J], with the SI prefixes from quecto to quetta
    specific_energy,  ///< [J/kg], likewise
    momentum,         ///< [N·s], likewise
    angular_momentum, ///< [J·s], likewise
};

/// A unit to show values of a measure in.
struct Unit {
    /// how many of the measure's own units (those in brackets above) it is
    double size = 1.0;
    /// as written after a number: "ns", "light-days", "MJ"; empty for a pure number
    std::string_view name{};
};

/// The unit that values of `measure` reaching `largest` (in size) read best in: the largest
/// of which `largest` is at least one, or, for the astronomical unit and the distances light
/// travels in a second, a day, a month and a year, at least half of one. Numbers in it then
/// need no powers of ten, except beyond the largest unit and below the smallest. The
/// measure's own unit for 0 (or anything not a number).
[[nodiscard]] Unit unit_for(Measure measure, double largest);

/// A value in words, in the unit that reads best for it: "4.213 TJ", "-1.2 nm", "250 µas".
/// Up to four digits are significant.
[[nodiscard]] std::string describe(Measure measure, double value);

/// A number in a unit already chosen, as describe() writes it, unit and all.
[[nodiscard]] std::string describe(double value, const Unit& unit);

} // namespace stf::view
