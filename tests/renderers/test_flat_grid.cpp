// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The flat grid drawn with the sheet, to compare it with.
//
// The sheet and its lines are blue; the flat grid it is compared with is amber. So where the
// flat grid is drawn, a picture has more red against its blue than the same picture without.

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
#include "sheet_support.hpp"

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
using namespace stf::testing::sheet;

namespace {

int warmer(const Image& with, const Image& without, std::uint32_t x, std::uint32_t y) {
    const auto p = with.pixel(x, y);
    const auto q = without.pixel(x, y);
    return (int{p[0]} - int{p[2]}) - (int{q[0]} - int{q[2]});
}

// The most by which a pixel is warmer with the flat grid among those around a place in the
// picture: the middle of a line is within half a pixel of one of them.
int warmest_around(const Image& with, const Image& without, double x, double y) {
    int most = -1000;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int px = static_cast<int>(std::floor(x)) + dx;
            const int py = static_cast<int>(std::floor(y)) + dy;
            if (px >= 0 && py >= 0 && px < static_cast<int>(with.width) && py < static_cast<int>(with.height)) {
                most = std::max(most,
                                warmer(with, without, static_cast<std::uint32_t>(px), static_cast<std::uint32_t>(py)));
            }
        }
    }
    return most;
}

// By how much the pixels up to three away from a place in the picture are warmer with the
// flat grid, added up. Across a line that is the whole of the line, wherever between the
// pixels its middle falls.
int warmth_around(const Image& with, const Image& without, double x, double y) {
    int sum = 0;
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            const int px = static_cast<int>(std::floor(x)) + dx;
            const int py = static_cast<int>(std::floor(y)) + dy;
            if (px >= 0 && py >= 0 && px < static_cast<int>(with.width) && py < static_cast<int>(with.height)) {
                sum += warmer(with, without, static_cast<std::uint32_t>(px), static_cast<std::uint32_t>(py));
            }
        }
    }
    return sum;
}

// The most by which a colour channel of a pixel differs between two pictures of one size.
int most_apart(const Image& a, const Image& b) {
    int most = 0;
    for (std::size_t i = 0; i < a.rgba.size() && i < b.rgba.size(); ++i) {
        most = std::max(most, std::abs(int{a.rgba[i]} - int{b.rgba[i]}));
    }
    return most;
}

} // namespace

