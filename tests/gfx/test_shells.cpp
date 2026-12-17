// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <vector>

import stf.core;
import stf.gfx;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::gfx::ShellDescription;
using stf::gfx::ShellFrame;
using stf::gfx::ShellPart;
using stf::gfx::ShellPatch;
using stf::gfx::ShellVertex;

namespace {

// A patch with its own lists: triangles are added one at a time.
struct Patch {
    Vec3 center = Vec3::Zero();
    double radius = 1.0;
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<std::uint32_t> triangles;
    std::vector<ShellPart> parts;

    // A small triangle around `where`, facing `normal`; all of one colour.
    void add_triangle(const Vec3& where, double size = 0.1, const Vec3& normal = Vec3::UnitZ()) {
        const auto first = static_cast<std::uint32_t>(positions.size());
        const Vec3 u = normal.unitOrthogonal();
        const Vec3 v = normal.cross(u);
        positions.insert(positions.end(), {where + size * u, where + size * v, where - size * (u + v)});
        normals.insert(normals.end(), 3, normal);
        triangles.insert(triangles.end(), {first, first + 1, first + 2});
    }

    // Says that all corners so far are one shell of this colour.
    void one_shell(const std::array<float, 3>& color = {1.0F, 1.0F, 1.0F}) {
        parts = {{.first_vertex = 0, .vertex_count = static_cast<std::uint32_t>(positions.size()), .color = color}};
    }

    [[nodiscard]] ShellPatch patch() const {
        return {.center = center,
                .radius = radius,
                .positions = positions,
                .normals = normals,
                .triangles = triangles,
                .parts = parts};
    }
};

Vec3 position_of(const ShellVertex& vertex) {
    return {double{vertex.position[0]}, double{vertex.position[1]}, double{vertex.position[2]}};
}

std::uint32_t patch_of(const ShellVertex& vertex) {
    return vertex.color_and_patch >> 24U;
}

// The balls of some patches, without anything in them.
std::vector<ShellPatch> balls(std::initializer_list<std::pair<Vec3, double>> list) {
    std::vector<ShellPatch> patches;
    for (const auto& [center, radius] : list) {
        patches.push_back(
            {.center = center, .radius = radius, .positions = {}, .normals = {}, .triangles = {}, .parts = {}});
    }
    return patches;
}

} // namespace

TEST_CASE("a patch of shells is all there in the core of its ball and fades out to its edge", "[gfx][shells]") {
    using stf::gfx::shell_presence;
    CHECK(stf::gfx::shell_core == 0.8);
    CHECK(shell_presence(0.0, 10.0) == 1.0);
    CHECK(shell_presence(7.9, 10.0) == 1.0);
    CHECK(shell_presence(8.0, 10.0) == 1.0);
    CHECK_THAT(shell_presence(9.0, 10.0), WithinAbs(0.5, 1e-12));
    // smoothly: 3 t^2 - 2 t^3
    CHECK_THAT(shell_presence(8.5, 10.0), WithinAbs(1.0 - (3.0 * 0.0625 - 2.0 * 0.015625), 1e-12));
    CHECK(shell_presence(10.0, 10.0) == 0.0);
    CHECK(shell_presence(25.0, 10.0) == 0.0);
    // The same at any size.
    CHECK_THAT(shell_presence(8.5e9, 1.0e10), WithinAbs(shell_presence(8.5, 10.0), 1e-12));

    double before = 1.0;
    for (double distance = 0.0; distance <= 12.0; distance += 0.05) {
        const double presence = shell_presence(distance, 10.0);
        CHECK(presence <= before);
        CHECK(presence >= 0.0);
        before = presence;
    }
    // A ball of no size holds nothing.
    CHECK(shell_presence(0.0, 0.0) == 0.0);
    CHECK(shell_presence(1.0, -3.0) == 0.0);
}

