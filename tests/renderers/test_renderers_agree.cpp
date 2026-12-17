// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// With more than one rendering library in the build: each draws the same scene to the same
// picture. Every library is also held to the CPU's reference on its own (test_sheet.cpp,
// test_lattice.cpp, test_renderer.cpp); this compares whole pictures, which those do not.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "lattice_support.hpp"

import stf.core;
import stf.gfx;
import stf.renderers;
import stf.spacetime;

using stf::Vec3;
using stf::gfx::Color;
using stf::gfx::Image;
using stf::gfx::OrbitCamera;
using stf::gfx::SceneBuilder;
using stf::gfx::SceneFrame;

namespace {

constexpr std::uint32_t width = 480;
constexpr std::uint32_t height = 360;
constexpr double earth_gm = 3.9860043550702266e14;

// The picture each library of the build draws of the scene `compose` puts together.
std::vector<Image> drawn_by_each(const OrbitCamera& camera, const std::function<void(SceneBuilder&)>& compose) {
    std::vector<Image> pictures;
    for (const std::string_view name : stf::gfx::renderer_names()) {
        CAPTURE(name);
        auto renderer = stf::gfx::create_renderer(name, nullptr);
        INFO((renderer ? std::string() : renderer.error()));
        REQUIRE(renderer.has_value());

        SceneFrame frame;
        frame.background = {0.02F, 0.03F, 0.06F, 1.0F};
        frame.line_width = 2.5F;
        SceneBuilder builder(frame, camera, width, height);
        compose(builder);
        (*renderer)->render_scene(frame);
        auto image = (*renderer)->read_scene();
        INFO((image ? std::string() : image.error()));
        REQUIRE(image.has_value());
        REQUIRE(image->width == width);
        REQUIRE(image->height == height);
        CHECK((*renderer)->error_count() == 0);
        pictures.push_back(std::move(*image));
    }
    return pictures;
}

struct Difference {
    double mean = 0.0;           ///< of the absolute difference of a channel [levels of 255]
    double far_apart = 0.0;      ///< fraction of the pixels with a channel more than 16 levels apart
    double not_background = 0.0; ///< fraction of the first picture that is not its corner's colour
};

Difference compare(const Image& a, const Image& b) {
    const auto corner = a.pixel(0, 0);
    std::size_t far = 0;
    std::size_t drawn = 0;
    double sum = 0.0;
    for (std::uint32_t y = 0; y < a.height; ++y) {
        for (std::uint32_t x = 0; x < a.width; ++x) {
            const auto p = a.pixel(x, y);
            const auto q = b.pixel(x, y);
            int most = 0;
            for (std::size_t c = 0; c < 3; ++c) {
                const int apart = std::abs(int{p[c]} - int{q[c]});
                sum += apart;
                most = std::max(most, apart);
            }
            far += most > 16 ? 1U : 0U;
            drawn += (p[0] != corner[0] || p[1] != corner[1] || p[2] != corner[2]) ? 1U : 0U;
        }
    }
    const double pixels = static_cast<double>(a.width) * a.height;
    return {.mean = sum / (3.0 * pixels),
            .far_apart = static_cast<double>(far) / pixels,
            .not_background = static_cast<double>(drawn) / pixels};
}

// The libraries draw through the same GPU with the same arithmetic in their shaders, which
// both have the GPU carry out as written (RendererOptions::exact_shader_math). Each has its
// shaders translated in its own way, so the last bit of a colour may differ and, with it, a
// pixel on an edge. No more than that: on an Apple GPU through Metal the mean difference in
// these pictures is 0.002 levels at most, and no pixel is far apart. (Left to round as it
// likes, the GPU draws the last of them 0.05 levels apart, with lines displaced by pixels.)
void check_alike(const std::vector<Image>& pictures, double at_least_drawn) {
    REQUIRE(pictures.size() >= 2);
    for (std::size_t i = 1; i < pictures.size(); ++i) {
        const Difference difference = compare(pictures[0], pictures[i]);
        INFO("picture " << i << " against the first: mean difference " << difference.mean << " levels, "
                        << 100.0 * difference.far_apart << " % of the pixels far apart, "
                        << 100.0 * difference.not_background << " % of the picture drawn on");
        CHECK(difference.not_background > at_least_drawn); // there is something to compare
        CHECK(difference.mean < 0.01);
        CHECK(difference.far_apart < 0.0002);
    }
}

OrbitCamera camera_at(const Vec3& focus, double distance) {
    OrbitCamera camera;
    camera.focus = focus;
    camera.distance = distance;
    camera.yaw = 0.5;
    camera.pitch = 0.4;
    return camera;
}

} // namespace

