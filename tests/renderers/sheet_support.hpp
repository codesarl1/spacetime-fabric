// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sheet as the GPU draws it, against the same thing worked out on the CPU in double
// precision. Offscreen pictures, read back.
//
// What the tests of the sheet share: frames with a sheet in them, drawn by the renderer
// under test, and the sheet worked out on the CPU to hold them against.
//
// It includes and imports what it needs.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "renderer_under_test.hpp"

import stf.core;
import stf.gfx;
import stf.renderers;

using stf::Vec3;
using stf::gfx::Color;
using stf::gfx::Image;
using stf::gfx::OrbitCamera;
using stf::gfx::Renderer;
using stf::gfx::SceneBuilder;
using stf::gfx::SceneFrame;
using stf::gfx::SheetDescription;
using stf::gfx::SheetShading;
using stf::gfx::SheetSource;

namespace stf::testing::sheet {

inline constexpr Color red{0.9F, 0.1F, 0.1F, 1.0F};
inline constexpr Color white{1.0F, 1.0F, 1.0F, 1.0F};
inline constexpr Color black{0.0F, 0.0F, 0.0F, 1.0F};

// GM / c^2 and radii of the Sun, the Earth and the Moon [m].
inline constexpr double sun_gm = 1476.6;
inline constexpr double earth_gm = 4.435e-3;
inline constexpr double moon_gm = 5.455e-5;
inline constexpr double sun_radius = 6.957e8;
inline constexpr double earth_radius = 6.371e6;
inline constexpr double moon_radius = 1.7374e6;
inline constexpr double au = 1.495978707e11;

inline const Vec3 earth_position(au, 0.0, 0.0);
inline const Vec3 moon_position(au + 2.5e8, 2.9e8, 0.0);

inline std::vector<SheetSource> sun_earth_moon() {
    return {{Vec3::Zero(), sun_gm, sun_radius},
            {earth_position, earth_gm, earth_radius},
            {moon_position, moon_gm, moon_radius}};
}

inline std::unique_ptr<Renderer> make_renderer(stf::gfx::ShaderMath math = stf::gfx::ShaderMath::exact) {
    auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr, {.shader_math = math});
    INFO((renderer ? std::string() : renderer.error()));
    REQUIRE(renderer.has_value());
    return std::move(*renderer);
}

inline Image draw(Renderer& renderer, const SceneFrame& frame) {
    renderer.render_scene(frame);
    auto image = renderer.read_scene();
    INFO((image ? std::string() : image.error()));
    REQUIRE(image.has_value());
    return std::move(*image);
}

inline int brightness(std::span<const std::uint8_t, 4> pixel) {
    return int{pixel[0]} + int{pixel[1]} + int{pixel[2]};
}

inline bool is_background(std::span<const std::uint8_t, 4> pixel) {
    return brightness(pixel) == 0;
}

inline bool is_reddish(std::span<const std::uint8_t, 4> pixel) {
    return pixel[0] > 120 && pixel[1] < 80 && pixel[2] < 80;
}

// The point of the plane through `origin` with normal z that the centre of a pixel looks at.
inline Vec3 seen_in_plane(const OrbitCamera& camera, const Vec3& origin, double px, double py, double width,
                          double height) {
    const stf::gfx::Ray sight = stf::gfx::sight_line(camera, px + 0.5, py + 0.5, width, height);
    const double t = (origin.z() - sight.origin.z()) / sight.direction.z();
    return sight.origin + t * sight.direction;
}

