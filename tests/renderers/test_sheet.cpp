// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sheet: its depth, its mesh, and the bodies and lines on it, against the CPU.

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

TEST_CASE("the depth of the sheet at every pixel is the one worked out on the CPU", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const std::vector<SheetSource> sources = sun_earth_moon();

    // Looking straight down, in perspective and in an orthographic picture. The depth is made
    // tiny compared with the distance, so that each pixel shows the point of the plane it
    // looks at.
    OrbitCamera camera;
    camera.pitch = 1.55;
    camera.yaw = 0.3;
    camera.vertical_fov = 0.7;
    camera.orthographic = GENERATE(false, true);
    CAPTURE(camera.orthographic);

    SECTION("around the Earth, with the Moon in view") {
        camera.focus = earth_position;
        camera.distance = 1.2e9;
        // Sanity check of the test's own geometry: a pixel looks at the point that projects to it.
        const Vec3 seen = seen_in_plane(camera, earth_position, 100.0, 40.0, 320.0, 320.0);
        const auto back = stf::gfx::project_to_screen(camera, seen, 320.0, 320.0);
        REQUIRE(back.has_value());
        REQUIRE(std::abs(back->x - 100.5) < 1e-6);
        REQUIRE(std::abs(back->y - 40.5) < 1e-6);

        const SheetDescription sheet = describe(sources, earth_position, 1.0e9, 10.0);
        const Comparison result = compare_with_reference(*renderer, camera, sheet);
        INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                         << result.worst_beyond << " beyond a twentieth of a pixel");
        CHECK(result.compared > 9000);
        CHECK(result.uncovered == 0);
        CHECK(result.worst_beyond < 5.0e-5);
    }
    SECTION("around the Earth as an observer falling with it finds the field") {
        // Less the value and the slope, at the Earth, of the Sun's and the Moon's part.
        camera.focus = earth_position;
        camera.distance = 1.2e9;
        const std::vector<SheetSource> others = {sources[0], sources[2]};
        const stf::gfx::SheetTrend trend{.about = earth_position,
                                         .value = stf::gfx::sheet_slowing(others, earth_position),
                                         .gradient = stf::gfx::sheet_slowing_gradient(others, earth_position)};
        const SheetDescription sheet = describe(sources, earth_position, 1.0e9, 10.0, trend);
        // That makes a difference worth testing: the Sun's part differs from one side of this
        // sheet to the other by more than a twentieth of the Earth's whole well.
        SheetDescription whole = sheet;
        whole.trend = {};
        const Vec3 across(0.9e9, 0.0, 0.0);
        REQUIRE(stf::gfx::sheet_level(whole, earth_position - across) -
                    stf::gfx::sheet_level(whole, earth_position + across) >
                0.05 * (stf::gfx::sheet_level(sheet, earth_position) - sheet.floor));
        REQUIRE(std::abs(stf::gfx::sheet_level(sheet, earth_position - across) -
                         stf::gfx::sheet_level(sheet, earth_position + across)) <
                0.005 * (stf::gfx::sheet_level(sheet, earth_position) - sheet.floor));

        const Comparison result = compare_with_reference(*renderer, camera, sheet);
        INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                         << result.worst_beyond << " beyond a twentieth of a pixel");
        CHECK(result.compared > 9000);
        CHECK(result.uncovered == 0);
        CHECK(result.worst_beyond < 5.0e-5);
    }
    SECTION("where the patches of the Earth and the Moon overlap each other and the base") {
        // Centred to one side: the Earth's patch reaches 0.3 of the way to the centre, the
        // Moon's 0.3 of the way to the Earth, across the edge of the Earth's.
        const Vec3 origin = earth_position - Vec3(1.2e9, 0.0, 0.0);
        camera.focus = origin;
        camera.distance = 4.5e9;
        SheetDescription sheet = describe(sources, origin, 4.0e9, 10.0);
        {
            SceneFrame frame;
            SceneBuilder builder(frame, camera, 320, 320);
            builder.set_sheet(sheet);
            REQUIRE(frame.sheet.patches.size() == 3);
            const auto& earth = frame.sheet.patches[1];
            const auto& moon = frame.sheet.patches[2];
            const double apart =
                std::hypot(double{moon.center[0] - earth.center[0]}, double{moon.center[1] - earth.center[1]});
            REQUIRE(apart < double{earth.outer_radius} + double{moon.outer_radius}); // they overlap
            REQUIRE(apart + double{moon.outer_radius} > double{earth.outer_radius}); // and neither contains the other
        }
        const Comparison result = compare_with_reference(*renderer, camera, sheet);
        INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                         << result.worst_beyond << " beyond a twentieth of a pixel");
        CHECK(result.compared > 9000);
        CHECK(result.uncovered == 0);
        CHECK(result.worst_beyond < 5.0e-5);
    }
    SECTION("close to the Earth, centred in it: its inside and its surroundings") {
        camera.focus = earth_position;
        camera.distance = 4.0 * earth_radius / std::tan(0.35);
        const SheetDescription sheet = describe(sources, earth_position, 8.0 * earth_radius, 10.0);
        const Comparison result = compare_with_reference(*renderer, camera, sheet);
        INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                         << result.worst_beyond << " beyond a twentieth of a pixel");
        CHECK(result.compared > 9000);
        CHECK(result.uncovered == 0);
        CHECK(result.worst_beyond < 5.0e-5);
    }
    SECTION("close to the Earth, centred beside it") {
        const Vec3 origin = earth_position + Vec3(1.6 * earth_radius, -0.4 * earth_radius, 0.0);
        camera.focus = origin;
        camera.distance = 4.0 * earth_radius / std::tan(0.35);
        const SheetDescription sheet = describe(sources, origin, 8.0 * earth_radius, 10.0);
        const Comparison result = compare_with_reference(*renderer, camera, sheet);
        INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                         << result.worst_beyond << " beyond a twentieth of a pixel");
        CHECK(result.compared > 9000);
        CHECK(result.uncovered == 0);
        CHECK(result.worst_beyond < 5.0e-5);
    }
    SECTION("in true proportion, and seen from the Sun's scale") {
        camera.focus = Vec3::Zero();
        camera.distance = 5.0e11;
        SheetDescription sheet = describe(sources, Vec3::Zero(), 4.0e11, 10.0);
        sheet.logarithmic = false;
        sheet.reference *= 1000.0;
        sheet.depth_scale = 10.0;
        const Comparison result = compare_with_reference(*renderer, camera, sheet);
        INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                         << result.worst_beyond << " beyond a twentieth of a pixel");
        CHECK(result.compared > 9000);
        CHECK(result.uncovered == 0);
        CHECK(result.worst_beyond < 5.0e-5);
    }
    CHECK(renderer->error_count() == 0);
}