TEST_CASE("every rendering library draws the same bodies and lines", "[renderers][gpu]") {
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    const OrbitCamera camera = camera_at(center, 3.0e9);

    // A spiral of two hundred points around the bodies, fading towards its start.
    stf::Vec3Array spiral(200);
    for (std::size_t i = 0; i < 200; ++i) {
        const double turn = 0.12 * static_cast<double>(i);
        const double reach = 2.0e8 + 4.0e6 * static_cast<double>(i);
        spiral.set(i, center + reach * Vec3(std::cos(turn), std::sin(turn), 0.3 * std::sin(0.5 * turn)));
    }
    const auto pictures = drawn_by_each(camera, [&](SceneBuilder& builder) {
        builder.set_light(center + Vec3(-5.0e9, 2.0e9, 3.0e9));
        builder.add_sphere(center, 2.5e8, Color{0.2F, 0.4F, 0.9F, 1.0F}, false);
        builder.add_sphere(center + Vec3(5.0e8, -2.0e8, 1.0e8), 1.2e8, Color{0.8F, 0.8F, 0.7F, 1.0F}, false);
        builder.add_sphere(center + Vec3(-6.0e8, 4.0e8, -1.0e8), 0.9e8, Color{1.0F, 0.9F, 0.5F, 1.0F}, true);
        builder.add_polyline(spiral.view(), 200, Vec3::Zero(), Color{0.9F, 0.5F, 0.2F, 0.9F}, 0.1F);
    });
    check_alike(pictures, 0.05);
}

TEST_CASE("every rendering library draws the same sheet", "[renderers][gpu]") {
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    const OrbitCamera camera = camera_at(center, 6.0e9);
    const Vec3 companion = center + Vec3(1.1e9, 0.5e9, 0.0);
    const std::vector<stf::gfx::SheetSource> sources = {{center, earth_gm / stf::constants::c2, 6.3781e6},
                                                        {companion, 0.2 * earth_gm / stf::constants::c2, 3.0e6}};
    stf::gfx::SheetDescription sheet;
    sheet.origin = center;
    sheet.radius = 3.0e9;
    sheet.sources = sources;
    sheet.finest_detail = 1.0e6;
    sheet.floor = stf::gfx::sheet_slowing(sources, center + Vec3(3.0e9, 0.0, 0.0));
    sheet.reference = 1.0e-12;
    sheet.depth_scale = 3.0e7;
    sheet.deepest = 2.0e8;
    sheet.grid_spacing = 1.0e8;
    sheet.opacity = 0.8;

    stf::Vec3Array orbit(120);
    for (std::size_t i = 0; i < 120; ++i) {
        const double turn = 6.283185307179586 * static_cast<double>(i) / 119.0;
        orbit.set(i, center + 1.2e9 * Vec3(std::cos(turn), std::sin(turn), 0.0));
    }
    const auto pictures = drawn_by_each(camera, [&](SceneBuilder& builder) {
        builder.set_sheet(sheet);
        builder.add_sphere(center, 1.0e8, Color{0.2F, 0.4F, 0.9F, 1.0F}, false);
        builder.add_polyline(orbit.view(), 120, Vec3::Zero(), Color{0.9F, 0.9F, 0.3F, 1.0F}, 0.3F, true);
    });
    check_alike(pictures, 0.3);
}

TEST_CASE("every rendering library draws the same sheet far from its centre", "[renderers][gpu]") {
    // A star with planets out to thirty astronomical units, seen as the application shows
    // the solar system: each planet has a patch of the mesh of its own, and those far out
    // are where arithmetic that is not carried out as written shows first.
    const double au = 1.495978707e11;
    std::vector<stf::gfx::SheetSource> sources = {{Vec3::Zero(), 1476.6, 6.957e8}};
    stf::Vec3Array places(6);
    for (std::size_t i = 0; i < 6; ++i) {
        const double distance = au * (1.0 + 5.8 * static_cast<double>(i));
        const double turn = 1.0 + 2.1 * static_cast<double>(i);
        const Vec3 place = distance * Vec3(std::cos(turn), std::sin(turn), 0.0);
        sources.push_back({place, 1.0e-3 * (1.0 + static_cast<double>(i)), 2.5e7});
        places.set(i, place);
    }
    stf::gfx::SheetDescription sheet;
    sheet.radius = 45.0 * au;
    sheet.sources = sources;
    sheet.finest_detail = 2.0e-4 * sheet.radius;
    sheet.floor = stf::gfx::sheet_slowing(sources, Vec3(sheet.radius, 0.0, 0.0));
    sheet.reference = 1.0e-3 * (stf::gfx::sheet_slowing(sources, Vec3(7.0e8, 0.0, 0.0)) - sheet.floor);
    sheet.depth_scale = 0.2 * sheet.radius / std::log1p(1000.0);
    sheet.deepest = 0.2 * sheet.radius;
    sheet.grid_spacing = 0.02 * sheet.radius;
    sheet.opacity = 0.8;
    // Alone, and with the flat grid it is compared with, which has lines of its own all over
    // this picture: they depend on the depth of the sheet under each of their pixels.
    const bool with_flat_grid = GENERATE(false, true);
    CAPTURE(with_flat_grid);
    sheet.flat_grid_strength = with_flat_grid ? 0.4 : 0.0;
    sheet.flat_grid_onset = 0.004 * sheet.radius;

    OrbitCamera camera = camera_at(Vec3::Zero(), 110.0 * au);
    camera.pitch = 0.55;
    const auto pictures = drawn_by_each(camera, [&](SceneBuilder& builder) {
        builder.set_sheet(sheet);
        builder.add_polyline(places.view(), 6, Vec3::Zero(), Color{0.9F, 0.9F, 0.3F, 1.0F}, 1.0F, true);
    });
    check_alike(pictures, 0.3);
}