// A sheet over the plane z = origin.z whose scale runs from the lowest level at its edge
// (depth 0) to the highest at any of the masses' feet (the deepest), logarithmically over
// three decades.
inline SheetDescription describe(const std::vector<SheetSource>& sources, const Vec3& origin, double radius,
                                 double max_depth, const stf::gfx::SheetTrend& trend = {}) {
    SheetDescription sheet;
    sheet.origin = origin;
    sheet.radius = radius;
    sheet.sources = sources;
    sheet.trend = trend;
    sheet.finest_detail = 2.0e-4 * radius;
    double lowest = 1.0e300;
    for (int i = 0; i < 64; ++i) {
        const double angle = 6.283185307179586 * i / 64.0;
        lowest = std::min(lowest,
                          stf::gfx::sheet_level(sheet, origin + radius * Vec3(std::cos(angle), std::sin(angle), 0.0)));
    }
    double highest = stf::gfx::sheet_level(sheet, origin);
    for (const SheetSource& source : sources) {
        const Vec3 foot(source.position.x(), source.position.y(), origin.z());
        if ((foot - origin).norm() < radius) {
            highest = std::max(highest, stf::gfx::sheet_level(sheet, foot));
        }
    }
    sheet.floor = lowest;
    sheet.reference = (highest - lowest) / 1000.0;
    sheet.depth_scale = max_depth / std::log1p(1000.0);
    sheet.deepest = max_depth;
    sheet.grid_spacing = 0.05 * radius;
    return sheet;
}

// Depth as a fraction of the deepest, from a pixel of a picture drawn with SheetShading::value.
inline double decode(std::span<const std::uint8_t, 4> pixel) {
    const double coarse = pixel[0] / 255.0;
    const double green = pixel[1] / 255.0;
    const double blue = pixel[2] / 255.0;
    // Green is |2x - 1| for the place x in 0..1 within a 64th of the range; blue, the same a
    // quarter of a period on, says which of the two places with that green it is.
    const double place = blue >= 0.5 ? 0.5 * (1.0 + green) : 0.5 * (1.0 - green);
    const double whole = std::round(64.0 * coarse - place);
    return (whole + place) / 64.0;
}

struct Comparison {
    int compared = 0;
    int uncovered = 0;
    double worst = 0.0;        ///< largest difference from the depth at the centre of the pixel
    double worst_beyond = 0.0; ///< largest difference from the depths found within 0.05 pixel of it
};

// Draws the sheet with its depth as the colour and compares every third pixel with the
// depth worked out here.
//
// The GPU knows where in the plane a pixel is by interpolating between the corners of the
// triangle it is drawing, which it places to within a fraction of a pixel. Where the well is
// steep (under a body the depth changes by several per cent from one pixel to the next) that
// shows, so the comparison is with the range of depths within a twentieth of a pixel.
inline Comparison compare_with_reference(Renderer& renderer, const OrbitCamera& camera, SheetDescription sheet) {
    constexpr std::uint32_t size = 320;
    sheet.shading = SheetShading::value;
    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_sheet(sheet);
    const Image image = draw(renderer, frame);

    const auto expected_at = [&](double px, double py) {
        const Vec3 point = seen_in_plane(camera, sheet.origin, px, py, size, size);
        return stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, point)) / sheet.deepest;
    };

    Comparison result;
    for (std::uint32_t py = 1; py < size; py += 3) {
        for (std::uint32_t px = 1; px < size; px += 3) {
            const Vec3 point = seen_in_plane(camera, sheet.origin, px, py, size, size);
            if ((point - sheet.origin).norm() > 0.98 * sheet.radius) {
                continue;
            }
            const double expected = expected_at(px, py);
            double low = expected;
            double high = expected;
            for (const double dx : {-0.05, 0.0, 0.05}) {
                for (const double dy : {-0.05, 0.0, 0.05}) {
                    low = std::min(low, expected_at(px + dx, py + dy));
                    high = std::max(high, expected_at(px + dx, py + dy));
                }
            }
            const auto pixel = image.pixel(px, py);
            ++result.compared;
            if (is_background(pixel) && expected > 1.0e-3) {
                ++result.uncovered;
                continue;
            }
            const double drawn = decode(pixel);
            result.worst = std::max(result.worst, std::abs(drawn - expected));
            result.worst_beyond = std::max(result.worst_beyond, std::max(low - drawn, drawn - high));
        }
    }
    return result;
}

// Sum over the picture of how much two pictures differ.
inline long difference(const Image& a, const Image& b) {
    long sum = 0;
    for (std::size_t i = 0; i < a.rgba.size(); ++i) {
        sum += std::abs(int{a.rgba[i]} - int{b.rgba[i]});
    }
    return sum;
}

} // namespace stf::testing::sheet
