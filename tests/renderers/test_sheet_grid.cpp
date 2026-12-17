// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The grid of the sheet, how exactly it is drawn, its edge, and its lighting.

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

TEST_CASE("grid lines are drawn along the axes of the plane at the spacing given", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 400;

    // A flat sheet seen from straight above: 1000 km across the picture, a line every 20 km,
    // a main line every 200 km; of the lines every 2000 km, only those through the centre.
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.pitch = 1.55;
    camera.yaw = 0.0;
    camera.vertical_fov = 0.5;
    camera.distance = 0.5e6 / std::tan(0.25);

    SheetDescription sheet;
    sheet.radius = 1.0e7;
    sheet.finest_detail = 1.0e3;
    sheet.depth_scale = 1.0;
    sheet.grid_spacing = 2.0e4;

    const auto brightness_at = [&](const Image& image, const Vec3& point) {
        const auto at = stf::gfx::project_to_screen(camera, point, size, size);
        REQUIRE(at.has_value());
        return brightness(image.pixel(static_cast<std::uint32_t>(at->x), static_cast<std::uint32_t>(at->y)));
    };
    const auto picture = [&](double minor_strength, double main_strength = 1.0) {
        sheet.grid_minor_strength = minor_strength;
        sheet.grid_main_strength = main_strength;
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        return draw(*renderer, frame);
    };

    const Vec3 in_a_cell(1.1e5, 0.7e5, 0.0);      // the middle of a cell
    const Vec3 on_a_line(1.2e5, 0.7e5, 0.0);      // on a line along v, between crossings
    const Vec3 on_the_other(1.1e5, 0.8e5, 0.0);   // on a line along u
    const Vec3 on_a_main_line(2.0e5, 0.7e5, 0.0); // on every tenth line
    const Vec3 at_the_centre(0.0, 0.3e5, 0.0);    // lines are counted from the centre of the sheet: every hundredth

    const Image all = picture(1.0);
    const int plain = brightness_at(all, in_a_cell);
    CHECK(plain > 30); // the surface itself is visible
    CHECK(brightness_at(all, on_a_line) > plain + 150);
    CHECK(brightness_at(all, on_the_other) > plain + 150);
    CHECK(brightness_at(all, on_a_main_line) > plain + 150);
    CHECK(brightness_at(all, at_the_centre) > plain + 150);

    // With the lines in between turned off, only the main ones remain.
    const Image main_only = picture(0.0);
    CHECK(brightness_at(main_only, in_a_cell) == plain);
    CHECK(brightness_at(main_only, on_a_line) == plain);
    CHECK(brightness_at(main_only, on_the_other) == plain);
    CHECK(brightness_at(main_only, on_a_main_line) > plain + 150);
    CHECK(brightness_at(main_only, at_the_centre) > plain + 150);

    // Half strength is in between.
    const Image half = picture(0.5);
    CHECK(brightness_at(half, on_a_line) > plain + 50);
    CHECK(brightness_at(half, on_a_line) < brightness_at(all, on_a_line) - 50);
    CHECK(brightness_at(half, on_a_main_line) == brightness_at(all, on_a_main_line));

    // The main lines have a strength of their own; every hundredth line is always whole.
    const Image faint_main = picture(0.0, 0.5);
    CHECK(brightness_at(faint_main, on_a_line) == plain);
    CHECK(brightness_at(faint_main, on_a_main_line) > plain + 50);
    CHECK(brightness_at(faint_main, on_a_main_line) < brightness_at(all, on_a_main_line) - 50);
    CHECK(brightness_at(faint_main, at_the_centre) == brightness_at(all, at_the_centre));
    const Image hundredths_only = picture(0.0, 0.0);
    CHECK(brightness_at(hundredths_only, on_a_main_line) == plain);
    CHECK(brightness_at(hundredths_only, at_the_centre) > plain + 150);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("grid lines are where they belong in a patch far from the centre of the sheet",
          STF_RENDERER_TAG "[gpu][sheet]") {
    // With all of the shaders' arithmetic as written, and with only that of the shaders that
    // place things: where a line is drawn is theirs to say.
    const stf::gfx::ShaderMath math = GENERATE(stf::gfx::ShaderMath::exact, stf::gfx::ShaderMath::exact_geometry);
    CAPTURE(stf::gfx::to_string(math));
    const std::unique_ptr<Renderer> renderer = make_renderer(math);
    constexpr std::uint32_t size = 400;

    // A planet thirty astronomical units from its star has a patch of the mesh to itself, a
    // third of that distance in radius. Two cases:
    //   a sheet that is as good as flat (a metre deep at most), seen from above: a grid line
    //   is a straight line of the plane;
    //   a sheet as the application draws it, with the star's well billions of kilometres
    //   deep, seen at an angle: where a line appears depends on how far down the mesh is
    //   pushed there, which the vertex shader works out for each point of the mesh.
    const bool deep = GENERATE(false, true);
    CAPTURE(deep);
    const Vec3 planet(2.5e12, -3.7e12, 0.0);
    const std::vector<SheetSource> sources = {{Vec3::Zero(), sun_gm, sun_radius}, {planet, 0.076, 2.4622e7}};
    SheetDescription sheet = describe(sources, Vec3::Zero(), 5.0e13, deep ? 4.0e12 : 1.0);
    sheet.finest_detail = 7.0e9;
    sheet.grid_spacing = 2.0e11;
    sheet.opacity = 1.0;

    // Two billion kilometres across the picture: five million to a pixel, forty pixels or
    // more from one line to the next. The whole picture is inside the planet's patch.
    OrbitCamera camera;
    camera.focus = stf::gfx::embed_in_sheet(sheet, planet + Vec3(0.3e11, 0.7e11, 0.0));
    camera.pitch = deep ? 0.6 : 1.55;
    camera.yaw = deep ? 0.5 : 0.0;
    camera.vertical_fov = 0.5;
    camera.distance = 1.0e12 / std::tan(0.25);

    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_sheet(sheet);
    REQUIRE(frame.sheet.patches.size() == 2);
    REQUIRE(frame.sheet.patches[1].outer_radius > 1.3e12F);
    const Image image = draw(*renderer, frame);

    // Where a line crosses a row (or a column) of pixels: the middle of its brightness there.
    const auto middle_of_line = [&](int fixed, double expected, bool along_x) -> std::optional<double> {
        const int centre = static_cast<int>(std::floor(expected));
        if (fixed < 0 || fixed >= static_cast<int>(size) || centre < 6 || centre + 6 >= static_cast<int>(size)) {
            return std::nullopt;
        }
        const auto level = [&](int at) {
            return along_x ? brightness(image.pixel(static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(fixed)))
                           : brightness(image.pixel(static_cast<std::uint32_t>(fixed), static_cast<std::uint32_t>(at)));
        };
        const int plain = std::min(level(centre - 6), level(centre + 6)); // the surface beside the line
        double weight = 0.0;
        double moment = 0.0;
        for (int at = centre - 4; at <= centre + 4; ++at) {
            const double above = std::max(level(at) - plain, 0);
            weight += above;
            moment += above * (at + 0.5);
        }
        if (weight < 100.0) {
            return std::nullopt; // no line here
        }
        return moment / weight;
    };

    int measured = 0;
    double worst = 0.0;
    for (int line = -8; line <= 8; ++line) {
        for (int between = -8; between <= 8; ++between) {
            for (const int axis : {0, 1}) {
                // On line number `line` from the planet's nearest, halfway between two crossings.
                Vec3 point = Vec3::Zero();
                point[axis] = sheet.grid_spacing * (std::round(planet[axis] / sheet.grid_spacing) + line);
                point[1 - axis] =
                    sheet.grid_spacing * (std::round(planet[1 - axis] / sheet.grid_spacing) + between + 0.5);
                if ((point - planet).norm() < 1.5e11) {
                    continue; // the planet's own well: the mesh is finer there than these lines are apart
                }
                Vec3 next = point; // a little further along the line
                next[1 - axis] += 1.0e9;
                const auto at = stf::gfx::project_to_screen(camera, stf::gfx::embed_in_sheet(sheet, point), size, size);
                const auto towards =
                    stf::gfx::project_to_screen(camera, stf::gfx::embed_in_sheet(sheet, next), size, size);
                if (!at || !towards) {
                    continue;
                }
                // The line is crossed along whichever of the picture's axes it runs less along,
                // in the row or column of pixels the point is in.
                const double run_x = towards->x - at->x;
                const double run_y = towards->y - at->y;
                const bool along_x = std::abs(run_y) > std::abs(run_x);
                const int fixed = static_cast<int>(std::floor(along_x ? at->y : at->x));
                const double to_middle = fixed + 0.5 - (along_x ? at->y : at->x);
                const double expected = along_x ? at->x + to_middle * run_x / run_y : at->y + to_middle * run_y / run_x;
                const auto found = middle_of_line(fixed, expected, along_x);
                if (!found) {
                    continue;
                }
                worst = std::max(worst, std::abs(*found - expected));
                ++measured;
            }
        }
    }
    INFO("lines measured at " << measured << " places; the worst is " << worst << " pixels from where it belongs");
    CHECK(measured > 100);
    CHECK(worst < 0.2);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("with exact geometry the sheet's lines stay where they are and its shading barely differs",
          STF_RENDERER_TAG "[gpu][sheet]") {
    // The sheet of the test before, deep and seen at an angle, far from its centre: drawn
    // with every setting of the shaders' arithmetic and compared with the exact picture.
    constexpr std::uint32_t size = 400;
    const Vec3 planet(2.5e12, -3.7e12, 0.0);
    const std::vector<SheetSource> sources = {{Vec3::Zero(), sun_gm, sun_radius}, {planet, 0.076, 2.4622e7}};
    SheetDescription sheet = describe(sources, Vec3::Zero(), 5.0e13, 4.0e12);
    sheet.finest_detail = 7.0e9;
    sheet.grid_spacing = 2.0e11;
    sheet.opacity = 1.0;
    OrbitCamera camera;
    camera.focus = stf::gfx::embed_in_sheet(sheet, planet + Vec3(0.3e11, 0.7e11, 0.0));
    camera.pitch = 0.6;
    camera.yaw = 0.5;
    camera.vertical_fov = 0.5;
    camera.distance = 1.0e12 / std::tan(0.25);
    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_sheet(sheet);

    std::vector<Image> pictures;
    stf::gfx::GpuApi api = stf::gfx::GpuApi::automatic;
    for (const stf::gfx::ShaderMath math : stf::gfx::all_shader_math()) {
        const std::unique_ptr<Renderer> renderer = make_renderer(math); // one at a time: bgfx has no more
        api = renderer->adapter().api;
        pictures.push_back(draw(*renderer, frame));
        CHECK(renderer->error_count() == 0);
    }
    REQUIRE(pictures.size() == 3); // exact, exact geometry, fast

    struct Difference {
        double differing = 0.0; // share of the pixels that are not the same
        double far_apart = 0.0; // share that differ by more than 16 levels: a line that is elsewhere
        double mean = 0.0;      // levels, over all pixels and colours
    };
    const auto against_exact = [&](const Image& other) {
        Difference difference;
        const std::size_t pixels = std::size_t{size} * size;
        for (std::size_t pixel = 0; pixel < pixels; ++pixel) {
            int most = 0;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const int apart =
                    std::abs(int{pictures[0].rgba[4 * pixel + channel]} - int{other.rgba[4 * pixel + channel]});
                most = std::max(most, apart);
                difference.mean += apart;
            }
            difference.differing += most > 0 ? 1.0 : 0.0;
            difference.far_apart += most > 16 ? 1.0 : 0.0;
        }
        difference.differing /= static_cast<double>(pixels);
        difference.far_apart /= static_cast<double>(pixels);
        difference.mean /= static_cast<double>(3 * pixels);
        return difference;
    };
    const Difference geometry = against_exact(pictures[1]);
    const Difference fast = against_exact(pictures[2]);
    INFO("exact geometry against exact: " << 100.0 * geometry.differing << " % of the pixels differ, "
                                          << 100.0 * geometry.far_apart << " % by more than 16 levels, mean "
                                          << geometry.mean << " levels; fast against exact: " << 100.0 * fast.differing
                                          << " %, " << 100.0 * fast.far_apart << " %, mean " << fast.mean);
    // No line is elsewhere, and the shading is the same to a fraction of a level.
    CHECK(geometry.far_apart < 0.0005);
    CHECK(geometry.mean < 0.2);
    if (api == stf::gfx::GpuApi::metal) {
        // Where the renderers have the means to ask (see RendererOptions::shader_math): the
        // shaders that colour are indeed left to the GPU, which is what the setting is for.
        // On an Apple GPU an eighth of the pixels then differ, by a level or two, as they do
        // with fast arithmetic.
        CHECK(geometry.differing > 0.01);
        CHECK(fast.differing > 0.01);
        // And what the setting is there to prevent: bgfx leaves Metal at its fastest, which
        // moves the lines of this picture by pixels. (Dawn's own choice for Metal does not.)
        if (std::string_view(STF_TEST_RENDERER) == "bgfx") {
            CHECK(fast.far_apart > 0.01);
        }
    }
}

TEST_CASE("the sheet fades out towards its edge and ends there", STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 200;
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.pitch = 1.55;
    camera.vertical_fov = 0.5;
    camera.distance = 1.5e6 / std::tan(0.25); // 3000 km across the picture

    SheetDescription sheet;
    sheet.radius = 1.0e6;
    sheet.finest_detail = 1.0e3;
    sheet.depth_scale = 1.0;
    sheet.grid_spacing = 1.0e9; // no lines in view

    SceneFrame frame;
    frame.background = Color{0.0F, 0.0F, 0.0F, 1.0F};
    SceneBuilder builder(frame, camera, size, size);
    builder.set_sheet(sheet);
    const Image image = draw(*renderer, frame);
    // Along a line 300 km to one side of the centre, clear of the two lines through it.
    const auto at = [&](double x) {
        const auto point = stf::gfx::project_to_screen(camera, Vec3(x, 3.0e5, 0.0), size, size);
        REQUIRE(point.has_value());
        return brightness(image.pixel(static_cast<std::uint32_t>(point->x), static_cast<std::uint32_t>(point->y)));
    };
    const int inside = at(1.0e5);
    CHECK(inside > 30);
    CHECK(at(4.0e5) == inside);     // full strength over the inner half (here 500 km from the centre)
    CHECK(at(7.0e5) < inside - 20); // fading (760 km)
    CHECK(at(7.0e5) > 0);
    CHECK(at(8.5e5) < at(7.0e5) - 20);
    CHECK(at(1.05e6) == 0); // beyond the edge: nothing
    CHECK(at(-1.2e6) == 0);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the sheet has a top that its lamp lights and an underside that is evenly dim",
          STF_RENDERER_TAG "[gpu][sheet]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    constexpr std::uint32_t size = 100;

    SheetDescription sheet; // level, opaque, no lines in view
    sheet.radius = 1.0e6;
    sheet.finest_detail = 1.0e3;
    sheet.depth_scale = 1.0;
    sheet.grid_spacing = 1.0e9;
    sheet.opacity = 1.0;

    // The middle of the picture, looking at a place on the sheet from above or from below.
    const auto seen_at_pitch = [&](double pitch) {
        OrbitCamera camera;
        camera.focus = Vec3(1.0e5, 2.0e5, 0.0);
        camera.pitch = pitch;
        camera.vertical_fov = 0.5;
        camera.distance = 2.0e5 / std::tan(0.25);
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        const Image image = draw(*renderer, frame);
        return brightness(image.pixel(size / 2, size / 2));
    };
    const int top = seen_at_pitch(1.1);
    const int underside = seen_at_pitch(-1.1);
    INFO("brightness of the top " << top << ", of the underside " << underside);
    // A level sheet has 0.90 of its lamp's light on top and 0.50 underneath. Of the colour
    // (0.10, 0.15, 0.26), with light counted in linear values, that is (24, 36, 63) and
    // (16, 25, 46) as stored: 123 and 87 in sum.
    CHECK(std::abs(top - 123) <= 4);
    CHECK(std::abs(underside - 87) <= 4);
    CHECK(renderer->error_count() == 0);
}
