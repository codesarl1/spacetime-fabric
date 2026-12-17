// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The shells as the GPU draws them, against the same thing worked out on the CPU in double
// precision. Offscreen pictures, read back.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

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
#include <vector>

#include "renderer_under_test.hpp"

import stf.core;
import stf.gfx;
import stf.renderers;
import stf.spacetime;

using stf::Vec3;
using stf::gfx::Color;
using stf::gfx::Image;
using stf::gfx::OrbitCamera;
using stf::gfx::Renderer;
using stf::gfx::SceneBuilder;
using stf::gfx::SceneFrame;
using stf::gfx::ShellDescription;
using stf::gfx::ShellPart;
using stf::gfx::ShellPatch;

namespace {

constexpr Color black{0.0F, 0.0F, 0.0F, 1.0F};
constexpr std::uint32_t size = 400;
using Rgb = std::array<float, 3>;
constexpr Rgb white = {1.0F, 1.0F, 1.0F};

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

// Looks at the origin from a thousand metres away.
OrbitCamera a_camera(bool orthographic = false) {
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.distance = 1000.0;
    camera.yaw = 0.4;
    camera.pitch = 0.3;
    camera.orthographic = orthographic;
    return camera;
}

// A flat, four-cornered piece of a shell: the corners center +- u +- v; it faces u x v.
struct Flat {
    Vec3 center;
    Vec3 normal;
    Rgb color;
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<std::uint32_t> triangles = {0, 1, 2, 0, 2, 3};
    std::vector<ShellPart> parts;

    Flat(const Vec3& middle, const Vec3& u, const Vec3& v, const Rgb& colour)
        : center(middle), normal(u.cross(v).normalized()), color(colour),
          positions{middle - u - v, middle + u - v, middle + u + v, middle - u + v}, normals(4, normal),
          parts{{.first_vertex = 0, .vertex_count = 4, .color = colour}} {}