TEST_CASE("the smaller of two balls is the finer patch, and of two of one size the later", "[gfx][shells]") {
    using stf::gfx::shell_patch_is_finer;
    const std::vector<ShellPatch> patches = balls({{Vec3::Zero(), 100.0},
                                                   {Vec3(30.0, 0.0, 0.0), 20.0},
                                                   {Vec3(38.0, 0.0, 0.0), 8.0},
                                                   {Vec3(45.0, 5.0, 0.0), 20.0}});
    CHECK(shell_patch_is_finer(patches, 1, 0));
    CHECK_FALSE(shell_patch_is_finer(patches, 0, 1));
    CHECK(shell_patch_is_finer(patches, 2, 1));
    CHECK(shell_patch_is_finer(patches, 2, 3));
    CHECK_FALSE(shell_patch_is_finer(patches, 1, 2));
    // Of one size: the later.
    CHECK(shell_patch_is_finer(patches, 3, 1));
    CHECK_FALSE(shell_patch_is_finer(patches, 1, 3));
    // None is finer than itself, and what is not there is not finer than anything.
    CHECK_FALSE(shell_patch_is_finer(patches, 2, 2));
    CHECK_FALSE(shell_patch_is_finer(patches, 4, 0));
    CHECK_FALSE(shell_patch_is_finer(patches, 2, 4));
}

TEST_CASE("the shares of the patches add up, so that what two grids found of a shell is drawn once", "[gfx][shells]") {
    using stf::gfx::shell_presence;
    using stf::gfx::shell_share;
    // The whole view, a ball in it, a smaller one across the edge of that, and one of the
    // size of the second that overlaps it.
    const std::vector<ShellPatch> patches = balls({{Vec3::Zero(), 100.0},
                                                   {Vec3(30.0, 0.0, 0.0), 20.0},
                                                   {Vec3(48.0, 0.0, 0.0), 8.0},
                                                   {Vec3(45.0, 25.0, 0.0), 20.0}});

    // Everywhere: all shares together are what is left after taking each patch's absence.
    int in_between = 0;
    for (double x = -110.0; x <= 110.0; x += 1.7) {
        for (double y = -50.0; y <= 60.0; y += 2.3) {
            const Vec3 point(x, y, 0.4);
            double sum = 0.0;
            double absent = 1.0;
            for (std::size_t p = 0; p < patches.size(); ++p) {
                const double share = shell_share(patches, p, point);
                REQUIRE(share >= 0.0);
                REQUIRE(share <= 1.0);
                in_between += share > 0.01 && share < 0.99 ? 1 : 0;
                sum += share;
                absent *= 1.0 - shell_presence((point - patches[p].center).norm(), patches[p].radius);
            }
            REQUIRE_THAT(sum, WithinAbs(1.0 - absent, 1e-12));
            if (point.norm() <= 80.0) {
                REQUIRE_THAT(sum, WithinAbs(1.0, 1e-12)); // in the core of the whole view
            }
        }
    }
    CHECK(in_between > 100);

    const auto shares = [&](const Vec3& point) {
        std::array<double, 4> result{};
        for (std::size_t p = 0; p < patches.size(); ++p) {
            result[p] = shell_share(patches, p, point);
        }
        return result;
    };
    // Away from the smaller balls, the whole view alone; outside it, nothing.
    CHECK(shares(Vec3(-40.0, 0.0, 0.0)) == std::array<double, 4>{1.0, 0.0, 0.0, 0.0});
    CHECK(shares(Vec3(0.0, 120.0, 0.0)) == std::array<double, 4>{0.0, 0.0, 0.0, 0.0});
    // In the core of a ball, that ball's patch alone.
    CHECK(shares(Vec3(25.0, -5.0, 0.0)) == std::array<double, 4>{0.0, 1.0, 0.0, 0.0});
    // In the core of the smallest, which lies across the edge of the second: the smallest alone.
    CHECK(shares(Vec3(47.0, 0.0, 0.0)) == std::array<double, 4>{0.0, 0.0, 1.0, 0.0});
    // Where two of one size have their cores, the later.
    CHECK(shares(Vec3(38.0, 12.0, 0.0)) == std::array<double, 4>{0.0, 0.0, 0.0, 1.0});
    // Across the edge of a ball its patch passes into the coarser one: half and half in the middle.
    const std::array<double, 4> crossing = shares(Vec3(30.0, -18.0, 0.0));
    CHECK_THAT(crossing[1], WithinAbs(0.5, 1e-12));
    CHECK_THAT(crossing[0], WithinAbs(0.5, 1e-12));
    CHECK(crossing[2] == 0.0);
    CHECK(crossing[3] == 0.0);
    // Towards the edge of the whole view everything fades.
    CHECK_THAT(shares(Vec3(0.0, -90.0, 0.0))[0], WithinAbs(0.5, 1e-12));

    CHECK(shell_share(patches, 4, Vec3::Zero()) == 0.0); // no such patch
}

