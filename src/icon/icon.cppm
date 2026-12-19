// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

export module stf.icon;

// The program's icon: a square lattice drawn in toward a body at its centre, the way the
// lattice view of the fabric draws space in around a mass. It is drawn here, at whatever size
// is wanted, instead of being kept as image files: every picture of it is made from the same
// lines, and so is the drawing of it in the documentation (docs/icon.svg).

export namespace stf::icon {

/// How much room is left around the icon's rounded square.
enum class Fit {
    edge,  ///< almost none, a thirty-second of the width on each side: for Windows and Linux
    macos, ///< Apple's grid for app icons: the square is 824 of 1024 pixels wide, centred
};

/// A picture: rows from the top, four bytes to a pixel (red, green, blue, alpha), the colour
/// not multiplied by the alpha.
struct Image {
    int size = 0; ///< width and height [pixels]
    std::vector<std::uint8_t> rgba;
};

/// The smallest and the largest size the icon is drawn at [pixels].
inline constexpr int smallest = 16;
inline constexpr int largest = 4096;

/// Below this size the icon is drawn with four lines each way, thick enough to show there;
/// from it with six, and from `full_detail_from` with nine, as fine as in the SVG [pixels].
inline constexpr int simple_below = 48;
inline constexpr int full_detail_from = 128;

/// The sizes a Windows .ico of the program holds: those Windows shows icons at.
inline constexpr std::array<int, 8> windows_sizes{16, 20, 24, 32, 40, 48, 64, 256};

/// The sizes Linux desktops look for icons at (as PNG files; they also take the SVG).
inline constexpr std::array<int, 8> linux_sizes{16, 24, 32, 48, 64, 128, 256, 512};

/// The icon, `size` pixels square (from `smallest` to `largest`; other sizes throw
/// std::invalid_argument). Lines are drawn at least a pixel wide.
[[nodiscard]] Image draw(int size, Fit fit = Fit::edge);

/// The icon as an SVG drawing 1024 units square, with the lines of the larger sizes.
[[nodiscard]] std::string svg(Fit fit = Fit::edge);

/// `image` as a PNG file.
[[nodiscard]] std::vector<std::uint8_t> png(const Image& image);

/// A Windows .ico file that holds each of `images` as a PNG. Each must be at most 256 pixels
/// square (others throw std::invalid_argument).
[[nodiscard]] std::vector<std::uint8_t> ico(std::span<const Image> images);

} // namespace stf::icon
