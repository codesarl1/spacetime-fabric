// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The orthographic picture, and the grid that stays put while the view is panned: what
// renderers draw differently for them.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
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

namespace {

constexpr Color red{0.9F, 0.1F, 0.1F, 1.0F};
constexpr Color white{1.0F, 1.0F, 1.0F, 1.0F};
constexpr Color black{0.0F, 0.0F, 0.0F, 1.0F};

std::unique_ptr<Renderer> make_renderer() {
    auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr);
    INFO((renderer ? std::string() : renderer.error()));
    REQUIRE(renderer.has_value());
    return std::move(*renderer);
}

Image draw(Renderer& renderer, const SceneFrame& frame) {
    renderer.render_scene(frame);
    auto image = renderer.read_scene();
    INFO((image ? std::string() : image.error()));
    REQUIRE(image.has_value());
    return std::move(*image);
}

int brightness(std::span<const std::uint8_t, 4> pixel) {
    return int{pixel[0]} + int{pixel[1]} + int{pixel[2]};
}

// An orthographic camera looking along -x at the origin from 1000 km, with north up.
OrbitCamera parallel_camera() {
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.distance = 1.0e6;
    camera.yaw = 0.0;
    camera.pitch = 0.0;
    camera.vertical_fov = 0.5;
    camera.orthographic = true;
    return camera;
}

// The first and last lit pixel of row `y` between columns `from` and `to`; {to, from} if none is.
std::pair<std::uint32_t, std::uint32_t> lit_span(const Image& image, std::uint32_t y, std::uint32_t from,
                                                 std::uint32_t to) {
    std::uint32_t first = to;
    std::uint32_t last = from;
    for (std::uint32_t x = from; x < to; ++x) {
        if (brightness(image.pixel(x, y)) > 380) {
            first = std::min(first, x);
            last = std::max(last, x);
        }
    }
    return {first, last};
}

} // namespace