TEST_CASE("a shell is bright where the line of sight grazes it and faint where it is seen face on", "[gfx][shells]") {
    using stf::gfx::shell_brightness;
    CHECK_THAT(shell_brightness(0.0, 0.6), WithinAbs(0.6, 1e-15));
    CHECK_THAT(shell_brightness(1.0, 0.6), WithinAbs(0.15, 1e-15));
    CHECK_THAT(shell_brightness(-1.0, 0.6), WithinAbs(0.15, 1e-15)); // from inside as from outside
    CHECK_THAT(shell_brightness(0.5, 0.6), WithinAbs(0.6 * (0.25 + 0.75 * 0.25), 1e-15));
    CHECK_THAT(shell_brightness(-0.5, 0.6), WithinAbs(shell_brightness(0.5, 0.6), 1e-15));
    double before = 1.0;
    for (double facing = 0.0; facing <= 1.0; facing += 0.01) {
        CHECK(shell_brightness(facing, 1.0) <= before);
        before = shell_brightness(facing, 1.0);
    }
    // What is not an opacity or not a cosine is taken for the nearest that is.
    CHECK(shell_brightness(0.0, 3.0) == 1.0);
    CHECK(shell_brightness(0.0, -1.0) == 0.0);
    CHECK_THAT(shell_brightness(1.5, 1.0), WithinAbs(0.25, 1e-15));
}

