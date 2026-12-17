// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module stf.view:scale;

import stf.core;
import stf.gfx;

// What tells the size of things in the picture at a glance: a scale bar, the sizes of the
// squares of the sheet's grid, and lengths in words.

export namespace stf::view {

/// The largest of 1, 2 and 5 times a power of ten that is not larger than `length` (which is
/// positive): the round numbers scales are marked in.
[[nodiscard]] double round_length_below(double length);

/// A scale bar: a round length and how long it is in the picture.
struct ScaleBar {
    double length = 0.0; ///< [m]
    double pixels = 0.0; ///< as drawn; at the camera's distance, if the picture is in perspective
};

/// The longest round length that is at most `widest_pixels` long in a picture `viewport_height`
/// pixels high. In an orthographic picture it measures anything that lies across the view; in
/// perspective, what is as far away as the camera's focus.
[[nodiscard]] ScaleBar fit_scale_bar(const gfx::OrbitCamera& camera, double viewport_height, double widest_pixels);

/// A length in words, in the unit that reads best: "500 m", "20 000 km", "150 million km",
/// "1.5 billion km". Whole numbers have their digits in groups of three; up to four digits
/// are significant.
[[nodiscard]] std::string describe_length(double metres);

/// The same length in the units of astronomy, for putting beside the other: astronomical
/// units from a hundredth of one ("0.668 au"), and light-years as well from a thousandth of
/// one ("668 au, 0.0106 ly"). Empty for shorter lengths, which those units do not suit.
[[nodiscard]] std::string describe_length_in_au(double metres);

/// A unit to mark an axis in.
struct LengthUnit {
    double metres = 1.0;
    std::string_view name = "m";
};

/// The unit in which the marks along an axis `span` metres long read best: metres, kilometres,
/// thousands or millions of kilometres, or astronomical units from a twentieth of one. The
/// marks then are numbers up to a few thousand.
[[nodiscard]] LengthUnit axis_unit(double span);

/// The sizes of the squares of a sheet's grid, in words: of the small ones, between
/// neighbouring lines, and of the large ones between the brighter lines, which are ten small
/// ones to a side. In kilometres, with astronomical units and light-years beside them where
/// those suit: "1 million km", "100 million km  (0.668 au)".
struct GridSizes {
    std::string small;
    std::string large;
};
[[nodiscard]] GridSizes describe_grid(double spacing);

} // namespace stf::view