TEST_CASE("the flat grid lies in the plane over a well and is left out where the sheet lies there too",
          STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 400;

    // One body the size of the Earth in a sheet a thousand times as wide, with depth in
    // proportion to the slowing of clocks: a narrow well twenty radii deep, in a sheet that a
    // few hundred radii out is as good as level. The flat grid has its full strength where
    // the sheet is two radii or more below its plane: within seven radii of the body.
    const std::vector<SheetSource> sources = {{Vec3::Zero(), earth_gm, earth_radius}};
    SheetDescription sheet;
    sheet.radius = 1000.0 * earth_radius;
    sheet.sources = sources;
    sheet.finest_detail = 2.0e-4 * sheet.radius;
    sheet.logarithmic = false;
    sheet.floor = stf::gfx::sheet_slowing(sources, Vec3(sheet.radius, 0.0, 0.0));
    sheet.reference = stf::gfx::sheet_slowing(sources, Vec3::Zero()) - sheet.floor;
    sheet.depth_scale = 20.0 * earth_radius;
    sheet.deepest = sheet.depth_scale;
    sheet.grid_spacing = 5.0 * earth_radius;
    sheet.opacity = 1.0;
    sheet.flat_grid_onset = 2.0 * earth_radius;

    // Fifty radii across the picture, an eighth of a radius to a pixel.
    const auto camera_over = [](const Vec3& focus, double pitch) {
        OrbitCamera camera;
        camera.focus = focus;
        camera.pitch = pitch;
        camera.yaw = 0.4;
        camera.vertical_fov = 0.5;
        camera.distance = 25.0 * earth_radius / std::tan(0.25);
        return camera;
    };
    // With a ball three radii across hanging over the well, if asked for.
    const auto picture = [&](const OrbitCamera& camera, double strength, bool with_ball) {
        sheet.flat_grid_strength = strength;
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        if (with_ball) {
            builder.add_sphere(Vec3(0.0, 0.0, 8.0 * earth_radius), 3.0 * earth_radius, red, true);
        }
        return draw(*renderer, frame);
    };

    SECTION("seen from above: amber lines on the lines of the plane, and nowhere else") {
        const OrbitCamera camera = camera_over(Vec3::Zero(), 0.6);
        const Image without = picture(camera, 0.0, true);
        const Image with = picture(camera, 1.0, true);
        const Image half = picture(camera, 0.5, true);

        // Every pixel that the flat grid changes looks at a line of the plane (not of the
        // sheet, which is below it). How far from a line a pixel is, is reckoned as the
        // shader does: against how much the count of lines changes from pixel to pixel.
        const auto line_count = [&](double px, double py) {
            const Vec3 seen = seen_in_plane(camera, Vec3::Zero(), px, py, size, size);
            return std::array<double, 2>{seen.x() / sheet.grid_spacing, seen.y() / sheet.grid_spacing};
        };
        int changed = 0;
        int off_the_lines = 0;
        int ball = 0;
        int ball_changed = 0;
        for (std::uint32_t y = 1; y + 1 < size; ++y) {
            for (std::uint32_t x = 1; x + 1 < size; ++x) {
                bool differs = false;
                for (std::size_t c = 0; c < 3; ++c) {
                    differs = differs || std::abs(int{with.pixel(x, y)[c]} - int{without.pixel(x, y)[c]}) > 6;
                }
                // Of the ball, the pixels that are all ball: those on its edge are part sheet.
                bool all_ball = true;
                for (const int dy : {-1, 0, 1}) {
                    for (const int dx : {-1, 0, 1}) {
                        all_ball =
                            all_ball && is_reddish(without.pixel(static_cast<std::uint32_t>(static_cast<int>(x) + dx),
                                                                 static_cast<std::uint32_t>(static_cast<int>(y) + dy)));
                    }
                }
                if (all_ball) {
                    ++ball;
                    ball_changed += differs ? 1 : 0;
                }
                if (!differs) {
                    continue;
                }
                ++changed;
                const auto here = line_count(x, y);
                const auto left = line_count(x - 1.0, y);
                const auto right = line_count(x + 1.0, y);
                const auto up = line_count(x, y - 1.0);
                const auto down = line_count(x, y + 1.0);
                bool on_a_line = false;
                for (const std::size_t axis : {std::size_t{0}, std::size_t{1}}) {
                    const double per_pixel =
                        0.5 * std::abs(right[axis] - left[axis]) + 0.5 * std::abs(down[axis] - up[axis]);
                    const double to_line = std::abs(here[axis] - std::round(here[axis])) / per_pixel;
                    on_a_line = on_a_line || to_line < 1.3; // the shader draws out to 1.1
                }
                off_the_lines += on_a_line ? 0 : 1;
            }
        }
        INFO(changed << " pixels changed, " << off_the_lines << " of them off the lines of the plane; " << ball_changed
                     << " of the ball's " << ball << " pixels changed");
        CHECK(changed > 300);
        CHECK(off_the_lines == 0);
        // The ball is nearer than the plane: the grid does not show through it.
        CHECK(ball > 300);
        CHECK(ball_changed == 0);

        // On the lines of the plane, where the sheet is well below it: amber at full strength,
        // and at half the strength about half of that.
        int measured = 0;
        int faintest = 1000;
        for (int line = -1; line <= 1; ++line) {
            for (int step = -14; step < 14; ++step) {
                for (const int axis : {0, 1}) {
                    Vec3 point = Vec3::Zero();
                    point[axis] = line * sheet.grid_spacing;
                    point[1 - axis] = (step + 0.5) * 0.5 * earth_radius;
                    if (stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, point)) <
                        1.2 * sheet.flat_grid_onset) {
                        continue;
                    }
                    const auto at = stf::gfx::project_to_screen(camera, point, size, size);
                    REQUIRE(at.has_value());
                    if (at->x < 4.0 || at->y < 4.0 || at->x > size - 4.0 || at->y > size - 4.0) {
                        continue;
                    }
                    bool behind_ball = false;
                    for (int dy = -3; dy <= 3; ++dy) {
                        for (int dx = -3; dx <= 3; ++dx) {
                            behind_ball =
                                behind_ball || is_reddish(without.pixel(static_cast<std::uint32_t>(at->x + dx),
                                                                        static_cast<std::uint32_t>(at->y + dy)));
                        }
                    }
                    if (behind_ball) {
                        continue;
                    }
                    const int full = warmest_around(with, without, at->x, at->y);
                    const int halved = warmest_around(half, without, at->x, at->y);
                    CAPTURE(line, step, axis, full, halved);
                    CHECK(full >= 45);
                    CHECK(halved > 0.3 * full);
                    CHECK(halved < 0.7 * full);
                    faintest = std::min(faintest, full);
                    ++measured;
                }
            }
        }
        INFO("measured at " << measured << " places; the faintest is " << faintest << " levels warmer");
        CHECK(measured >= 20);
    }

    SECTION("where the sheet lies in its plane the lines are its own, and no others are drawn") {
        // Four hundred radii from the body the sheet is a fiftieth of a radius below the plane.
        const OrbitCamera camera = camera_over(Vec3(0.4 * sheet.radius, 0.0, 0.0), 0.6);
        const Image without = picture(camera, 0.0, false);
        const Image with = picture(camera, 1.0, false);
        int on_lines = 0; // the sheet's own, for there to be something the flat grid could have doubled
        for (std::uint32_t y = 0; y < size; ++y) {
            for (std::uint32_t x = 0; x < size; ++x) {
                on_lines += brightness(without.pixel(x, y)) > 300 ? 1 : 0;
            }
        }
        CHECK(on_lines > 1000);
        CHECK(most_apart(with, without) <= 2);
    }

    SECTION("seen from below it is behind the sheet") {
        const OrbitCamera camera = camera_over(Vec3::Zero(), -0.6);
        CHECK(most_apart(picture(camera, 1.0, false), picture(camera, 0.0, false)) <= 2);
    }

    SECTION("it is not part of the picture of the depth alone") {
        sheet.shading = SheetShading::value;
        const OrbitCamera camera = camera_over(Vec3::Zero(), 0.6);
        CHECK(most_apart(picture(camera, 1.0, false), picture(camera, 0.0, false)) == 0);
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the flat grid ends where the sheet does", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 400;

    // A sheet with nothing in it, a tenth of its radius below its plane all over, so that the
    // flat grid has its full strength wherever it is drawn; and the sheet itself clear and
    // without lines, so that the flat grid is all there is to see. Seen from above, the whole
    // of it and the corners of the square around it.
    SheetDescription sheet;
    sheet.radius = 1.0e6;
    sheet.finest_detail = 1.0e3;
    sheet.logarithmic = false;
    sheet.floor = -1.0; // what is graphed is 1 everywhere
    sheet.reference = 1.0;
    sheet.depth_scale = 1.0e5;
    sheet.deepest = 1.0e5;
    sheet.grid_spacing = 1.0e5;
    sheet.grid_strength = 0.0;
    sheet.opacity = 0.0;
    sheet.flat_grid_onset = 1.0e4;

    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.pitch = 1.55;
    camera.vertical_fov = 0.5;
    camera.distance = 1.3e6 / std::tan(0.25);

    const auto picture = [&](double strength) {
        sheet.flat_grid_strength = strength;
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        return draw(*renderer, frame);
    };
    const Image without = picture(0.0);
    const Image with = picture(1.0);
    CHECK(
        std::ranges::all_of(without.rgba, [i = 0](std::uint8_t value) mutable { return i++ % 4 == 3 || value == 0; }));

    // On a line of the plane, half-way between two crossings (lines are fifteen pixels apart):
    // seven pixels' length of one line.
    const auto warmth_at = [&](double u, double v) {
        const auto at = stf::gfx::project_to_screen(camera, Vec3(u, v, 0.0), size, size);
        REQUIRE(at.has_value());
        return warmth_around(with, without, at->x, at->y);
    };
    const int inside = warmth_at(3.0e5, 0.5e5);
    const int elsewhere = warmth_at(-0.5e5, 4.0e5);
    const int fading = warmth_at(8.0e5, 0.5e5);
    INFO("warmer by " << inside << " and " << elsewhere << " levels in all at two places of the inner half, by "
                      << fading << " at eight tenths of the radius");
    CHECK(inside > 1000);
    CHECK(std::abs(elsewhere - inside) < 0.05 * inside); // full strength all over the inner half
    CHECK(fading > 0.36 * inside);                       // 0.41 of it at eight tenths
    CHECK(fading < 0.46 * inside);

    // Beyond the edge of the sheet there is nothing, though the lines of the plane go on.
    int beyond = 0;
    int beyond_changed = 0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const Vec3 seen = seen_in_plane(camera, Vec3::Zero(), x, y, size, size);
            if (seen.norm() < 1.02 * sheet.radius) {
                continue;
            }
            ++beyond;
            for (std::size_t c = 0; c < 3; ++c) {
                beyond_changed += with.pixel(x, y)[c] != without.pixel(x, y)[c] ? 1 : 0;
            }
        }
    }
    CHECK(beyond > 10000);
    CHECK(beyond_changed == 0);
    CHECK(renderer->error_count() == 0);
}