TEST_CASE("the shells a renderer receives are relative to the eye", "[gfx][shells]") {
    // A patch as far from the origin as the Earth is from the Sun, seen from a million
    // kilometres away: single precision would not hold its corners to better than 8 km.
    const Vec3 where(1.5e11, 2.0e10, -3.0e9);
    const Vec3 eye = where + Vec3(1.0e9, 0.0, 0.0);
    Patch whole;
    whole.center = where;
    whole.radius = 5.0e8;
    whole.add_triangle(where + Vec3(1234.5, 0.25, 77.0), 1000.0, Vec3(0.0, 0.6, 0.8));
    whole.add_triangle(where + Vec3(-3.0e8, 1.0e8, 0.0), 2.0e6, Vec3::UnitX());
    whole.parts = {{.first_vertex = 0, .vertex_count = 3, .color = {1.0F, 0.5F, 0.0F}},
                   {.first_vertex = 3, .vertex_count = 3, .color = {0.2F, 0.4F, 0.6F}}};
    Patch around_a_body;
    around_a_body.center = where + Vec3(1.0e8, 0.0, 0.0);
    around_a_body.radius = 4.0e7;
    around_a_body.add_triangle(around_a_body.center + Vec3(0.0, 3.5e7, 0.0), 1.0e5);
    around_a_body.one_shell({0.0F, 1.0F, 1.0F});
    const std::array<ShellPatch, 2> patches = {whole.patch(), around_a_body.patch()};

    const ShellDescription shells = {.patches = patches,
                                     .opacity = 0.4,
                                     .plane_origin = where + Vec3(5.0, 6.0, 7.0),
                                     .plane_normal = Vec3(0.0, 0.0, 4.0), // not a unit vector
                                     .cut = false,
                                     .plane_line = 0.7};
    ShellFrame frame;
    frame.vertices.resize(5); // left over from the frame before
    frame.indices.resize(7);
    stf::gfx::fill_shell_frame(shells, eye, frame);

    CHECK(frame.enabled);
    REQUIRE(frame.vertices.size() == 9);
    REQUIRE(frame.indices.size() == 9);
    CHECK(frame.indices == std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5, 6, 7, 8});
    for (std::size_t i = 0; i < 9; ++i) {
        const Patch& from = i < 6 ? whole : around_a_body;
        const std::size_t corner = i < 6 ? i : i - 6;
        const Vec3 expected = from.positions[corner] - eye;
        // To single precision of what is left after the eye is taken off: a hundred metres here, not kilometres.
        CHECK((position_of(frame.vertices[i]) - expected).norm() < 1.0e-7 * expected.norm());
        CHECK_THAT(frame.vertices[i].normal[0], WithinAbs(from.normals[corner].x(), 1e-7));
        CHECK_THAT(frame.vertices[i].normal[1], WithinAbs(from.normals[corner].y(), 1e-7));
        CHECK_THAT(frame.vertices[i].normal[2], WithinAbs(from.normals[corner].z(), 1e-7));
        CHECK(patch_of(frame.vertices[i]) == (i < 6 ? 0U : 1U));
    }
    // Red, green and blue as bytes, red first.
    CHECK((frame.vertices[0].color_and_patch & 0xFFFFFFU) == (255U | (128U << 8U) | (0U << 16U)));
    CHECK((frame.vertices[3].color_and_patch & 0xFFFFFFU) == (51U | (102U << 8U) | (153U << 16U)));
    CHECK((frame.vertices[6].color_and_patch & 0xFFFFFFU) == (0U | (255U << 8U) | (255U << 16U)));

    CHECK(frame.patch_count == 2);
    CHECK_THAT(frame.balls[0][0], WithinRel(-1.0e9F, 1e-6F));
    CHECK_THAT(frame.balls[0][1], WithinAbs(0.0, 1e-3));
    CHECK_THAT(frame.balls[0][3], WithinRel(5.0e8F, 1e-6F));
    CHECK_THAT(frame.balls[1][0], WithinRel(-9.0e8F, 1e-6F));
    CHECK_THAT(frame.balls[1][3], WithinRel(4.0e7F, 1e-6F));
    CHECK(frame.balls[2] == std::array<float, 4>{});

    CHECK_THAT(frame.plane_origin[0], WithinRel(-1.0e9F + 5.0F, 1e-6F));
    CHECK_THAT(frame.plane_origin[1], WithinAbs(6.0, 1e-3));
    CHECK_THAT(frame.plane_origin[2], WithinAbs(7.0, 1e-3));
    CHECK(frame.plane_normal == std::array<float, 3>{0.0F, 0.0F, 1.0F});
    CHECK_FALSE(frame.cut);
    CHECK(frame.opacity == 0.4F);
    CHECK(frame.plane_line == 0.7F);

    SECTION("what is not an opacity is taken for the nearest that is, and a plane without a normal lies flat") {
        ShellDescription odd = shells;
        odd.opacity = 7.0;
        odd.plane_line = -2.0;
        odd.plane_normal = Vec3::Zero();
        odd.cut = true;
        stf::gfx::fill_shell_frame(odd, eye, frame);
        CHECK(frame.opacity == 1.0F);
        CHECK(frame.plane_line == 0.0F);
        CHECK(frame.plane_normal == std::array<float, 3>{0.0F, 0.0F, 1.0F});
        CHECK(frame.cut);
    }
    SECTION("no patches, nothing to draw") {
        stf::gfx::fill_shell_frame({}, eye, frame);
        CHECK(frame.enabled);
        CHECK(frame.vertices.empty());
        CHECK(frame.indices.empty());
        CHECK(frame.patch_count == 0);
        CHECK(frame.balls[0] == std::array<float, 4>{});
    }
}