// The two black holes of the quasar OJ 287. The larger has a radius of 2.7e13 m, the cube of
// which is beyond single precision (a shader that forms it loses the half of the well that
// is inside the hole), and the view is of 1e16 m.
TEST_CASE("the depth of the sheet around the largest black holes is the one worked out on the CPU",
          STF_RENDERER_TAG "[gpu][sheet][large]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const double large = 2.71e13; // GM / c^2 of 18.35 billion solar masses [m], and the radius it is given
    const double small = 2.2e11;  // of 150 million
    const std::vector<SheetSource> sources = {{Vec3::Zero(), large, large}, {Vec3(2.4e15, 1.2e15, 0.0), small, small}};

    OrbitCamera camera;
    camera.pitch = 1.55;
    camera.yaw = 0.3;
    camera.vertical_fov = 0.7;
    camera.orthographic = GENERATE(false, true);
    CAPTURE(camera.orthographic);

    Vec3 origin = Vec3::Zero();
    double radius = 0.0;
    SECTION("as the scenario opens: both in view") {
        camera.distance = 1.0e16;
        radius = 1.0e16;
    }
    SECTION("from as far as the camera goes, with the sheet three times as far across") {
        camera.distance = OrbitCamera::max_distance;
        radius = 3.0 * OrbitCamera::max_distance;
    }
    SECTION("close to the larger, centred in it: its inside and its surroundings") {
        camera.distance = 4.0 * large / std::tan(0.35);
        radius = 8.0 * large;
    }
    SECTION("close to the larger, centred beside it") {
        origin = Vec3(1.6 * large, -0.4 * large, 0.0);
        camera.distance = 4.0 * large / std::tan(0.35);
        radius = 8.0 * large;
    }
    SECTION("close to the smaller, which is far from where the numbers start") {
        origin = sources[1].position + Vec3(1.6 * small, -0.4 * small, 0.0);
        camera.distance = 4.0 * small / std::tan(0.35);
        radius = 8.0 * small;
    }
    camera.focus = origin;
    const SheetDescription sheet = describe(sources, origin, radius, 10.0);
    const Comparison result = compare_with_reference(*renderer, camera, sheet);
    INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                     << result.worst_beyond << " beyond a twentieth of a pixel");
    CHECK(result.compared > 9000);
    CHECK(result.uncovered == 0);
    CHECK(result.worst_beyond < 5.0e-5);
    CHECK(renderer->error_count() == 0);
}

