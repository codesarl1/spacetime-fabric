// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <vector>

module stf.view;

import stf.core;
import stf.gfx;

namespace stf::view {

namespace {

// A number to three or four significant digits without an exponent: whole and in groups of
// three digits from a thousand ("20 000"), otherwise as short as it goes ("1.5", "149.6").
std::string in_digits(double value, int significant) {
    const double size = std::abs(value);
    if (size < 1000.0) {
        return std::format("{:.{}g}", value, significant);
    }
    // Rounded to that many digits, then written out whole.
    const double unit = std::pow(10.0, std::floor(std::log10(size)) + 1.0 - significant);
    const double rounded = std::round(value / unit) * unit;
    const std::string digits = std::format("{:.0f}", std::abs(rounded));
    std::string grouped = rounded < 0.0 ? "-" : "";
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) {
            grouped += ' ';
        }
        grouped += digits[i];
    }
    return grouped;
}

// The value rounded to so many significant digits, so that the unit is chosen for the number
// as it will be written: 999.96 m is "1 km", not "1000 m".
double rounded_to(double value, int significant) {
    if (value == 0.0 || !std::isfinite(value)) {
        return value;
    }
    const double unit = std::pow(10.0, std::floor(std::log10(std::abs(value))) + 1.0 - significant);
    return std::round(value / unit) * unit;
}

} // namespace

double round_length_below(double length) {
    if (!(length > 0.0) || !std::isfinite(length)) {
        return 0.0;
    }
    double decade = std::pow(10.0, std::floor(std::log10(length)));
    if (decade > length) {
        decade /= 10.0; // the logarithm was rounded up across a power of ten
    }
    if (10.0 * decade <= length) {
        decade *= 10.0; // or down
    }
    return (5.0 * decade <= length ? 5.0 : 2.0 * decade <= length ? 2.0 : 1.0) * decade;
}

ScaleBar fit_scale_bar(const gfx::OrbitCamera& camera, double viewport_height, double widest_pixels) {
    const double per_pixel = camera.metres_per_pixel(camera.distance, std::max(viewport_height, 1.0));
    const double length = round_length_below(widest_pixels * per_pixel);
    return {.length = length, .pixels = length / per_pixel};
}

LengthUnit axis_unit(double span) {
    const double size = std::abs(span);
    if (size >= 0.05 * constants::au) {
        return {.metres = constants::au, .name = "au"};
    }
    if (size >= 1.0e9) {
        return {.metres = 1.0e9, .name = "million km"};
    }
    if (size >= 1.0e7) {
        return {.metres = 1.0e6, .name = "thousand km"};
    }
    if (size >= 1.0e4) {
        return {.metres = 1.0e3, .name = "km"};
    }
    return {.metres = 1.0, .name = "m"};
}

std::string describe_length(double metres) {
    const double size = std::abs(rounded_to(metres, 4));
    if (size < 0.01 && size > 0.0) {
        return describe(Measure::length, metres); // millimetres down to ångströms, not powers of ten
    }
    if (size < 1.0) {
        return std::format("{:.3g} m", metres);
    }
    if (size < 1.0e3) {
        return in_digits(metres, 4) + " m";
    }
    const double km = metres / 1.0e3;
    if (size < 1.0e9) {
        return in_digits(km, 4) + " km";
    }
    if (size < 1.0e12) {
        return in_digits(km / 1.0e6, 4) + " million km";
    }
    if (size < 1.0e15) {
        return in_digits(km / 1.0e9, 4) + " billion km";
    }
    return in_digits(km / 1.0e12, 4) + " trillion km";
}

std::string describe_length_in_au(double metres) {
    const double size = std::abs(metres);
    if (size < 0.01 * constants::au) {
        return {};
    }
    std::string text = in_digits(metres / constants::au, 3) + " au";
    if (size >= 0.001 * constants::light_year) {
        text += ", " + in_digits(metres / constants::light_year, 3) + " ly";
    }
    return text;
}

GridSizes describe_grid(double spacing) {
    const auto in_words = [](double length) {
        std::string words = describe_length(length);
        if (const std::string astronomical = describe_length_in_au(length); !astronomical.empty()) {
            words += std::format("  ({})", astronomical);
        }
        return words;
    };
    return {.small = in_words(spacing), .large = in_words(10.0 * spacing)};
}

} // namespace stf::view