TEST_CASE("triangles of which nothing would be drawn are left out, and corners no triangle uses", "[gfx][shells]") {
    // The whole view, of radius 100, and a ball of radius 20 in it, 50 along x.
    Patch whole;
    whole.radius = 100.0;
    Patch finer;
    finer.center = Vec3(50.0, 0.0, 0.0);
    finer.radius = 20.0;

    // Of the whole view's patch:
    whole.add_triangle(Vec3(-30.0, 0.0, 5.0));  // 0: drawn
    whole.add_triangle(Vec3(0.0, 0.0, 130.0));  // 1: outside the ball
    whole.add_triangle(Vec3(52.0, 3.0, 4.0));   // 2: in the core of the finer ball
    whole.add_triangle(Vec3(50.0, 18.0, 0.5));  // 3: in the finer ball where it fades: drawn, with a share
    whole.add_triangle(Vec3(50.0, 15.9, 0.0));  // 4: across the edge of the finer ball's core: drawn
    whole.add_triangle(Vec3(-30.0, 0.0, -5.0)); // 5: drawn; below the plane
    whole.add_triangle(Vec3(0.0, 99.95, 0.0));  // 6: across the edge of the whole ball: drawn
    whole.one_shell();
    // Of the finer one, numbered from 100:
    finer.add_triangle(Vec3(52.0, 3.0, 4.0));    // 100: drawn
    finer.add_triangle(Vec3(50.0, 0.0, 25.0));   // 101: outside its ball, though inside the whole view's
    finer.add_triangle(Vec3(50.0, -18.0, -1.0)); // 102: drawn; below the plane
    finer.one_shell();

    const auto drawn = [&](bool cut) {
        const std::array<ShellPatch, 2> patches = {whole.patch(), finer.patch()};
        const ShellDescription shells = {.patches = patches,
                                         .opacity = 0.5,
                                         .plane_origin = Vec3::Zero(),
                                         .plane_normal = Vec3::UnitZ(),
                                         .cut = cut,
                                         .plane_line = 1.0};
        ShellFrame frame;
        stf::gfx::fill_shell_frame(shells, Vec3(0.0, -400.0, 100.0), frame);
        // Which of the triangles are there: by where their first corners are.
        std::set<int> which;
        REQUIRE(frame.indices.size() % 3 == 0);
        for (std::size_t i = 0; i < frame.indices.size(); i += 3) {
            REQUIRE(frame.indices[i] < frame.vertices.size());
            const Vec3 corner = position_of(frame.vertices[frame.indices[i]]) + Vec3(0.0, -400.0, 100.0);
            const std::uint32_t patch = patch_of(frame.vertices[frame.indices[i]]);
            const Patch& from = patch == 0 ? whole : finer;
            for (std::size_t t = 0; t < from.triangles.size(); t += 3) {
                if ((from.positions[from.triangles[t]] - corner).norm() < 1.0e-3) {
                    which.insert(static_cast<int>(t / 3) + (patch == 0 ? 0 : 100));
                }
            }
        }
        // No corner is sent that no triangle uses, and none twice.
        CHECK(frame.vertices.size() == frame.indices.size());
        CHECK(std::set<std::uint32_t>(frame.indices.begin(), frame.indices.end()).size() == frame.indices.size());
        return which;
    };

    CHECK(drawn(false) == std::set<int>{0, 3, 4, 5, 6, 100, 102});
    // Cut open: what is below the plane, in it or across it.
    whole.add_triangle(Vec3(-60.0, 0.0, 0.0), 0.1, Vec3::UnitX()); // 7: across the plane
    whole.one_shell();
    CHECK(drawn(false) == std::set<int>{0, 3, 4, 5, 6, 7, 100, 102});
    CHECK(drawn(true) == std::set<int>{4, 5, 6, 7, 102});
}