TEST_CASE("every rendering library draws the same lattice", "[renderers][gpu]") {
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    const OrbitCamera camera = camera_at(center, 3.2e9);
    const stf::test::LatticeSetup setup = stf::test::make_lattice(
        {{.position = center, .gm = earth_gm, .radius = 6.3781e6}}, center, 1.0e9, 2.5e8, 3.0e9);
    stf::gfx::LatticeDescription lattice = stf::test::described(setup);
    lattice.line_width = 2.0;
    lattice.opacity = 1.0;

    const auto pictures = drawn_by_each(camera, [&](SceneBuilder& builder) {
        builder.set_lattice(lattice);
        builder.add_sphere(center, 6.0e7, Color{0.9F, 0.2F, 0.1F, 1.0F}, true);
    });
    check_alike(pictures, 0.05);
}

TEST_CASE("every rendering library draws the same shells", "[renderers][gpu][shells]") {
    // Two bodies and the surfaces on which their clock slowing has one value, found as the
    // engine finds them: on a grid around the first for the whole view, and again on a finer
    // one around the second.
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    const Vec3 second = center + Vec3(6.0e8, 2.0e8, 1.0e8);
    const std::array<double, 2> gm = {earth_gm, 0.2 * earth_gm};
    stf::Vec3Array position;
    position.push_back(center);
    position.push_back(second);
    const std::array<double, 2> radius = {6.3781e6, 3.0e6};
    const stf::SlowingField field = {
        .sources = {.gm = gm, .position = std::as_const(position).view(), .velocity = {}, .radius = radius},
        .trend = {}};
    const Vec3 axis = Vec3(0.2, -0.1, 1.0).normalized();
    const auto grid = [&](const Vec3& about, double inner, double outer) {
        return stf::ShellGrid{.center = about,
                              .axis = axis,
                              .inner_radius = inner,
                              .outer_radius = outer,
                              .to_center = true,
                              .layers = 40,
                              .parallels = 24,
                              .meridians = 48};
    };
    // The first body's shells of 1.5, 3, 6 and 12 hundred thousand km, dented by the second.
    std::vector<double> levels;
    for (const double shell : {1.2e9, 6.0e8, 3.0e8, 1.5e8}) {
        levels.push_back(earth_gm / (stf::constants::c2 * shell));
    }
    const std::array<stf::LevelSurfaces, 2> found = {stf::level_surfaces(field, grid(center, 2.0e7, 2.2e9), levels),
                                                     stf::level_surfaces(field, grid(second, 5.0e6, 2.4e8), levels)};
    const std::array<std::array<float, 3>, 4> colors = {
        {{0.3F, 0.5F, 1.0F}, {0.4F, 0.9F, 0.8F}, {0.8F, 0.9F, 0.7F}, {1.0F, 0.85F, 0.6F}}};
    std::array<std::vector<stf::gfx::ShellPart>, 2> parts;
    for (std::size_t p = 0; p < 2; ++p) {
        REQUIRE(found[p].positions.size() > 1000);
        for (std::size_t level = 0; level < levels.size(); ++level) {
            const auto& surface = found[p].surfaces[level];
            if (surface.vertex_count > 0) {
                parts[p].push_back({.first_vertex = surface.first_vertex,
                                    .vertex_count = surface.vertex_count,
                                    .color = colors[level]});
            }
        }
        REQUIRE(parts[p].size() >= 2);
    }
    const std::array<stf::gfx::ShellPatch, 2> patches = {{{.center = center,
                                                           .radius = 2.0e9,
                                                           .positions = found[0].positions,
                                                           .normals = found[0].normals,
                                                           .triangles = found[0].triangles,
                                                           .parts = parts[0]},
                                                          {.center = second,
                                                           .radius = 2.0e8,
                                                           .positions = found[1].positions,
                                                           .normals = found[1].normals,
                                                           .triangles = found[1].triangles,
                                                           .parts = parts[1]}}};
    const bool cut = GENERATE(false, true);
    CAPTURE(cut);
    const stf::gfx::ShellDescription shells = {.patches = patches,
                                               .opacity = 0.6,
                                               .plane_origin = center,
                                               .plane_normal = axis,
                                               .cut = cut,
                                               .plane_line = 1.0};

    const OrbitCamera camera = camera_at(center, 3.2e9);
    const auto pictures = drawn_by_each(camera, [&](SceneBuilder& builder) {
        builder.add_sphere(center, 6.0e7, Color{0.9F, 0.2F, 0.1F, 1.0F}, true);
        builder.add_sphere(second, 3.0e7, Color{0.7F, 0.7F, 0.7F, 1.0F}, true);
        builder.set_shells(shells);
    });
    check_alike(pictures, 0.2);
}