// A black hole of ten solar masses with the star that goes round it in view: the scale is
// fitted to what can be seen of the hole's well, whose bottom is ten million times deeper.
TEST_CASE("the depth of the sheet is the CPU's where the bottom of a well is far below what the sheet shows",
          STF_RENDERER_TAG "[gpu][sheet][compact]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const double hole = 1.4e4;
    const std::vector<SheetSource> sources = {{Vec3::Zero(), hole, hole}, {Vec3(1.6e11, 1.2e11, 0.0), 1.4e3, 6.6e8}};
    OrbitCamera camera;
    camera.pitch = 1.55;
    camera.yaw = 0.3;
    camera.vertical_fov = 0.7;
    camera.orthographic = GENERATE(false, true);
    CAPTURE(camera.orthographic);
    Vec3 origin = Vec3::Zero();
    SECTION("centred on the hole") {}
    SECTION("centred beside it") {
        origin = Vec3(3.0e10, -2.0e10, 0.0);
    }
    camera.focus = origin;
    camera.distance = 6.0e11;
    SheetDescription sheet = describe(sources, origin, 5.0e11, 10.0);
    // From the rim to the level a third of a pixel from the hole (a pixel is 1.4e9 m): the
    // picture's colours hold depths up to the scale's full one, and the pixel the hole is in
    // is looked at half a pixel from it.
    sheet.reference = (hole / 4.0e8 - sheet.floor) / 1000.0;
    REQUIRE((stf::gfx::sheet_level(sheet, Vec3::Zero()) - sheet.floor) / sheet.reference > 1.0e7);
    const Comparison result = compare_with_reference(*renderer, camera, sheet);
    INFO("compared " << result.compared << " pixels; worst difference " << result.worst << " of the full depth, "
                     << result.worst_beyond << " beyond a twentieth of a pixel");
    CHECK(result.compared > 9000);
    CHECK(result.uncovered == 0);
    CHECK(result.worst_beyond < 5.0e-5);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the mesh of the sheet is pushed down by the depth", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 400;

    // Seen exactly edge-on: the flat part is a line across the middle, the well hangs below it.
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.distance = 1.0e9;
    camera.pitch = 0.0;
    camera.yaw = 0.0; // looking along -x; +y is to the right
    camera.vertical_fov = 0.5;

    // The body at the centre of the sheet, where the mesh is fine anyway; and away from it,
    // where it is the body's own patch of mesh that has to make the well.
    const bool at_centre = GENERATE(true, false);
    CAPTURE(at_centre);
    const Vec3 body = at_centre ? Vec3(Vec3::Zero()) : Vec3(0.0, 1.5e8, 0.0);
    const std::vector<SheetSource> sources = {{body, earth_gm, earth_radius}};

    const double deepest = 1.5e8;
    const SheetDescription sheet = describe(sources, Vec3::Zero(), 5.0e8, deepest);
    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_sheet(sheet);
    REQUIRE(frame.sheet.patches.size() == (at_centre ? 1U : 2U));
    const Image image = draw(*renderer, frame);

    // The bottom of the well is where the CPU puts the centre of the body.
    const Vec3 bottom = stf::gfx::embed_in_sheet(sheet, body);
    REQUIRE(std::abs(bottom.z() + deepest) < 1.0);
    const auto expected = stf::gfx::project_to_screen(camera, bottom, size, size);
    REQUIRE(expected.has_value());
    REQUIRE(expected->y > 300.0);

    int lowest = -1;
    int highest = -1;
    for (std::uint32_t y = 0; y < size; ++y) {
        bool drawn = false;
        for (std::uint32_t x = 0; x < size; ++x) {
            drawn = drawn || !is_background(image.pixel(x, y));
        }
        if (drawn) {
            lowest = static_cast<int>(y);
            if (highest < 0) {
                highest = static_cast<int>(y);
            }
        }
    }
    INFO("drawn from row " << highest << " to row " << lowest << "; the bottom should be at " << expected->y);
    // Nothing above the plane, and the lowest row drawn is the bottom of the well. (With the
    // body to one side, the far edge of its well reaches across the whole sheet, which then
    // lies a little below the plane everywhere that is not faded out.)
    CHECK(highest >= 198);
    CHECK(highest <= (at_centre ? 201 : 210));
    CHECK(std::abs(lowest + 0.5 - expected->y) < 1.5);

    // The well is under the body: near its bottom it is drawn in the body's column and not far from it.
    REQUIRE(lowest > 0);
    const auto row = static_cast<std::uint32_t>(lowest) - 2;
    const auto column = static_cast<std::uint32_t>(expected->x);
    CHECK_FALSE(is_background(image.pixel(column, row)));
    CHECK(is_background(image.pixel(column - 40, row)));
    CHECK(is_background(image.pixel(column + 40, row)));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("bodies placed on the sheet by the CPU sit in the surface the GPU draws", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 200;

    // A body the size of the Moon at the centre of the sheet, and away from it. There the
    // mesh around the centre is far too coarse for its well (cells of 20 000 km) and passes
    // high above the bottom: it has to make way for the body's own patch.
    const bool at_centre = GENERATE(true, false);
    CAPTURE(at_centre);
    const Vec3 body = at_centre ? Vec3(Vec3::Zero()) : Vec3(3.0e8, -2.0e8, 0.0);
    const std::vector<SheetSource> sources = {{body, moon_gm, moon_radius}};
    const SheetDescription sheet = describe(sources, Vec3::Zero(), 1.5e9, 1.5e8);
    const Vec3 on_surface = stf::gfx::embed_in_sheet(sheet, body);
    REQUIRE(std::abs(on_surface.z() + 1.5e8) < 1.0);
    const double ball = 0.3 * moon_radius; // fits in the rounded bottom of the well

    // Looking straight down the well from far above, through a long lens.
    OrbitCamera camera;
    camera.focus = on_surface;
    camera.distance = 6.0e8;
    camera.pitch = 1.553;
    camera.vertical_fov = 0.02;

    const auto centre_pixel = [&](const Vec3& ball_centre) {
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        builder.add_sphere(ball_centre, ball, red, true);
        const Image image = draw(*renderer, frame);
        const auto at = stf::gfx::project_to_screen(camera, ball_centre, size, size);
        REQUIRE(at.has_value());
        const auto pixel = image.pixel(static_cast<std::uint32_t>(at->x), static_cast<std::uint32_t>(at->y));
        return std::array<std::uint8_t, 4>{pixel[0], pixel[1], pixel[2], pixel[3]};
    };

    // Half sunk in the surface: its top shows. Wholly below the surface: hidden. Had the mesh
    // stayed above the bottom of the well, the first would be hidden too; had it gone too
    // deep, the second would show.
    CHECK(is_reddish(centre_pixel(on_surface)));
    CHECK_FALSE(is_reddish(centre_pixel(on_surface - Vec3(0.0, 0.0, 2.0 * ball))));
    CHECK(is_reddish(centre_pixel(on_surface + Vec3(0.0, 0.0, 2.0 * ball))));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("lines on the sheet are drawn where the CPU would put them", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 300;

    // A line across the well of a body, through the body itself and rising out of the plane
    // as it goes. Three cases:
    //   the body at the centre of the sheet;
    //   a small body far from the centre, 3000 of its radii away: only its own patch of the
    //   sheet has the numbers to say how far from it a point is;
    //   the same drawn as a dot fifteen times its size, which things are placed by.
    const int which = GENERATE(0, 1, 2);
    const bool flatten = GENERATE(false, true);
    const bool orthographic = GENERATE(false, true);
    CAPTURE(which, flatten, orthographic);
    const Vec3 body = which == 0 ? Vec3(Vec3::Zero()) : Vec3(4.0e9, 3.0e9, 0.0);
    const double radius = which == 0 ? earth_radius : moon_radius;
    std::vector<SheetSource> sources = {{body, which == 0 ? earth_gm : moon_gm, radius}};
    if (which == 2) {
        sources[0].drawn_radius = 15.0 * radius;
    }
    // The picture is 40 radii of the body (or of its dot) across.
    const double reach = 20.0 * std::max(radius, sources[0].drawn_radius);

    SheetDescription sheet = describe(sources, Vec3::Zero(), which == 0 ? 50.0 * reach : 1.0e10, 0.4 * reach);
    sheet.flatten = flatten;
    sheet.finest_detail = 0.002 * reach;

    OrbitCamera camera;
    camera.focus = stf::gfx::embed_in_sheet(sheet, body) + Vec3(0.0, 0.0, 0.2 * reach);
    camera.distance = 3.5 * reach;
    camera.pitch = 0.7;
    camera.yaw = 0.4;
    camera.vertical_fov = 0.6;
    camera.orthographic = orthographic;

    std::vector<double> xs;
    std::vector<double> ys;
    std::vector<double> zs;
    for (int i = 0; i <= 200; ++i) {
        const double along = -reach + 2.0 * reach * i / 200.0;
        xs.push_back(body.x() + along);
        ys.push_back(body.y() + 0.1 * along);
        zs.push_back(0.02 * reach * i / 200.0);
    }

    enum class Line { none, on_sheet, placed_by_cpu, not_placed };
    const auto picture = [&](Line line) {
        SceneFrame frame;
        frame.background = black;
        frame.line_width = 2.0F;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        std::vector<double> x = xs;
        std::vector<double> y = ys;
        std::vector<double> z = zs;
        if (line == Line::placed_by_cpu) {
            // Onto the sheet, then closer to the viewer by the same fraction of the distance
            // that the renderer draws lines on the sheet closer by: of the distance to the
            // point in perspective, of the camera's in an orthographic picture.
            const Vec3 eye = camera.eye();
            for (std::size_t i = 0; i < x.size(); ++i) {
                const Vec3 placed = stf::gfx::embed_in_sheet(sheet, Vec3(x[i], y[i], z[i]));
                const Vec3 closer = orthographic ? Vec3(placed - 0.004 * camera.distance * camera.forward())
                                                 : Vec3(eye + (placed - eye) / 1.004);
                x[i] = closer.x();
                y[i] = closer.y();
                z[i] = closer.z();
            }
        }
        if (line != Line::none) {
            builder.add_polyline({x, y, z}, x.size(), Vec3::Zero(), white, 1.0F, line == Line::on_sheet);
        }
        return draw(*renderer, frame);
    };

    const Image without = picture(Line::none);
    const Image on_sheet = picture(Line::on_sheet);
    const Image by_cpu = picture(Line::placed_by_cpu);
    const Image not_placed = picture(Line::not_placed);

    const long line_itself = difference(on_sheet, without);
    const long between_gpu_and_cpu = difference(on_sheet, by_cpu);
    const long from_unplaced = difference(on_sheet, not_placed);
    INFO("the line changes the picture by " << line_itself << "; GPU and CPU placement differ by "
                                            << between_gpu_and_cpu << "; placed and not placed differ by "
                                            << from_unplaced);
    CHECK(line_itself > 100000);                   // it is there
    CHECK(between_gpu_and_cpu * 50 < line_itself); // and where the CPU puts it
    CHECK(from_unplaced > line_itself);            // which is not where it started

    if (which == 2) {
        // The dot makes a difference: without it the line goes on down the well.
        SheetDescription to_the_bottom = sheet;
        std::vector<SheetSource> plain = sources;
        plain[0].drawn_radius = 0.0;
        to_the_bottom.sources = plain;
        const double with_dot = (body - stf::gfx::embed_in_sheet(sheet, body)).z();
        const double without_dot = (body - stf::gfx::embed_in_sheet(to_the_bottom, body)).z();
        CHECK(with_dot < 0.8 * without_dot);
    }
    CHECK(renderer->error_count() == 0);
}