TEST_CASE("corners that are on no shell, and triangles that name corners there are none of, are not drawn",
          "[gfx][shells]") {
    Patch whole;
    whole.radius = 100.0;
    whole.add_triangle(Vec3(10.0, 0.0, 0.0));
    whole.add_triangle(Vec3(20.0, 0.0, 0.0));
    whole.add_triangle(Vec3(30.0, 0.0, 0.0));
    // Only the corners of the second triangle are said to be on a shell; and a part that
    // reaches beyond the corners there are.
    whole.parts = {{.first_vertex = 3, .vertex_count = 3, .color = {1.0F, 1.0F, 1.0F}},
                   {.first_vertex = 8, .vertex_count = 40, .color = {1.0F, 0.0F, 0.0F}}};
    whole.triangles.insert(whole.triangles.end(), {3, 4, 99}); // a corner that is not there
    whole.triangles.insert(whole.triangles.end(), {3, 4});     // and half a triangle

    const std::array<ShellPatch, 1> patches = {whole.patch()};
    ShellFrame frame;
    stf::gfx::fill_shell_frame({.patches = patches}, Vec3(0.0, 0.0, 500.0), frame);
    REQUIRE(frame.indices.size() == 3);
    REQUIRE(frame.vertices.size() == 3);
    CHECK_THAT(frame.vertices[0].position[0] + frame.vertices[1].position[0] + frame.vertices[2].position[0],
               WithinAbs(60.0, 1e-3));

    SECTION("fewer normals than corners: only the corners that have one") {
        whole.normals.resize(5);
        const std::array<ShellPatch, 1> short_of_normals = {whole.patch()};
        stf::gfx::fill_shell_frame({.patches = short_of_normals}, Vec3(0.0, 0.0, 500.0), frame);
        CHECK(frame.indices.empty());
        CHECK(frame.vertices.empty());
    }
}

TEST_CASE("with more patches than a renderer takes, the whole view and the largest of the others are drawn",
          "[gfx][shells]") {
    // The whole view and twenty balls in it of sizes 1 to 20, the smallest first.
    std::vector<Patch> made(21);
    made[0].radius = 1000.0;
    made[0].add_triangle(Vec3(0.0, 500.0, 0.0));
    made[0].one_shell();
    for (std::size_t i = 1; i < made.size(); ++i) {
        made[i].center = Vec3(40.0 * static_cast<double>(i), 0.0, 0.0);
        made[i].radius = static_cast<double>(i);
        made[i].add_triangle(made[i].center, 0.01);
        made[i].one_shell();
    }
    std::vector<ShellPatch> patches;
    for (const Patch& patch : made) {
        patches.push_back(patch.patch());
    }
    REQUIRE(patches.size() > stf::gfx::max_shell_patches);
    CHECK(stf::gfx::max_shell_patches == 16);

    ShellFrame frame;
    stf::gfx::fill_shell_frame({.patches = patches}, Vec3::Zero(), frame);
    REQUIRE(frame.patch_count == 16);
    // The whole view first, then the balls of sizes 6 to 20, in the order given.
    CHECK(frame.balls[0][3] == 1000.0F);
    for (std::size_t p = 1; p < 16; ++p) {
        CHECK(frame.balls[p][3] == static_cast<float>(p + 5));
        CHECK(frame.balls[p][0] == 40.0F * static_cast<float>(p + 5));
    }
    // One triangle of each, with the number of its ball.
    REQUIRE(frame.indices.size() == 16 * 3);
    for (std::size_t p = 0; p < 16; ++p) {
        const ShellVertex& corner = frame.vertices[frame.indices[3 * p]];
        CHECK(patch_of(corner) == p);
        const Vec3 center(double{frame.balls[p][0]}, double{frame.balls[p][1]}, double{frame.balls[p][2]});
        CHECK((position_of(corner) - center).norm() < (p == 0 ? 501.0 : 0.1));
    }
}