    // As a patch of the ball around `middle`.
    [[nodiscard]] ShellPatch in_ball(const Vec3& middle, double radius) const {
        return {.center = middle,
                .radius = radius,
                .positions = positions,
                .normals = normals,
                .triangles = triangles,
                .parts = parts};
    }
};

// A piece that faces the camera, around `middle`, turned by `turn` [rad] about the camera's up.
Flat facing(const OrbitCamera& camera, const Vec3& middle, double half_size, const Rgb& color, double turn = 0.0) {
    const Vec3 across = std::cos(turn) * camera.right() + std::sin(turn) * camera.forward();
    return {middle, half_size * across, half_size * camera.up(), color};
}

// A plane that is nowhere near, and no line where shells cross it.
ShellDescription describe(std::span<const ShellPatch> patches, double opacity = 1.0) {
    return {.patches = patches,
            .opacity = opacity,
            .plane_origin = Vec3(0.0, 0.0, -1.0e9),
            .plane_normal = Vec3::UnitZ(),
            .cut = false,
            .plane_line = 0.0};
}

Image draw_shells(Renderer& renderer, const OrbitCamera& camera, const ShellDescription& shells,
                  Color background = black) {
    SceneFrame frame;
    frame.background = background;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_shells(shells);
    return draw(renderer, frame);
}

// What the piece adds to the pixel (x, y) of a picture, as the CPU works it out: red, green, blue of 255.
std::array<double, 3> light_of(const OrbitCamera& camera, const ShellDescription& shells, std::size_t patch,
                               const Flat& piece, std::uint32_t x, std::uint32_t y) {
    const stf::gfx::Ray sight = stf::gfx::sight_line(camera, x + 0.5, y + 0.5, size, size);
    const double t = (piece.center - sight.origin).dot(piece.normal) / sight.direction.dot(piece.normal);
    const Vec3 point = sight.origin + t * sight.direction;
    const double share = stf::gfx::shell_share(shells.patches, patch, point);
    const double brightness = stf::gfx::shell_brightness(piece.normal.dot(-sight.direction), shells.opacity);
    return {255.0 * double{piece.color[0]} * share * brightness, 255.0 * double{piece.color[1]} * share * brightness,
            255.0 * double{piece.color[2]} * share * brightness};
}

void check_pixel(const Image& image, std::uint32_t x, std::uint32_t y, const std::array<double, 3>& expected,
                 double within = 2.0) {
    CAPTURE(x, y);
    const auto pixel = image.pixel(x, y);
    for (std::size_t channel = 0; channel < 3; ++channel) {
        CAPTURE(channel, int{pixel[channel]}, expected[channel]);
        CHECK(std::abs(pixel[channel] - std::min(expected[channel], 255.0)) <= within);
    }
}

std::array<double, 3> sum(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

int brightness(std::span<const std::uint8_t, 4> pixel) {
    return int{pixel[0]} + int{pixel[1]} + int{pixel[2]};
}

// The pixel a point of the world is drawn in.
std::array<std::uint32_t, 2> pixel_of(const OrbitCamera& camera, const Vec3& world) {
    const auto at = stf::gfx::project_to_screen(camera, world, size, size);
    REQUIRE(at.has_value());
    return {static_cast<std::uint32_t>(std::floor(at->x)), static_cast<std::uint32_t>(std::floor(at->y))};
}

} // namespace

TEST_CASE("a shell is faint where it is seen face on and bright where the line of sight grazes it",
          STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const bool orthographic = GENERATE(false, true);
    const double turn = GENERATE(0.0, 0.6, 1.0471975511965976, 1.4, -1.2);
    CAPTURE(orthographic, turn);
    const OrbitCamera camera = a_camera(orthographic);
    const Rgb color = {1.0F, 0.6F, 0.2F};

    const Flat piece = facing(camera, Vec3::Zero(), 150.0, color, turn);
    const std::array<ShellPatch, 1> patches = {piece.in_ball(Vec3::Zero(), 5000.0)};
    const ShellDescription shells = describe(patches, 0.8);
    const Image image = draw_shells(*renderer, camera, shells);

    // In the middle of the picture the line of sight is the camera's direction.
    const double expected = stf::gfx::shell_brightness(std::cos(turn), 0.8);
    check_pixel(image, 200, 200, {255.0 * expected, 255.0 * 0.6 * expected, 255.0 * 0.2 * expected});
    if (turn == 0.0) {
        check_pixel(image, 200, 200, {51.0, 30.6, 10.2}); // a quarter of the opacity
    }
    // Everywhere on it: as the CPU says. (Its edges are left out, where a pixel is part
    // shell: what is looked at is the upright rectangle of pixels within the middle 85
    // hundredths of the piece.)
    const Vec3 across = std::cos(turn) * camera.right() + std::sin(turn) * camera.forward();
    std::uint32_t left = 0;
    std::uint32_t right = size;
    std::uint32_t top = 0;
    std::uint32_t bottom = size;
    for (const double u : {-1.0, 1.0}) {
        for (const double v : {-1.0, 1.0}) {
            const auto corner = pixel_of(camera, 0.85 * 150.0 * (u * across + v * camera.up()));
            const bool on_the_left = corner[0] < 200;
            const bool above = corner[1] < 200;
            left = on_the_left ? std::max(left, corner[0]) : left;
            right = on_the_left ? right : std::min(right, corner[0]);
            top = above ? std::max(top, corner[1]) : top;
            bottom = above ? bottom : std::min(bottom, corner[1]);
        }
    }
    REQUIRE(left < 200);
    REQUIRE(right > 200);
    REQUIRE(top < 140);
    REQUIRE(bottom > 260);
    int checked = 0;
    for (std::uint32_t y = top; y <= bottom; y += 9) {
        for (std::uint32_t x = left; x <= right; x += 3) {
            check_pixel(image, x, y, light_of(camera, shells, 0, piece, x, y));
            ++checked;
        }
    }
    CHECK(checked > 40);
    // Beside it, nothing.
    CHECK(brightness(image.pixel(8, 200)) == 0);
    CHECK(brightness(image.pixel(200, 8)) == 0);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("shells add their light to what is there, and to each other's", STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const OrbitCamera camera = a_camera(true);
    // Two pieces, one behind the other and half beside it.
    const Flat near = facing(camera, -100.0 * camera.forward() - 60.0 * camera.right(), 100.0, {0.8F, 0.2F, 0.1F});
    const Flat far = facing(camera, 100.0 * camera.forward() + 60.0 * camera.right(), 100.0, {0.1F, 0.3F, 0.9F});
    Flat both = near;
    both.positions.insert(both.positions.end(), far.positions.begin(), far.positions.end());
    both.normals.insert(both.normals.end(), far.normals.begin(), far.normals.end());
    both.triangles.insert(both.triangles.end(), {4, 5, 6, 4, 6, 7});
    both.parts.push_back({.first_vertex = 4, .vertex_count = 4, .color = far.color});
    const std::array<ShellPatch, 1> patches = {both.in_ball(Vec3::Zero(), 5000.0)};
    const ShellDescription shells = describe(patches, 1.0);

    const Color grey{0.1F, 0.2F, 0.1F, 1.0F};
    const std::array<double, 3> ground = {25.5, 51.0, 25.5};
    const Image image = draw_shells(*renderer, camera, shells, grey);

    const std::uint32_t row = 200;
    const std::uint32_t only_near = pixel_of(camera, -120.0 * camera.right())[0];
    const std::uint32_t in_both = 200;
    const std::uint32_t only_far = pixel_of(camera, 120.0 * camera.right())[0];
    const std::array<double, 3> of_near = light_of(camera, shells, 0, near, in_both, row);
    const std::array<double, 3> of_far = light_of(camera, shells, 0, far, in_both, row);
    CHECK(of_near[0] == 255.0 * double{0.8F} * 0.25);
    check_pixel(image, only_near, row, sum(ground, of_near));
    check_pixel(image, only_far, row, sum(ground, of_far));
    check_pixel(image, in_both, row, sum(ground, sum(of_near, of_far)));
    check_pixel(image, 8, 8, ground);

    // No more light than there can be: full where the sum is more.
    Flat aslant_near = facing(camera, -100.0 * camera.forward(), 100.0, white, 1.45);
    const Flat aslant_far = facing(camera, 100.0 * camera.forward(), 100.0, white, 1.45);
    aslant_near.positions.insert(aslant_near.positions.end(), aslant_far.positions.begin(), aslant_far.positions.end());
    aslant_near.normals.insert(aslant_near.normals.end(), aslant_far.normals.begin(), aslant_far.normals.end());
    aslant_near.triangles.insert(aslant_near.triangles.end(), {4, 5, 6, 4, 6, 7});
    aslant_near.parts = {{.first_vertex = 0, .vertex_count = 8, .color = white}};
    const std::array<ShellPatch, 1> grazed = {aslant_near.in_ball(Vec3::Zero(), 5000.0)};
    const Image full = draw_shells(*renderer, camera, describe(grazed, 1.0), grey);
    // Each adds 0.25 + 0.75 (1 - cos 1.45)^2 = 0.83 of full white: two of them, more than there is.
    check_pixel(full, 200, 200, {255.0, 255.0, 255.0}, 0.0);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("what two grids found of one shell is drawn once", STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const OrbitCamera camera = a_camera(GENERATE(false, true));
    const Rgb color = {0.2F, 1.0F, 0.6F};
    const Flat piece = facing(camera, Vec3::Zero(), 300.0, color);
    // The whole view's ball, in whose core the piece lies, and a small one on the piece: the
    // same piece was found in both.
    const Vec3 small = 120.0 * camera.right() + 40.0 * camera.up();
    const std::array<ShellPatch, 1> once = {piece.in_ball(Vec3::Zero(), 600.0)};
    const std::array<ShellPatch, 2> twice = {piece.in_ball(Vec3::Zero(), 600.0), piece.in_ball(small, 100.0)};
    const ShellDescription one = describe(once);
    const ShellDescription two = describe(twice);
    const Image alone = draw_shells(*renderer, camera, one);
    const Image together = draw_shells(*renderer, camera, two);

    // The same picture: in the small ball's core, where only its patch is drawn; outside it,
    // where only the whole view's is; and between, where each is drawn in part.
    int core = 0;
    int between = 0;
    int outside = 0;
    for (std::uint32_t y = 60; y < 340; y += 2) {
        for (std::uint32_t x = 60; x < 340; x += 2) {
            const stf::gfx::Ray sight = stf::gfx::sight_line(camera, x + 0.5, y + 0.5, size, size);
            const double t = (piece.center - sight.origin).dot(piece.normal) / sight.direction.dot(piece.normal);
            const double share = stf::gfx::shell_share(two.patches, 1, sight.origin + t * sight.direction);
            (share == 1.0 ? core : share == 0.0 ? outside : between) += 1;
            const auto expected = alone.pixel(x, y);
            REQUIRE(brightness(expected) > 100);
            check_pixel(
                together, x, y,
                {static_cast<double>(expected[0]), static_cast<double>(expected[1]), static_cast<double>(expected[2])});
            // And it is what the CPU says each of the two adds.
            check_pixel(together, x, y,
                        sum(light_of(camera, two, 0, piece, x, y), light_of(camera, two, 1, piece, x, y)));
        }
    }
    CHECK(core > 500);
    CHECK(between > 300);
    CHECK(outside > 5000);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("towards the edge of their ball shells fade out", STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const OrbitCamera camera = a_camera(true);
    // A piece larger than its ball, whose middle is beside the piece's.
    const Flat piece = facing(camera, Vec3::Zero(), 340.0, white);
    const Vec3 middle = 30.0 * camera.right() - 20.0 * camera.up();
    const std::array<ShellPatch, 1> patches = {piece.in_ball(middle, 300.0)};
    const ShellDescription shells = describe(patches, 1.0);
    const Image image = draw_shells(*renderer, camera, shells);

    const auto at = [&](const Vec3& world) {
        const auto pixel = pixel_of(camera, world);
        return image.pixel(pixel[0], pixel[1])[0];
    };
    // All of it in the inner eight tenths, half of it at nine tenths, none from the edge on.
    const double whole = 255.0 * 0.25;
    CHECK(std::abs(at(middle) - whole) <= 1.0);
    CHECK(std::abs(at(middle + 235.0 * camera.right()) - whole) <= 1.0);
    CHECK(std::abs(at(middle - 235.0 * camera.up()) - whole) <= 1.0);
    CHECK(std::abs(at(middle + 270.0 * camera.up()) - 0.5 * whole) <= 3.0);
    CHECK(std::abs(at(middle - 270.0 * camera.right()) - 0.5 * whole) <= 3.0);
    CHECK(at(middle + 302.0 * camera.right()) == 0);
    CHECK(at(middle - 302.0 * camera.up()) == 0);
    // Everywhere: as the CPU says.
    for (std::uint32_t y = 30; y < 370; y += 5) {
        for (std::uint32_t x = 30; x < 370; x += 5) {
            check_pixel(image, x, y, light_of(camera, shells, 0, piece, x, y), 3.0);
        }
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("where a shell crosses the plane a line is drawn, and cut open only what is below is",
          STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const OrbitCamera camera = a_camera(GENERATE(false, true));
    const Rgb color = {0.2F, 0.6F, 1.0F};
    const Flat piece = facing(camera, Vec3::Zero(), 200.0, color);
    const std::array<ShellPatch, 1> patches = {piece.in_ball(Vec3::Zero(), 5000.0)};
    // The plane through the middle of the picture, seen edge on: it crosses the piece in
    // the line between rows 199 and 200. Up in the picture is above the plane.
    ShellDescription shells = describe(patches, 0.8);
    shells.plane_origin = Vec3::Zero();
    shells.plane_normal = camera.up();
    const std::array<double, 3> faint = {255.0 * 0.2 * 0.2, 255.0 * 0.6 * 0.2, 255.0 * 0.2};
    const std::array<double, 3> full = {255.0 * 0.2, 255.0 * 0.6, 255.0};

    SECTION("no line unless asked for") {
        const Image image = draw_shells(*renderer, camera, shells);
        for (const std::uint32_t y : {150U, 197U, 198U, 199U, 200U, 201U, 202U, 250U}) {
            check_pixel(image, 200, y, faint);
        }
    }
    SECTION("the line: a pixel and a half wide, as strong as asked") {
        const double strength = GENERATE(1.0, 0.5);
        shells.plane_line = strength;
        const Image image = draw_shells(*renderer, camera, shells);
        const std::array<double, 3> line = {strength * full[0], strength * full[1], strength * full[2]};
        for (const std::uint32_t x : {120U, 200U, 280U}) {
            check_pixel(image, x, 199, line);
            check_pixel(image, x, 200, line);
            // Two pixels away it is over; in between it fades.
            check_pixel(image, x, 197, faint);
            check_pixel(image, x, 202, faint);
            CHECK(image.pixel(x, 198)[2] >= image.pixel(x, 197)[2]);
            CHECK(image.pixel(x, 198)[2] <= image.pixel(x, 199)[2]);
        }
        // A line weaker than the shell is there does not darken it.
        shells.plane_line = 0.1;
        const Image weak = draw_shells(*renderer, camera, shells);
        check_pixel(weak, 200, 199, faint);
    }
    SECTION("cut open: nothing above the plane") {
        shells.cut = true;
        shells.plane_line = 1.0;
        const Image image = draw_shells(*renderer, camera, shells);
        for (const std::uint32_t x : {120U, 200U, 280U}) {
            for (const std::uint32_t y : {110U, 150U, 198U, 199U}) {
                CAPTURE(x, y);
                CHECK(brightness(image.pixel(x, y)) == 0);
            }
            check_pixel(image, x, 200, full); // the cut edge, drawn as the line
            check_pixel(image, x, 202, faint);
            check_pixel(image, x, 250, faint);
        }
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("shells are hidden behind bodies, shine in front of them and hide nothing",
          STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const OrbitCamera camera = a_camera();
    const Rgb color = {0.2F, 0.4F, 0.2F};
    const Color body{0.3F, 0.3F, 0.3F, 1.0F};
    const Color line{0.0F, 0.0F, 0.4F, 1.0F};

    // A body in the middle; a piece of shell in front of it or behind it, wider than the body.
    const auto picture = [&](std::optional<double> shell_away, bool with_line) {
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.add_sphere(Vec3::Zero(), 60.0, body, false);
        stf::Vec3Array points;
        points.push_back(-300.0 * camera.right() + 150.0 * camera.up() + 150.0 * camera.forward());
        points.push_back(300.0 * camera.right() + 150.0 * camera.up() + 150.0 * camera.forward());
        if (with_line) {
            builder.add_polyline(std::as_const(points).view(), 2, Vec3::Zero(), line);
        }
        frame.line_width = 3.0F;
        const Flat piece = facing(camera, shell_away.value_or(0.0) * camera.forward(), 200.0, color);
        const std::array<ShellPatch, 1> patches = {piece.in_ball(Vec3::Zero(), 5000.0)};
        if (shell_away) {
            builder.set_shells(describe(patches));
        }
        return draw(*renderer, frame);
    };
    const Image bare = picture(std::nullopt, true);
    const Image in_front = picture(-120.0, true);
    const Image behind = picture(120.0, true);

    const std::array<double, 3> light = {255.0 * 0.2 * 0.25, 255.0 * 0.4 * 0.25, 255.0 * 0.2 * 0.25};
    const auto of = [](const Image& image, std::uint32_t x, std::uint32_t y) {
        const auto pixel = image.pixel(x, y);
        return std::array<double, 3>{static_cast<double>(pixel[0]), static_cast<double>(pixel[1]),
                                     static_cast<double>(pixel[2])};
    };
    // On the body: its own colour, and the shell's light on top if the shell is in front.
    REQUIRE(brightness(bare.pixel(200, 200)) > 150);
    check_pixel(in_front, 200, 200, sum(of(bare, 200, 200), light));
    check_pixel(behind, 200, 200, of(bare, 200, 200), 0.0);
    check_pixel(in_front, 215, 190, sum(of(bare, 215, 190), light));
    check_pixel(behind, 215, 190, of(bare, 215, 190), 0.0);
    // Beside the body both show.
    const std::uint32_t beside = pixel_of(camera, 130.0 * camera.right())[0];
    REQUIRE(brightness(bare.pixel(beside, 200)) == 0);
    check_pixel(in_front, beside, 200, light);
    check_pixel(behind, beside, 200, light);

    // The line is behind both pieces: it shows through them, with their light on it.
    const auto on_line = pixel_of(camera, 100.0 * camera.right() + 150.0 * camera.up() + 150.0 * camera.forward());
    REQUIRE(bare.pixel(on_line[0], on_line[1])[2] > 95);
    check_pixel(in_front, on_line[0], on_line[1], sum(of(bare, on_line[0], on_line[1]), light));
    check_pixel(behind, on_line[0], on_line[1], sum(of(bare, on_line[0], on_line[1]), light));
    // And a shell in front of the body does not keep the body from being drawn, whatever the order.
    CHECK(brightness(in_front.pixel(200, 200)) > brightness(bare.pixel(200, 200)));

    // A frame without shells after one with them has none.
    const Image after = picture(std::nullopt, true);
    for (std::uint32_t y = 0; y < size; y += 3) {
        for (std::uint32_t x = 0; x < size; x += 3) {
            REQUIRE(brightness(after.pixel(x, y)) == brightness(bare.pixel(x, y)));
        }
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("shells far from the origin are drawn where they are", STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    // The same pieces around the origin and as far from it as the Earth is from the Sun,
    // where single precision could not tell places 8 km apart: 150 m apart, seen from 1 km.
    const auto picture = [&](const Vec3& where) {
        OrbitCamera camera = a_camera();
        camera.focus = where;
        const Flat left = facing(camera, where - 75.0 * camera.right(), 60.0, {1.0F, 0.5F, 0.0F}, 0.5);
        const Flat right = facing(camera, where + 75.0 * camera.right(), 60.0, {0.0F, 0.5F, 1.0F}, -0.9);
        const std::array<ShellPatch, 2> patches = {left.in_ball(where, 400.0),
                                                   right.in_ball(where + 75.0 * camera.right(), 80.0)};
        ShellDescription shells = describe(patches);
        shells.plane_origin = where;
        shells.plane_normal = camera.up();
        shells.plane_line = 1.0;
        return draw_shells(*renderer, camera, shells);
    };
    const Image near = picture(Vec3::Zero());
    const Image far = picture(Vec3(1.47e11, -2.3e10, 4.0e9));
    int lit = 0;
    int different = 0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const auto a = near.pixel(x, y);
            const auto b = far.pixel(x, y);
            lit += brightness(a) > 0 ? 1 : 0;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                // The camera's own directions are rounded differently there: a level or two, and
                // more only along edges, where a pixel is part shell.
                different += std::abs(a[channel] - b[channel]) > 2 ? 1 : 0;
            }
        }
    }
    CHECK(lit > 5000);
    CHECK(different < lit / 50);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the shells of a body are drawn whole: round, brightest at the rim", STF_RENDERER_TAG "[gpu][shells]") {
    const auto renderer = make_renderer();
    const OrbitCamera camera = a_camera(true);

    // The shells of a body at the origin, found as the engine finds them: more corners than
    // sixteen bits can number.
    const std::array<double, 1> gm = {stf::constants::c2}; // slowing 1 at 1 m
    stf::Vec3Array position;
    position.push_back(Vec3::Zero());
    const std::array<double, 1> radius = {1.0};
    const stf::SlowingField field = {
        .sources = {.gm = gm, .position = std::as_const(position).view(), .velocity = {}, .radius = radius},
        .trend = {}};
    const stf::ShellGrid grid = {.center = Vec3::Zero(),
                                 .axis = Vec3(0.3, -0.2, 0.9).normalized(),
                                 .inner_radius = 2.0,
                                 .outer_radius = 500.0,
                                 .to_center = true,
                                 .layers = 60,
                                 .parallels = 60,
                                 .meridians = 120};
    // Shells of radii 300, 250, 200, ... 50 m.
    std::vector<double> levels;
    for (double shell = 300.0; shell >= 50.0; shell -= 25.0) {
        levels.push_back(1.0 / shell);
    }
    const stf::LevelSurfaces found = stf::level_surfaces(field, grid, levels);
    REQUIRE(found.positions.size() > 70000);
    std::vector<ShellPart> parts;
    for (const auto& surface : found.surfaces) {
        REQUIRE(surface.vertex_count > 4000);
        parts.push_back({.first_vertex = surface.first_vertex, .vertex_count = surface.vertex_count, .color = white});
    }
    const std::array<ShellPatch, 1> patches = {{{.center = Vec3::Zero(),
                                                 .radius = 5000.0,
                                                 .positions = found.positions,
                                                 .normals = found.normals,
                                                 .triangles = found.triangles,
                                                 .parts = parts}}};
    const double opacity = 0.1;
    const Image image = draw_shells(*renderer, camera, describe(patches, opacity));

    // Along a line through the middle of the picture: at a distance d from the middle the
    // line of sight passes through every shell of radius r > d twice, at cos = sqrt(1 - d^2/r^2).
    //
    // The picture is kept in eight bits a colour, and what each passage adds is rounded to
    // them as it is added: by half a level at most, each time. Through many shells that
    // adds up, which is what the allowance below is for.
    const double metres_per_pixel = camera.metres_per_pixel(camera.distance, size);
    int through_few = 0;
    for (std::uint32_t x = 4; x < size; x += 3) {
        const double d = std::abs(x + 0.5 - 200.0) * metres_per_pixel;
        double expected = 0.0;
        int passages = 0;
        bool at_a_rim = false;
        for (const double level : levels) {
            const double shell = 1.0 / level;
            at_a_rim = at_a_rim || std::abs(d - shell) < 3.0 * metres_per_pixel || (d < shell && d > 0.97 * shell);
            if (d < shell) {
                expected += 2.0 * stf::gfx::shell_brightness(std::sqrt(1.0 - d * d / (shell * shell)), opacity);
                passages += 2;
            }
        }
        if (!at_a_rim) {
            check_pixel(image, x, 200, {255.0 * expected, 255.0 * expected, 255.0 * expected}, 2.0 + 0.5 * passages);
            through_few += passages > 0 && passages <= 4 ? 1 : 0;
        }
    }
    CHECK(through_few >= 5); // places where the allowance is 4 levels at most
    // In the middle every one of the 22 passages adds 6.375 levels to a whole number of them,
    // which makes 6 each time: 132, where 140 would be exact.
    CHECK(std::abs(image.pixel(200, 200)[0] - 132) <= 1);
    // Round: the same along the other axis and the diagonals.
    for (const double away : {40.0, 110.0, 160.0, 285.0}) {
        const auto along = pixel_of(camera, away * camera.right());
        const auto up = pixel_of(camera, away * camera.up());
        const auto between = pixel_of(camera, away * (camera.right() - camera.up()).normalized());
        const int reference = image.pixel(along[0], along[1])[0];
        CHECK(std::abs(image.pixel(up[0], up[1])[0] - reference) <= 4);
        CHECK(std::abs(image.pixel(between[0], between[1])[0] - reference) <= 4);
    }
    CHECK(renderer->error_count() == 0);
}