TEST_CASE("an orthographic picture shows a body the same size however far away it is",
          STF_RENDERER_TAG "[gpu][views]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = parallel_camera();
    constexpr std::uint32_t width = 400;
    constexpr std::uint32_t height = 100;
    const double pixel = camera.metres_per_pixel(camera.distance, height);
    const double radius = 15.0 * pixel;

    // Four balls of one size side by side: behind the eye, between the eye and the focus, at
    // the focus, and thirty times as far away. In perspective the first would not be in the
    // picture at all and the last would be a dot.
    const std::array<double, 4> ranges = {-2.0, 0.4, 1.0, 30.0}; // in camera's distances, from the eye
    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, width, height);
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        const double across = (static_cast<double>(i) - 1.5) * 80.0 * pixel;
        builder.add_sphere(camera.eye() + ranges[i] * camera.distance * camera.forward() + across * camera.right(),
                           radius, white, true);
    }
    const Image image = draw(*renderer, frame);

    for (std::size_t i = 0; i < ranges.size(); ++i) {
        CAPTURE(i, ranges[i]);
        const double centre = 200.0 + (static_cast<double>(i) - 1.5) * 80.0;
        const auto [first, last] =
            lit_span(image, 50, static_cast<std::uint32_t>(centre - 38.0), static_cast<std::uint32_t>(centre + 38.0));
        REQUIRE(first <= last);
        CHECK(std::abs(0.5 * (first + last + 1.0) - centre) <= 1.0);          // where it belongs
        CHECK(std::abs(static_cast<double>(last - first + 1) - 30.0) <= 1.5); // thirty pixels across, each of them
        // And as tall as it is wide.
        std::uint32_t top = height;
        std::uint32_t bottom = 0;
        for (std::uint32_t y = 0; y < height; ++y) {
            if (brightness(image.pixel(static_cast<std::uint32_t>(centre), y)) > 380) {
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
        CHECK(std::abs(static_cast<double>(bottom - top + 1) - 30.0) <= 1.5);
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("in an orthographic picture what is nearer the viewer still hides what is farther",
          STF_RENDERER_TAG "[gpu][views]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = parallel_camera();
    // Apart by a fifth of the camera's distance, by forty times it, and with the nearer one
    // behind the eye; in either order of drawing.
    const double apart = GENERATE(0.2, 40.0);
    const double nearer_at = GENERATE(-3.0, 0.5);
    const bool near_first = GENERATE(true, false);
    CAPTURE(apart, nearer_at, near_first);
    const Vec3 nearer = camera.eye() + nearer_at * camera.distance * camera.forward();
    const Vec3 farther = nearer + apart * camera.distance * camera.forward();

    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, 101, 101);
    if (near_first) {
        builder.add_sphere(nearer, 3.0e4, red, true);
        builder.add_sphere(farther, 9.0e4, white, true);
    } else {
        builder.add_sphere(farther, 9.0e4, white, true);
        builder.add_sphere(nearer, 3.0e4, red, true);
    }
    const Image image = draw(*renderer, frame);
    const auto middle = image.pixel(50, 50);
    CHECK(int{middle[0]} > 200); // the small red one, in front of the large white one
    CHECK(int{middle[1]} < 60);
    CHECK(brightness(image.pixel(50, 50 - 12)) > 700); // which shows around it
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("in an orthographic picture a line is drawn whole, behind the eye too", STF_RENDERER_TAG "[gpu][views]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = parallel_camera();
    constexpr std::uint32_t size = 201;
    const double pixel = camera.metres_per_pixel(camera.distance, size);

    // From 80 pixels left of the middle and far behind the eye, straight through the picture
    // to 80 pixels right of it and far beyond the focus. (In perspective such a line is cut
    // at the near plane and bends away to the edge; see test_renderer.cpp.)
    stf::Vec3Array line(3);
    line.set(0, camera.focus - 80.0 * pixel * camera.right() - 6.0 * camera.distance * camera.forward());
    line.set(1, camera.focus);
    line.set(2, camera.focus + 80.0 * pixel * camera.right() + 6.0 * camera.distance * camera.forward());

    SceneFrame frame;
    frame.background = black;
    frame.line_width = 3.0F;
    SceneBuilder builder(frame, camera, size, size);
    builder.add_polyline(line.view(), 3, Vec3::Zero(), white);
    const Image image = draw(*renderer, frame);

    const auto [first, last] = lit_span(image, 100, 0, size);
    REQUIRE(first <= last);
    CHECK(std::abs(static_cast<double>(first) - 20.0) <= 1.5); // 100.5 - 80 = 20.5
    CHECK(std::abs(static_cast<double>(last) - 180.0) <= 1.5);
    for (std::uint32_t x = first; x <= last; ++x) {
        CHECK(brightness(image.pixel(x, 100)) > 380); // without a gap
    }
    // Three pixels wide, and nothing anywhere else.
    int lit = 0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const bool on = brightness(image.pixel(x, y)) > 60;
            lit += on ? 1 : 0;
            if (on) {
                CHECK(std::abs(static_cast<int>(y) - 100) <= 2);
            }
        }
    }
    CHECK(lit > 3 * 150);
    CHECK(lit < 5 * 170);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("a line on the sheet is drawn only a little closer than it is", STF_RENDERER_TAG "[gpu][views]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 401;
    const bool orthographic = GENERATE(false, true);
    CAPTURE(orthographic);

    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.distance = 1.0e6;
    camera.yaw = 0.3;
    camera.pitch = 0.7;
    camera.vertical_fov = 0.5;
    camera.orthographic = orthographic;

    // A level sheet with a line on it through the middle of the picture, from side to side.
    SheetDescription sheet;
    sheet.radius = 1.0e7;
    sheet.finest_detail = 1.0e3;
    sheet.depth_scale = 1.0;
    sheet.grid_strength = 0.0;
    stf::Vec3Array line(2);
    line.set(0, -0.2 * camera.distance * camera.right());
    line.set(1, 0.2 * camera.distance * camera.right());

    // A ball between the viewer and the line. Lines on the sheet are drawn closer than they
    // are by 0.004 of the distance, so that the sheet's mesh does not swallow them: that
    // must not bring them in front of what really is in front of them. The front of the ball
    // is 0.026 of the camera's distance nearer than the line, or 0.216 of it.
    const double in_front = GENERATE(0.01, 0.2); // from the back of the ball to the line, in camera's distances
    CAPTURE(in_front);
    const double radius = 0.008 * camera.distance; // six pixels
    const Vec3 ball = -(in_front * camera.distance + radius) * camera.forward();

    SceneFrame frame;
    frame.background = black;
    frame.line_width = 3.0F;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_sheet(sheet);
    builder.add_sphere(ball, radius, red, true);
    builder.add_polyline(line.view(), 2, Vec3::Zero(), white, 1.0F, true);
    const Image image = draw(*renderer, frame);

    // The ball hides the line where it is in front of it,
    const auto ball_at = stf::gfx::project_to_screen(camera, ball, size, size);
    REQUIRE(ball_at.has_value());
    const auto hidden = image.pixel(static_cast<std::uint32_t>(ball_at->x), static_cast<std::uint32_t>(ball_at->y));
    CHECK(int{hidden[0]} > 200);
    CHECK(int{hidden[1]} < 60);
    // and the line is there on both sides of it: on the row where the middle of the picture is.
    CHECK(brightness(image.pixel(size / 2 - 120, size / 2)) > 700);
    CHECK(brightness(image.pixel(size / 2 + 120, size / 2)) > 700);
    // In the orthographic picture the ball is over the line; in perspective it is, too, to
    // within its own size.
    CHECK(std::abs(ball_at->y - 0.5 * size) < (orthographic ? 1.0 : 24.0));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the grid is where it is anchored, wherever the centre of the sheet is", STF_RENDERER_TAG "[gpu][views]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 400;
    const bool orthographic = GENERATE(false, true);
    const bool with_flat_grid = GENERATE(false, true);
    CAPTURE(orthographic, with_flat_grid);

    // A level sheet seen from straight above, 1000 km across the picture: a line every 20 km,
    // a main line every 200 km, and of the lines every 2000 km only the two through the anchor.
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.pitch = OrbitCamera::pitch_limit;
    camera.yaw = 0.0;
    camera.vertical_fov = 0.5;
    camera.distance = 0.5e6 / std::tan(0.25);
    camera.orthographic = orthographic;

    SheetDescription sheet;
    sheet.radius = 1.0e7;
    sheet.finest_detail = 1.0e3;
    sheet.depth_scale = 1.0;
    sheet.grid_spacing = 2.0e4;
    sheet.grid_minor_strength = 0.0; // main lines only: fewer to confuse one with another
    sheet.grid_main_strength = 0.0;  // and of those, only every hundredth
    if (with_flat_grid) {
        // The sheet itself unseen and ten kilometres down all over, so that the flat grid shows.
        sheet.grid_strength = 0.0;
        sheet.opacity = 0.0;
        sheet.flat_grid_strength = 1.0;
        sheet.flat_grid_onset = 1.0;
        sheet.logarithmic = false;
        sheet.reference = 1.0;
        sheet.depth_scale = 1.0e4;
        sheet.floor = -1.0;
    }

    const auto picture = [&](const Vec3& centre, std::array<double, 2> anchor) {
        camera.focus = centre;
        sheet.origin = centre;
        sheet.grid_anchor = anchor;
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        return draw(*renderer, frame);
    };
    // How bright the picture is where a point of the plane is drawn, at its brightest within a pixel.
    const auto brightness_at = [&](const Image& image, const Vec3& point) {
        const auto at = stf::gfx::project_to_screen(camera, point, size, size);
        REQUIRE(at.has_value());
        int brightest = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                brightest = std::max(brightest, brightness(image.pixel(static_cast<std::uint32_t>(at->x + dx),
                                                                       static_cast<std::uint32_t>(at->y + dy))));
            }
        }
        return brightest;
    };

    // Not anchored anywhere in particular: the lines cross at the centre of the sheet.
    const Image centred = picture(Vec3::Zero(), {0.0, 0.0});
    const int plain = brightness_at(centred, Vec3(1.1e5, 0.7e5, 0.0));
    const int line = brightness_at(centred, Vec3(0.0, 0.7e5, 0.0));
    CHECK(line > plain + 100);
    CHECK(brightness_at(centred, Vec3(1.1e5, 0.0, 0.0)) > plain + 100);

    // The sheet's centre moves 130 km along u and 90 km against v, as when the view is panned;
    // anchored where they were, the lines stay there. u is x and v is y in this plane.
    const Vec3 moved(1.3e5, -0.9e5, 0.0);
    const Image anchored = picture(moved, {-1.3e5, 0.9e5});
    CHECK(brightness_at(anchored, Vec3(0.0, 0.7e5, 0.0)) > plain + 100); // the line along v through the old centre
    CHECK(brightness_at(anchored, Vec3(1.1e5, 0.0, 0.0)) > plain + 100); // and the one along u
    CHECK(brightness_at(anchored, moved + Vec3(0.0, 0.5e5, 0.0)) <= plain + 10); // none through the new centre
    CHECK(brightness_at(anchored, moved + Vec3(0.5e5, 0.0, 0.0)) <= plain + 10);

    // Without the anchor they go with the centre.
    const Image following = picture(moved, {0.0, 0.0});
    CHECK(brightness_at(following, Vec3(0.0, 0.7e5, 0.0)) <= plain + 10);
    CHECK(brightness_at(following, moved + Vec3(0.0, 0.5e5, 0.0)) > plain + 100);
    CHECK(brightness_at(following, moved + Vec3(0.5e5, 0.0, 0.0)) > plain + 100);

    // An anchor a hundred spacings (or a million) further on is the same grid.
    const Image far_anchor = picture(moved, {-1.3e5 + 2.0e6, 0.9e5 - 2.0e12});
    CHECK(brightness_at(far_anchor, Vec3(0.0, 0.7e5, 0.0)) > plain + 100);
    CHECK(brightness_at(far_anchor, Vec3(1.1e5, 0.0, 0.0)) > plain + 100);
    CHECK(brightness_at(far_anchor, moved + Vec3(0.0, 0.5e5, 0.0)) <= plain + 10);
    CHECK(renderer->error_count() == 0);
}