TEST_CASE("a triangle that passes through its ball is drawn, wherever its corners are", "[gfx][shells]") {
    // Corners far outside a ball of radius 10 around the origin, all three.
    const auto frame_of = [](const std::array<Vec3, 3>& corners) {
        const std::vector<Vec3> positions(corners.begin(), corners.end());
        const std::vector<Vec3> normals(3, Vec3::UnitZ());
        const std::vector<std::uint32_t> triangles = {0, 1, 2};
        const std::vector<ShellPart> parts = {{.first_vertex = 0, .vertex_count = 3, .color = {1.0F, 1.0F, 1.0F}}};
        const std::array<ShellPatch, 1> patches = {{{.center = Vec3::Zero(),
                                                     .radius = 10.0,
                                                     .positions = positions,
                                                     .normals = normals,
                                                     .triangles = triangles,
                                                     .parts = parts}}};
        ShellFrame frame;
        stf::gfx::fill_shell_frame({.patches = patches}, Vec3(0.0, 0.0, 100.0), frame);
        return frame.indices.size();
    };
    // The ball's centre is in the middle of it;
    CHECK(frame_of({Vec3(-100.0, -100.0, 0.0), Vec3(100.0, -100.0, 0.0), Vec3(0.0, 150.0, 0.0)}) == 3);
    // it passes the centre at a distance of 9, over its inside;
    CHECK(frame_of({Vec3(-100.0, -100.0, 9.0), Vec3(100.0, -100.0, 9.0), Vec3(0.0, 150.0, 9.0)}) == 3);
    // one of its sides does, between two corners 200 apart;
    CHECK(frame_of({Vec3(-100.0, 9.0, 0.0), Vec3(100.0, 9.0, 0.0), Vec3(0.0, 300.0, 0.0)}) == 3);
    CHECK(frame_of({Vec3(0.0, 300.0, 0.0), Vec3(-100.0, 9.0, 0.0), Vec3(100.0, 9.0, 0.0)}) == 3);
    CHECK(frame_of({Vec3(100.0, 9.0, 0.0), Vec3(0.0, 300.0, 0.0), Vec3(-100.0, 9.0, 0.0)}) == 3);
    // one corner is in the ball.
    CHECK(frame_of({Vec3(9.0, 0.0, 0.0), Vec3(100.0, 9.0, 0.0), Vec3(0.0, 300.0, 0.0)}) == 3);

    // Outside it altogether: over its inside, past a side, past each corner. Nothing of
    // these would be drawn, and they are left out.
    CHECK(frame_of({Vec3(-100.0, -100.0, 10.5), Vec3(100.0, -100.0, 10.5), Vec3(0.0, 150.0, 10.5)}) == 0);
    CHECK(frame_of({Vec3(-100.0, 10.5, 0.0), Vec3(100.0, 10.5, 0.0), Vec3(0.0, 300.0, 0.0)}) == 0);
    CHECK(frame_of({Vec3(0.0, 300.0, 0.0), Vec3(-100.0, 10.5, 0.0), Vec3(100.0, 10.5, 0.0)}) == 0);
    CHECK(frame_of({Vec3(100.0, 10.5, 0.0), Vec3(0.0, 300.0, 0.0), Vec3(-100.0, 10.5, 0.0)}) == 0);
    CHECK(frame_of({Vec3(10.5, 0.0, 0.0), Vec3(100.0, -50.0, 0.0), Vec3(100.0, 50.0, 0.0)}) == 0);
    CHECK(frame_of({Vec3(100.0, 50.0, 0.0), Vec3(10.5, 0.0, 0.0), Vec3(100.0, -50.0, 0.0)}) == 0);
    CHECK(frame_of({Vec3(100.0, -50.0, 0.0), Vec3(100.0, 50.0, 0.0), Vec3(10.5, 0.0, 0.0)}) == 0);
    // A triangle with no area is a line or a point, and is treated as its corners are.
    CHECK(frame_of({Vec3(-100.0, 10.5, 0.0), Vec3(100.0, 10.5, 0.0), Vec3(100.0, 10.5, 0.0)}) == 0);
    CHECK(frame_of({Vec3(20.0, 0.0, 0.0), Vec3(20.0, 0.0, 0.0), Vec3(20.0, 0.0, 0.0)}) == 0);
}
