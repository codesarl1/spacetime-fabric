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
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

import stf.core;
import stf.kernels;
import stf.spacetime;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::LevelSurfaces;
using stf::ShellGrid;
using stf::SlowingField;
using stf::Vec3;
using stf::test::Bodies;

namespace {

// What kind of thing a surface is, from its triangles alone.
struct Shape {
    std::size_t corners = 0; // those a triangle uses
    std::size_t edges = 0;
    std::size_t triangles = 0;
    std::size_t open_edges = 0;    // with a triangle on one side only: the surface ends there
    std::size_t crowded_edges = 0; // with more than two triangles
    std::size_t pieces = 0;
    double area = 0.0;
    double volume = 0.0; // enclosed, if it is closed: positive if the triangles face outwards
    // Of every triangle that is asked, how far it faces the way its corners' normals do: 1 fully.
    double least_facing = 1.0;
    std::size_t without_facing = 0;      // triangles that are not asked: see shape_of
    double area_without_facing = 0.0;    // and their area
    Vec3 least_facing_at = Vec3::Zero(); // where the triangle is that faces that way least,
    double least_facing_area = 0.0;      // and how large it is
    std::vector<std::uint32_t> open_corners;

    // 2 for each piece that is a closed surface like a sphere's.
    [[nodiscard]] long euler() const {
        return static_cast<long>(corners) - static_cast<long>(edges) + static_cast<long>(triangles);
    }
};

// `has_a_facing` says of a place whether a triangle there can be asked which way it faces:
// where a surface pinches (around a place where the field's slope vanishes: between two
// bodies, where their pulls balance) there is no outwards to face. Every triangle is asked
// if it is not given.
Shape shape_of(const LevelSurfaces& surfaces, const LevelSurfaces::Surface& surface,
               const std::function<bool(const Vec3&)>& has_a_facing = {}) {
    Shape shape;
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    std::vector<std::uint32_t> piece(surfaces.positions.size());
    std::iota(piece.begin(), piece.end(), std::uint32_t{0});
    const auto root = [&](std::uint32_t corner) {
        while (piece[corner] != corner) {
            piece[corner] = piece[piece[corner]];
            corner = piece[corner];
        }
        return corner;
    };
    std::set<std::uint32_t> used;

    REQUIRE(surface.index_count % 3 == 0);
    for (std::uint32_t i = surface.first_index; i < surface.first_index + surface.index_count; i += 3) {
        const std::array<std::uint32_t, 3> corner = {surfaces.triangles[i], surfaces.triangles[i + 1],
                                                     surfaces.triangles[i + 2]};
        for (std::size_t side = 0; side < 3; ++side) {
            REQUIRE(corner[side] >= surface.first_vertex);
            REQUIRE(corner[side] < surface.first_vertex + surface.vertex_count);
            const std::uint32_t a = corner[side];
            const std::uint32_t b = corner[(side + 1) % 3];
            REQUIRE(a != b);
            ++edges[{std::min(a, b), std::max(a, b)}];
            piece[root(a)] = root(b);
            used.insert(a);
        }
        const Vec3& p0 = surfaces.positions[corner[0]];
        const Vec3& p1 = surfaces.positions[corner[1]];
        const Vec3& p2 = surfaces.positions[corner[2]];
        const Vec3 facing = (p1 - p0).cross(p2 - p0);
        shape.area += 0.5 * facing.norm();
        shape.volume += p0.dot(p1.cross(p2)) / 6.0;
        const Vec3 normal =
            (surfaces.normals[corner[0]] + surfaces.normals[corner[1]] + surfaces.normals[corner[2]]).normalized();
        const bool asked = !has_a_facing || has_a_facing((p0 + p1 + p2) / 3.0);
        if (!asked) {
            ++shape.without_facing;
            shape.area_without_facing += 0.5 * facing.norm();
        }
        if (asked && facing.norm() > 0.0 && facing.normalized().dot(normal) < shape.least_facing) {
            shape.least_facing = facing.normalized().dot(normal);
            shape.least_facing_at = (p0 + p1 + p2) / 3.0;
            shape.least_facing_area = 0.5 * facing.norm();
        }
        ++shape.triangles;
    }
    shape.corners = used.size();
    shape.edges = edges.size();
    std::set<std::uint32_t> open;
    for (const auto& [edge, count] : edges) {
        if (count == 1) {
            ++shape.open_edges;
            open.insert(edge.first);
            open.insert(edge.second);
        } else if (count > 2) {
            ++shape.crowded_edges;
        }
    }
    shape.open_corners.assign(open.begin(), open.end());
    std::set<std::uint32_t> roots;
    for (const std::uint32_t corner : used) {
        roots.insert(root(corner));
    }
    shape.pieces = roots.size();
    return shape;
}

// A closed surface like a sphere's, in one piece, facing outwards.
void check_is_a_closed_shell(const Shape& shape) {
    CHECK(shape.triangles > 0);
    CHECK(shape.open_edges == 0);
    CHECK(shape.crowded_edges == 0);
    CHECK(shape.pieces == 1);
    CHECK(shape.euler() == 2);
    CHECK(shape.least_facing > 0.0);
    CHECK(shape.volume > 0.0);
}

// How large the numbers are that the field at a point is made of.
double size_at(const SlowingField& field, const Vec3& point) {
    SlowingField whole = field;
    whole.trend = {};
    return whole.at(point) + std::abs(field.trend.at(point));
}

// A grid around the origin in units of order one, with cells of some 8 degrees.
ShellGrid a_grid() {
    return {.center = Vec3(0.13, -0.07, 0.05),
            .axis = Vec3::UnitZ(),
            .inner_radius = 0.01,
            .outer_radius = 8.0,
            .to_center = true,
            .layers = 56,
            .parallels = 24,
            .meridians = 48};
}

} // namespace

TEST_CASE("the shells of one body are spheres around it", "[spacetime][fabric][shells]") {
    // In units in which the slowing at distance r is 1 / r.
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero());
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    const std::vector<double> levels = {0.5, 1.0, 2.0, 4.0};

    const LevelSurfaces surfaces = stf::level_surfaces(field, a_grid(), levels);
    REQUIRE(surfaces.surfaces.size() == levels.size());
    REQUIRE(surfaces.normals.size() == surfaces.positions.size());

    std::uint32_t corners = 0;
    std::uint32_t indices = 0;
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const LevelSurfaces::Surface& surface = surfaces.surfaces[i];
        CAPTURE(levels[i]);
        CHECK(surface.level == levels[i]);
        // One after another, with nothing between them.
        CHECK(surface.first_vertex == corners);
        CHECK(surface.first_index == indices);
        corners += surface.vertex_count;
        indices += surface.index_count;

        const double radius = 1.0 / levels[i];
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            REQUIRE_THAT(surfaces.positions[v].norm(), WithinRel(radius, 1e-13));
            REQUIRE_THAT((surfaces.normals[v] - surfaces.positions[v] / radius).norm(), WithinAbs(0.0, 1e-12));
        }

        const Shape shape = shape_of(surfaces, surface);
        check_is_a_closed_shell(shape);
        CHECK(shape.corners == surface.vertex_count);
        // Flat triangles with their corners on a sphere are inside it: a little less area
        // and a little less room, and the less the finer the grid.
        const double area = 4.0 * std::numbers::pi * radius * radius;
        const double volume = area * radius / 3.0;
        CHECK(shape.area < area);
        CHECK(shape.area > 0.985 * area);
        CHECK(shape.volume < volume);
        CHECK(shape.volume > 0.97 * volume);
    }
    CHECK(corners == surfaces.positions.size());
    CHECK(indices == surfaces.triangles.size());
}

TEST_CASE("a shell is found whatever the grid is centred on and wherever its poles are",
          "[spacetime][fabric][shells]") {
    Bodies bodies;
    bodies.add(1.0, Vec3(0.4, 0.2, -0.3));
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    const double radius = 0.5;

    ShellGrid grid = a_grid();
    SECTION("around the body itself") {
        grid.center = Vec3(0.4, 0.2, -0.3);
    }
    SECTION("around a place inside the shell") {
        grid.center = Vec3(0.3, 0.35, -0.2);
    }
    SECTION("around a place on the shell") {
        grid.center = Vec3(0.4, 0.2, 0.2);
    }
    SECTION("around a place outside the shell") {
        grid.center = Vec3(-0.5, 0.9, 0.3);
    }
    SECTION("with its poles somewhere else") {
        grid.axis = Vec3(1.0, -2.0, 0.5).normalized();
    }
    SECTION("with an axis that is not a unit vector") {
        grid.axis = Vec3(0.0, 30.0, 0.0);
    }
    SECTION("without cells in the middle") {
        grid.center = Vec3(-0.5, 0.9, 0.3);
        grid.to_center = false;
    }
    SECTION("with few cells") {
        grid.layers = 20;
        grid.parallels = 8;
        grid.meridians = 12;
    }

    const std::array<double, 1> level = {1.0 / radius};
    const LevelSurfaces surfaces = stf::level_surfaces(field, grid, level);
    for (const Vec3& corner : surfaces.positions) {
        REQUIRE_THAT((corner - Vec3(0.4, 0.2, -0.3)).norm(), WithinRel(radius, 1e-13));
    }
    const Shape shape = shape_of(surfaces, surfaces.surfaces.front());
    check_is_a_closed_shell(shape);
    CHECK_THAT(shape.area, WithinRel(4.0 * std::numbers::pi * radius * radius, 0.12));
}

TEST_CASE("the corners of a shell lie on it and its normals are along the field's gradient",
          "[spacetime][fabric][shells]") {
    // Three bodies of different sizes with nothing aligned, one with a radius, and a trend.
    Bodies bodies;
    bodies.add(1.0, Vec3(0.1, -0.2, 0.05), Vec3::Zero(), 0.3);
    bodies.add(0.3, Vec3(3.0, 1.0, -0.4));
    bodies.add(0.05, Vec3(-1.0, 2.5, 1.2));
    const bool with_trend = GENERATE(false, true);
    CAPTURE(with_trend);
    SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 0.7};
    if (with_trend) {
        field.trend = {.about = Vec3(0.1, -0.2, 0.05), .value = 0.11, .gradient = Vec3(0.02, -0.01, 0.015)};
    }

    const std::vector<double> levels = {0.12, 0.2, 0.33, 0.5, 0.9, 2.0, 2.8};
    const LevelSurfaces surfaces = stf::level_surfaces(field, a_grid(), levels);
    std::size_t checked = 0;
    for (const LevelSurfaces::Surface& surface : surfaces.surfaces) {
        CAPTURE(surface.level);
        CHECK(surface.vertex_count > 0);
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            const Vec3& corner = surfaces.positions[v];
            REQUIRE_THAT(field.at(corner), WithinAbs(surface.level, 1e-13 * size_at(field, corner)));
            const Vec3 gradient = field.gradient(corner);
            REQUIRE_THAT((surfaces.normals[v] + gradient.normalized()).norm(), WithinAbs(0.0, 1e-12));
            ++checked;
        }
        // Every triangle faces outwards, the way the field falls. Where the slope of the
        // field all but vanishes (to a twentieth of what is usual on the shell) the shell
        // pinches and there is no such way: that is one place at most, a dozen cells of the
        // grid far out, where they are large.
        std::vector<double> slopes;
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            slopes.push_back(field.gradient(surfaces.positions[v]).norm());
        }
        std::ranges::nth_element(slopes, slopes.begin() + static_cast<std::ptrdiff_t>(slopes.size() / 2));
        const double usual = slopes[slopes.size() / 2];
        const Shape shape =
            shape_of(surfaces, surface, [&](const Vec3& place) { return field.gradient(place).norm() > 0.05 * usual; });
        CHECK(shape.crowded_edges == 0);
        CAPTURE(shape.least_facing_at.x(), shape.least_facing_at.y(), shape.least_facing_at.z(),
                shape.least_facing_area, shape.area, field.gradient(shape.least_facing_at).norm(), usual,
                shape.without_facing, shape.triangles);
        CHECK(shape.least_facing > 0.0);
        CHECK(shape.without_facing * 100 < shape.triangles);
        CHECK(shape.area_without_facing < 0.03 * shape.area);
        if (!with_trend) {
            CHECK(shape.without_facing == 0); // the field of these three has no such place on a shell asked for
        }
    }
    CHECK(checked == surfaces.positions.size());
    CHECK(checked > 5000);

    // The gradient is the slope of the field: as differences of it show.
    const Vec3 somewhere(1.3, 0.4, -0.2);
    const double h = 1.0e-5;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        CHECK_THAT(field.gradient(somewhere)[axis],
                   WithinRel((field.at(somewhere + step) - field.at(somewhere - step)) / (2.0 * h), 1e-8));
    }
    // Inside the body with a radius as well.
    const Vec3 inside(0.2, -0.1, 0.1);
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        CHECK_THAT(field.gradient(inside)[axis],
                   WithinRel((field.at(inside + step) - field.at(inside - step)) / (2.0 * h), 1e-8));
    }
}

TEST_CASE("the field of the shells is the slowing of clocks less the trend", "[spacetime][fabric][shells]") {
    using namespace stf::constants;
    Bodies bodies;
    bodies.add(de440::gm_sun, Vec3::Zero(), Vec3::Zero(), 6.957e8);
    bodies.add(de440::gm_earth, Vec3(au, 0.0, 0.0), Vec3::Zero(), 6.371e6);
    SlowingField field = {.sources = bodies.sources()};

    // At the Earth's distance from the Sun, clocks run slow by a part in a hundred million.
    const Vec3 far_side(-au, 0.0, 0.0);
    CHECK_THAT(field.at(far_side), WithinRel(de440::gm_sun / (c2 * au) + de440::gm_earth / (c2 * 2.0 * au), 1e-14));
    CHECK_THAT(field.at(far_side), WithinRel(9.87e-9, 1e-3));
    // On the Earth's surface by seven parts in ten thousand million more.
    const Vec3 ground(au + 6.371e6, 0.0, 0.0);
    CHECK_THAT(field.at(ground) - de440::gm_sun / (c2 * (au + 6.371e6)), WithinRel(6.96e-10, 2e-3));
    // In the middle of a body, half as much again as on its surface.
    CHECK_THAT(field.at(Vec3::Zero()) - de440::gm_earth / (c2 * au),
               WithinRel(1.5 * de440::gm_sun / (c2 * 6.957e8), 1e-12));
    CHECK_THAT(field.gradient(far_side).x(), WithinRel(de440::gm_sun / (c2 * au * au), 1e-6));

    // The trend comes off, with its slope.
    field.trend = {.about = Vec3(au, 0.0, 0.0), .value = 9.0e-9, .gradient = Vec3(-6.0e-20, 1.0e-20, 0.0)};
    SlowingField whole = field;
    whole.trend = {};
    const Vec3 near_by(au + 4.0e8, -2.0e8, 1.0e8);
    CHECK_THAT(field.at(near_by), WithinRel(whole.at(near_by) - 9.0e-9 - (-6.0e-20 * 4.0e8 + 1.0e-20 * -2.0e8), 1e-9));
    CHECK_THAT((field.gradient(near_by) - whole.gradient(near_by) + field.trend.gradient).norm(),
               WithinAbs(0.0, 1e-30));

    // A body without mass adds nothing, even where it is.
    const double without_probe = field.at(near_by);
    const Vec3 slope_without_probe = field.gradient(near_by);
    bodies.add(0.0, near_by); // (the field looked at the bodies as they were: it is not asked again)
    const SlowingField with_probe = {.sources = bodies.sources(), .trend = field.trend};
    CHECK(with_probe.at(near_by) == without_probe);
    CHECK(with_probe.gradient(near_by) == slope_without_probe);
}

// Two bodies, of masses 1 and 1/4, 3 apart: their pulls balance 2 from the heavier and 1 from
// the lighter, where the slowing is 1/2 + 1/4 = 0.75. Shells of larger values are two, one
// around each; shells of smaller values hold both.
TEST_CASE("the shells of two bodies are two where clocks run slower than where their pulls balance, and one beyond",
          "[spacetime][fabric][shells]") {
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero());
    bodies.add(0.25, Vec3(3.0, 0.0, 0.0));
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    CHECK_THAT(field.at(Vec3(2.0, 0.0, 0.0)), WithinRel(0.75, 1e-15));
    CHECK_THAT(field.gradient(Vec3(2.0, 0.0, 0.0)).norm(), WithinAbs(0.0, 1e-15));

    ShellGrid grid = a_grid();
    grid.center = Vec3(1.2, 0.1, 0.05);
    grid.outer_radius = 14.0;
    grid.layers = 72;
    grid.parallels = 32;
    grid.meridians = 64;

    const std::vector<double> levels = {0.3, 0.6, 0.7, 0.8, 0.9, 1.5};
    const LevelSurfaces surfaces = stf::level_surfaces(field, grid, levels);
    for (const LevelSurfaces::Surface& surface : surfaces.surfaces) {
        CAPTURE(surface.level);
        const Shape shape = shape_of(surfaces, surface);
        CHECK(shape.open_edges == 0);
        CHECK(shape.crowded_edges == 0);
        CHECK(shape.least_facing > 0.0);
        if (surface.level > 0.75) {
            CHECK(shape.pieces == 2);
            CHECK(shape.euler() == 4);
            // One around each body: every corner is on the side of the place of balance of one of them.
            std::size_t around_heavier = 0;
            for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
                around_heavier += surfaces.positions[v].x() < 2.0 ? 1 : 0;
            }
            CHECK(around_heavier > 0);
            CHECK(around_heavier < surface.vertex_count);
        } else {
            CHECK(shape.pieces == 1);
            CHECK(shape.euler() == 2);
        }
    }

    // The shell at 0.7 has a waist between the two, a little towards the lighter of them from
    // the place of balance. It is as narrow there as the field says: every plane across the
    // line through both cuts the shell in a circle, of the radius at which the field has
    // fallen to 0.7.
    const auto radius_at = [&](double x) {
        double radius = 0.6;
        for (int i = 0; i < 60; ++i) {
            radius -= (field.at(Vec3(x, radius, 0.0)) - 0.7) / field.gradient(Vec3(x, radius, 0.0)).y();
        }
        return radius;
    };
    double waist = 1.0e9;
    double waist_at = 0.0;
    for (int i = 0; i <= 1300; ++i) {
        const double x = 1.5 + 0.001 * i;
        if (radius_at(x) < waist) {
            waist = radius_at(x);
            waist_at = x;
        }
    }
    CHECK(waist_at > 2.05);
    CHECK(waist_at < 2.5);
    CHECK(waist < radius_at(2.0));
    const LevelSurfaces::Surface& waisted = surfaces.surfaces[2];
    double narrowest = 1.0e9;
    for (std::uint32_t v = waisted.first_vertex; v < waisted.first_vertex + waisted.vertex_count; ++v) {
        const Vec3& corner = surfaces.positions[v];
        if (corner.x() > 1.0 && corner.x() < 2.8) {
            narrowest = std::min(narrowest, std::hypot(corner.y(), corner.z()));
        }
    }
    // Its corners are on the shell, so none is nearer the line; and some are at the waist.
    CHECK(narrowest >= waist * (1.0 - 1e-6)); // (the waist was looked for in steps of a thousandth)
    CHECK(narrowest < 1.01 * waist);
}

TEST_CASE("the corners of a shell lie on it where the pulls of two bodies balance, too",
          "[spacetime][fabric][shells]") {
    // Two bodies alike, and the shells whose value is that of the place between them where
    // their pulls balance, or as good as: there the field has next to no slope to follow to
    // the shell, and the shells of a little less and a little more all but touch. The grid
    // has that place in the middle of a cell, on an edge, and at a node.
    Bodies bodies;
    bodies.add(1.0, Vec3(-1.0, 0.0, 0.0));
    bodies.add(1.0, Vec3(1.0, 0.0, 0.0));
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    REQUIRE(field.at(Vec3::Zero()) == 2.0);
    REQUIRE(field.gradient(Vec3::Zero()).norm() == 0.0);

    const Vec3 center =
        GENERATE(Vec3(0.13, -0.07, 0.05), Vec3(0.0, 0.0, 0.0), Vec3(0.0, 0.0, 0.4), Vec3(-0.6, 0.0, 0.0));
    CAPTURE(center.x(), center.y(), center.z());
    ShellGrid grid = a_grid();
    grid.center = center;
    const std::vector<double> levels = {2.0 - 1.0e-3,  2.0 - 1.0e-6, 2.0 - 1.0e-9, 2.0 - 1.0e-12, 2.0,
                                        2.0 + 1.0e-12, 2.0 + 1.0e-9, 2.0 + 1.0e-6, 2.0 + 1.0e-3};
    const LevelSurfaces surfaces = stf::level_surfaces(field, grid, levels);
    std::size_t near_the_balance = 0;
    for (const LevelSurfaces::Surface& surface : surfaces.surfaces) {
        CAPTURE(surface.level - 2.0);
        CHECK(surface.vertex_count > 100);
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            const Vec3& corner = surfaces.positions[v];
            CAPTURE(corner.x(), corner.y(), corner.z(), field.at(corner) - surface.level);
            REQUIRE_THAT(field.at(corner), WithinAbs(surface.level, 1e-13 * size_at(field, corner)));
            REQUIRE(std::abs(surfaces.normals[v].norm() - 1.0) < 1e-12);
            near_the_balance += corner.norm() < 0.05 ? 1 : 0;
        }
    }
    CHECK(near_the_balance > 0); // corners were asked for there
}

TEST_CASE("a shell far smaller than the cells at the centre of the grid is a sphere around the body there",
          "[spacetime][fabric][shells]") {
    // A body of radius 0.03 at the centre of a grid whose innermost sphere has radius 0.5.
    // The cells at the centre reach from the body's middle to that sphere, and across them
    // the field falls from 50 to 2, nothing like evenly: where a shell would cross their
    // edges if it did is far outside the shell. Following the slope from there, in steps
    // no longer than the cell, leads through the body to its far side; and from there
    //   - on to the shell, at the wrong side of the body (the shells of radius 0.2 and 0.1),
    //   - or back and forth through the body for good (that of 0.05, and that of 0.0232,
    //     which is inside the body).
    // Neither is a corner of this cell. It is found on the stretch between the body's middle
    // and one of the cell's own nodes on the innermost sphere, by halving.
    //
    // The same with a heavy body far off, as the Sun is to a planet: clocks run slower by 10
    // everywhere for it, and by a hundredth more or less from one side of the grid's centre
    // to the other.
    const bool with_another = GENERATE(false, true);
    CAPTURE(with_another);
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero(), Vec3::Zero(), 0.03);
    if (with_another) {
        bodies.add(1.0e4, Vec3(600.0, -640.0, 480.0)); // 1000 away
    }
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    const double everywhere = with_another ? 10.0 : 0.0;

    const ShellGrid grid = {.center = Vec3::Zero(),
                            .axis = Vec3::UnitZ(),
                            .inner_radius = 0.5,
                            .outer_radius = 8.0,
                            .to_center = true,
                            .layers = 22,
                            .parallels = 24,
                            .meridians = 48};
    // What the body itself adds on each shell, and the radius that gives it: two shells out
    // among the ordinary cells, and a hundred and more of all sizes within those at the
    // centre. (Which of the three things happens to a corner depends on where exactly its
    // steps end, and the corners on the axis are looked for from elsewhere than their
    // neighbours': among so many shells there are those where neighbours fare differently.
    // Found on different sides of the body, they would be joined across it.)
    std::vector<std::pair<double, double>> shells = {{0.5, 2.0}, {1.0, 1.0}};
    for (double own = 3.0; own < 45.0; own += 0.37) {
        shells.emplace_back(own, own < 1.0 / 0.03 ? 1.0 / own
                                                  : std::sqrt(3.0 * 0.03 * 0.03 - 2.0 * 0.03 * 0.03 * 0.03 * own));
    }
    std::vector<double> levels;
    for (const auto& [own, radius] : shells) {
        levels.push_back(everywhere + own);
    }
    const LevelSurfaces surfaces = stf::level_surfaces(field, grid, levels);
    REQUIRE(surfaces.surfaces.size() == shells.size());
    for (std::size_t i = 0; i < shells.size(); ++i) {
        const LevelSurfaces::Surface& surface = surfaces.surfaces[i];
        const double radius = shells[i].second;
        const double slope = radius > 0.03 ? 1.0 / (radius * radius) : radius / (0.03 * 0.03 * 0.03);
        CAPTURE(radius, surface.vertex_count);
        // A corner in every cell the shell passes through (of those at the centre, all) and
        // one where it crosses the axis, either way from the centre.
        if (radius < 0.4) {
            CHECK(surface.vertex_count == grid.parallels * grid.meridians + 2);
        }
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            const Vec3& corner = surfaces.positions[v];
            CAPTURE(corner.x(), corner.y(), corner.z(), field.at(corner) - surface.level);
            REQUIRE_THAT(field.at(corner), WithinAbs(surface.level, 1e-13 * size_at(field, corner)));
            // (The other body's part changes by a hundredth for each unit of length, so by
            // that much of the shell's radius from its middle to a place on it; and the
            // shell is as much further in or out there as the field's slope makes of it.)
            REQUIRE_THAT(corner.norm(), WithinAbs(radius, with_another ? 0.012 * radius / slope : 1e-12 * radius));
            if (!with_another) {
                REQUIRE_THAT((surfaces.normals[v] - corner / radius).norm(), WithinAbs(0.0, 1e-11));
            }
        }
        // Each corner on its own side of the body, and in the midst of its own cell: the
        // triangles between them all have an area and face outwards, and hold what a sphere
        // of that radius does, less what its being made of flat pieces takes off.
        std::size_t not_facing_outwards = 0;
        double smallest = 1.0e300;
        double largest = 0.0;
        for (std::uint32_t t = surface.first_index; t < surface.first_index + surface.index_count; t += 3) {
            const Vec3& a = surfaces.positions[surfaces.triangles[t]];
            const Vec3& b = surfaces.positions[surfaces.triangles[t + 1]];
            const Vec3& c = surfaces.positions[surfaces.triangles[t + 2]];
            const Vec3 normal = (b - a).cross(c - a);
            not_facing_outwards += normal.dot(a + b + c) > 0.0 ? 0 : 1;
            smallest = std::min(smallest, 0.5 * normal.norm());
            largest = std::max(largest, 0.5 * normal.norm());
        }
        CHECK(not_facing_outwards == 0);
        if (radius < 0.4) {
            // None without an area, as there would be with the corners of neighbouring
            // cells in one place. (The cells at the centre are narrowest at the axis, by
            // the sine of half a cell there, 0.065, to 1 at the equator, and a triangle is
            // half a cell or less: the smallest found is 0.017 of the largest.)
            CHECK(smallest > 0.005 * largest);
        }
        const Shape shape = shape_of(surfaces, surface);
        check_is_a_closed_shell(shape);
        const double ball = 4.0 / 3.0 * std::numbers::pi * radius * radius * radius;
        CHECK(shape.volume < ball * 1.001);
        CHECK(shape.volume > ball * 0.97);
    }
}

TEST_CASE("a corner is on its shell in a cell that two shells pass through", "[spacetime][fabric][shells]") {
    // Two small bodies alike, at the centre of the grid and at the node where the innermost
    // sphere meets the axis, half a unit away; and shells far smaller than that, one around
    // each. The cells along the axis between the two have both bodies for corners: both
    // shells pass through them, and a cell has one corner for a value. It is on one of the
    // two shells all the same, and not between them, where the middle of the nodes that are
    // inside the shells is: that place is outside both.
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero(), Vec3::Zero(), 0.03);
    bodies.add(1.0, Vec3(0.0, 0.0, 0.5), Vec3::Zero(), 0.03);
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    const ShellGrid grid = {.center = Vec3::Zero(),
                            .axis = Vec3::UnitZ(),
                            .inner_radius = 0.5,
                            .outer_radius = 8.0,
                            .to_center = true,
                            .layers = 22,
                            .parallels = 24,
                            .meridians = 48};
    // Between the two, a third of the way from the first, clocks are slow by 9: of the
    // middle of the cell's nodes inside a shell, no more can be said.
    REQUIRE_THAT(field.at(Vec3(0.0, 0.0, 0.5 / 3.0)), WithinRel(9.0, 1e-12));
    const std::vector<double> levels = {12.0, 17.0, 22.0, 27.0, 32.0};
    const LevelSurfaces surfaces = stf::level_surfaces(field, grid, levels);
    for (const LevelSurfaces::Surface& surface : surfaces.surfaces) {
        CAPTURE(surface.level);
        CHECK(surface.vertex_count >= grid.parallels * grid.meridians);
        std::size_t around_the_first = 0;
        std::size_t around_the_second = 0;
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            const Vec3& corner = surfaces.positions[v];
            CAPTURE(corner.x(), corner.y(), corner.z(), field.at(corner) - surface.level);
            REQUIRE_THAT(field.at(corner), WithinAbs(surface.level, 1e-13 * size_at(field, corner)));
            // On a shell of some 1 / (level - 2) around one of the two.
            const double from_first = corner.norm();
            const double from_second = (corner - Vec3(0.0, 0.0, 0.5)).norm();
            REQUIRE(std::min(from_first, from_second) < 1.2 / (surface.level - 2.0));
            around_the_first += from_first < from_second ? 1 : 0;
            around_the_second += from_first < from_second ? 0 : 1;
        }
        CHECK(around_the_first > 1000);
        CHECK(around_the_second > 40);
    }
}

TEST_CASE("a four-cornered piece of a shell is cut along its shorter diagonal where both would do",
          "[spacetime][fabric][shells]") {
    // The field of three bodies, on a grid centred on none of them: the pieces are of every
    // shape. A piece is two triangles that follow each other and start at the same corner,
    // (a, b, c) and (a, c, d): cut from a to c. (Around the grid's axis there are fans of as
    // many triangles as the grid has meridians, which start at one corner too: those are
    // not pieces of four corners.)
    Bodies bodies;
    bodies.add(1.0, Vec3(0.1, -0.2, 0.05), Vec3::Zero(), 0.3);
    bodies.add(0.3, Vec3(3.0, 1.0, -0.4));
    bodies.add(0.05, Vec3(-1.0, 2.5, 1.2));
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 0.7};
    const std::vector<double> levels = {0.2, 0.33, 0.5, 0.9};
    const LevelSurfaces surfaces = stf::level_surfaces(field, a_grid(), levels);

    std::size_t pieces = 0;
    std::size_t either_would_do = 0;
    std::size_t one_clearly_shorter = 0;
    std::size_t longer_taken = 0;
    std::size_t worse_taken = 0;
    for (const LevelSurfaces::Surface& surface : surfaces.surfaces) {
        const std::span<const std::uint32_t> triangles(surfaces.triangles.data() + surface.first_index,
                                                       surface.index_count);
        const std::size_t count = triangles.size() / 3;
        for (std::size_t t = 0; t < count;) {
            std::size_t run = 1;
            while (t + run < count && triangles[3 * (t + run)] == triangles[3 * t] &&
                   triangles[3 * (t + run) + 1] == triangles[3 * (t + run - 1) + 2]) {
                ++run;
            }
            if (run == 2) {
                const std::array<std::uint32_t, 4> ring = {triangles[3 * t], triangles[3 * t + 1], triangles[3 * t + 2],
                                                           triangles[3 * t + 5]};
                Vec3 outwards = Vec3::Zero();
                for (const std::uint32_t corner : ring) {
                    outwards += surfaces.normals[corner];
                }
                // How squarely the less well facing of the two triangles faces outwards, cut
                // from corner `first` to the one opposite.
                const auto least_facing = [&](std::size_t first) {
                    double least = 1.0;
                    for (const std::size_t second : {first + 1, first + 2}) {
                        const Vec3& a = surfaces.positions[ring[first]];
                        const Vec3& b = surfaces.positions[ring[second % 4]];
                        const Vec3& c = surfaces.positions[ring[(second + 1) % 4]];
                        const Vec3 normal = (b - a).cross(c - a);
                        least = std::min(least, normal.dot(outwards) / (normal.norm() * outwards.norm()));
                    }
                    return least;
                };
                const double taken = least_facing(0);
                const double other = least_facing(1);
                const double taken_length = (surfaces.positions[ring[0]] - surfaces.positions[ring[2]]).norm();
                const double other_length = (surfaces.positions[ring[1]] - surfaces.positions[ring[3]]).norm();
                ++pieces;
                if (taken >= 0.5 && other >= 0.5) {
                    ++either_would_do;
                    one_clearly_shorter +=
                        std::abs(taken_length - other_length) > 0.05 * std::min(taken_length, other_length) ? 1 : 0;
                    longer_taken += taken_length > other_length * (1.0 + 1.0e-9) ? 1 : 0;
                } else {
                    worse_taken += taken < other - 1.0e-9 ? 1 : 0;
                }
            }
            t += run;
        }
    }
    CHECK(pieces > 5000);
    CHECK(either_would_do > 5000);
    CHECK(one_clearly_shorter > 1000); // there was a choice to make
    CHECK(longer_taken == 0);
    CHECK(worse_taken == 0);
}

TEST_CASE("a shell inside a body is a sphere of the radius the body's inside gives it", "[spacetime][fabric][shells]") {
    // Radius 1 and, in these units, a slowing of 1 on the surface: 1.5 - r^2 / 2 inside.
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero(), Vec3::Zero(), 1.0);
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    const std::array<double, 2> levels = {1.25, 1.6};
    const LevelSurfaces surfaces = stf::level_surfaces(field, a_grid(), levels);

    const LevelSurfaces::Surface& inside = surfaces.surfaces[0];
    for (std::uint32_t v = inside.first_vertex; v < inside.first_vertex + inside.vertex_count; ++v) {
        REQUIRE_THAT(surfaces.positions[v].norm(), WithinRel(std::sqrt(0.5), 1e-13));
    }
    check_is_a_closed_shell(shape_of(surfaces, inside));

    // Nowhere do clocks run slower than in the middle: there is no shell of a larger value.
    CHECK(surfaces.surfaces[1].vertex_count == 0);
    CHECK(surfaces.surfaces[1].index_count == 0);
}

TEST_CASE("without a body the shells of a trend are planes, which end where the grid does",
          "[spacetime][fabric][shells]") {
    const Bodies nothing;
    const Vec3 slope(0.3, -0.2, 0.6);
    const SlowingField field = {.sources = nothing.sources(),
                                .trend = {.about = Vec3(1.0, 2.0, 3.0), .value = -4.0, .gradient = -slope},
                                .inverse_c2 = 1.0};
    ShellGrid grid = a_grid();
    grid.center = Vec3(1.0, 2.0, 3.0);
    grid.outer_radius = 5.0;
    const bool to_center = GENERATE(true, false);
    grid.to_center = to_center;
    CAPTURE(to_center);

    // The field is 4 + slope . (x - about): 4 on the plane through the grid's centre.
    const std::array<double, 2> levels = {4.0, 5.2};
    const LevelSurfaces surfaces = stf::level_surfaces(field, grid, levels);
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const LevelSurfaces::Surface& surface = surfaces.surfaces[i];
        CAPTURE(levels[i]);
        REQUIRE(surface.vertex_count > 0);
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            REQUIRE_THAT(slope.dot(surfaces.positions[v] - grid.center), WithinAbs(levels[i] - 4.0, 1e-13));
            REQUIRE_THAT((surfaces.normals[v] + slope.normalized()).norm(), WithinAbs(0.0, 1e-13));
        }
        const Shape shape = shape_of(surfaces, surface);
        CHECK(shape.pieces == 1);
        CHECK(shape.crowded_edges == 0);
        CHECK(shape.open_edges > 0);
        std::size_t at_the_rim = 0;
        std::size_t in_the_middle = 0;
        for (const std::uint32_t corner : shape.open_corners) {
            const double distance = (surfaces.positions[corner] - grid.center).norm();
            at_the_rim += distance > 0.85 * grid.outer_radius ? 1 : 0;
            in_the_middle += distance < 3.0 * grid.inner_radius ? 1 : 0;
        }
        // It ends at the rim of the grid, and nowhere else unless the grid has a hole in the
        // middle and the plane goes through it.
        const bool through_the_hole = !to_center && i == 0;
        CHECK(at_the_rim > 0);
        CHECK((in_the_middle > 0) == through_the_hole);
        CHECK(at_the_rim + in_the_middle == shape.open_corners.size());
        // A disc, less the hole: one of the radius at which the plane leaves the grid.
        const double from_center = (levels[i] - 4.0) / slope.norm();
        const double disc = std::numbers::pi * (grid.outer_radius * grid.outer_radius - from_center * from_center);
        CHECK(shape.area < disc);
        CHECK(shape.area > 0.75 * disc);
    }
}

TEST_CASE("shells come in the order asked for, and none where the field never has the value",
          "[spacetime][fabric][shells]") {
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero());
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};

    // Not in rising order, one twice, one that is only reached outside the grid and one that
    // is only reached nearer the body than the grid's cells can tell.
    const std::vector<double> levels = {2.0, 0.5, 0.01, 1.0, 2.0, 1.0e7};
    const LevelSurfaces surfaces = stf::level_surfaces(field, a_grid(), levels);
    REQUIRE(surfaces.surfaces.size() == levels.size());
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const LevelSurfaces::Surface& surface = surfaces.surfaces[i];
        CAPTURE(levels[i]);
        CHECK(surface.level == levels[i]);
        const bool expected = levels[i] > 0.1 && levels[i] < 1.0e3;
        CHECK((surface.vertex_count > 0) == expected);
        CHECK((surface.index_count > 0) == expected);
        for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
            REQUIRE_THAT(surfaces.positions[v].norm(), WithinRel(1.0 / levels[i], 1e-13));
        }
        if (expected) {
            check_is_a_closed_shell(shape_of(surfaces, surface));
        }
    }
    // The two of the same value are the same surface, found twice.
    CHECK(surfaces.surfaces[0].vertex_count == surfaces.surfaces[4].vertex_count);
    CHECK(surfaces.surfaces[0].index_count == surfaces.surfaces[4].index_count);

    SECTION("no levels, no surfaces") {
        const LevelSurfaces none = stf::level_surfaces(field, a_grid(), {});
        CHECK(none.surfaces.empty());
        CHECK(none.positions.empty());
        CHECK(none.triangles.empty());
    }
    SECTION("a grid that is none has nothing in it") {
        ShellGrid grid = a_grid();
        SECTION("no layers") {
            grid.layers = 0;
        }
        SECTION("one cell from pole to pole") {
            grid.parallels = 1;
        }
        SECTION("two cells around") {
            grid.meridians = 2;
        }
        SECTION("no size") {
            grid.outer_radius = grid.inner_radius;
        }
        SECTION("an innermost sphere of no size") {
            grid.inner_radius = 0.0;
        }
        SECTION("no axis") {
            grid.axis = Vec3::Zero();
        }
        SECTION("no end") {
            grid.outer_radius = std::numeric_limits<double>::infinity();
        }
        const LevelSurfaces empty = stf::level_surfaces(field, grid, levels);
        REQUIRE(empty.surfaces.size() == levels.size());
        CHECK(empty.surfaces[1].level == 0.5);
        CHECK(empty.positions.empty());
        CHECK(empty.triangles.empty());
    }
}

TEST_CASE("a finer grid finds the same shell more closely", "[spacetime][fabric][shells]") {
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero());
    bodies.add(0.5, Vec3(1.5, 0.5, 0.0));
    const SlowingField field = {.sources = bodies.sources(), .trend = {}, .inverse_c2 = 1.0};
    const std::array<double, 1> level = {0.6};

    // The room inside the shell, which flat triangles cut short by the square of their size.
    std::vector<double> volumes;
    for (const std::uint32_t cells : {12U, 24U, 48U, 96U}) {
        ShellGrid grid = a_grid();
        grid.parallels = cells;
        grid.meridians = 2 * cells;
        grid.layers = 3 * cells;
        const LevelSurfaces surfaces = stf::level_surfaces(field, grid, level);
        const Shape shape = shape_of(surfaces, surfaces.surfaces.front());
        check_is_a_closed_shell(shape);
        volumes.push_back(shape.volume);
    }
    const double finest = volumes.back();
    CHECK(volumes[0] < volumes[1]);
    CHECK(volumes[1] < volumes[2]);
    CHECK(volumes[2] < finest);
    const double coarse_error = finest - volumes[0];
    const double middle_error = finest - volumes[1];
    const double fine_error = finest - volumes[2];
    CHECK(coarse_error / middle_error > 3.0);
    CHECK(middle_error / fine_error > 3.0);
    CHECK(fine_error < 0.004 * finest);
}

TEST_CASE("every kernel set finds the same shells", "[spacetime][fabric][shells][kernels]") {
    Bodies bodies;
    bodies.add(1.0, Vec3(0.1, -0.2, 0.05), Vec3::Zero(), 0.3);
    bodies.add(0.3, Vec3(3.0, 1.0, -0.4));
    const SlowingField field = {.sources = bodies.sources(),
                                .trend = {.about = Vec3::Zero(), .value = 0.05, .gradient = Vec3(0.01, 0.0, -0.02)},
                                .inverse_c2 = 1.0};
    const std::vector<double> levels = {0.2, 0.45, 1.0, 3.0};
    const LevelSurfaces reference = stf::level_surfaces(field, a_grid(), levels, &stf::kernels::reference());
    REQUIRE(reference.positions.size() > 4000);

    for (const stf::kernels::KernelSet& kernels : stf::kernels::available()) {
        CAPTURE(kernels.name);
        const LevelSurfaces surfaces = stf::level_surfaces(field, a_grid(), levels, &kernels);
        REQUIRE(surfaces.positions.size() == reference.positions.size());
        REQUIRE(surfaces.triangles == reference.triangles);
        double furthest = 0.0;
        for (std::size_t i = 0; i < surfaces.positions.size(); ++i) {
            furthest = std::max(furthest, (surfaces.positions[i] - reference.positions[i]).norm());
        }
        CHECK(furthest < 1e-9);
    }
    // And the one in use when none is named.
    const LevelSurfaces by_default = stf::level_surfaces(field, a_grid(), levels);
    CHECK(by_default.triangles == reference.triangles);
}

TEST_CASE("round values for shells", "[spacetime][fabric][shells]") {
    using Levels = std::vector<double>;
    // 1, 1.5, 2, 3, 5 and 7 times the powers of ten between the two, neither included.
    CHECK(stf::round_levels(1.5e-9, 6.0e-8, 20) ==
          Levels{2.0e-9, 3.0e-9, 5.0e-9, 7.0e-9, 1.0e-8, 1.5e-8, 2.0e-8, 3.0e-8, 5.0e-8});
    CHECK(stf::round_levels(1.0e-9, 1.0e-8, 20) == Levels{1.5e-9, 2.0e-9, 3.0e-9, 5.0e-9, 7.0e-9});
    CHECK(stf::round_levels(0.5, 30.0, 10) == Levels{0.7, 1.0, 1.5, 2.0, 3.0, 5.0, 7.0, 10.0, 15.0, 20.0});
    CHECK(stf::round_levels(3.0e-10, 9.0e-10, 8) == Levels{5.0e-10, 7.0e-10});

    // No more than asked for: then 1, 2 and 5 to the decade, then 1 and 3, then the powers
    // of ten, then every second, every third.
    CHECK(stf::round_levels(1.5e-9, 6.0e-8, 9).size() == 9);
    CHECK(stf::round_levels(0.5, 30.0, 9) == Levels{1.0, 2.0, 5.0, 10.0, 20.0});
    CHECK(stf::round_levels(1.5e-9, 6.0e-8, 8) == Levels{2.0e-9, 5.0e-9, 1.0e-8, 2.0e-8, 5.0e-8});
    CHECK(stf::round_levels(1.5e-9, 6.0e-8, 5) == Levels{2.0e-9, 5.0e-9, 1.0e-8, 2.0e-8, 5.0e-8});
    CHECK(stf::round_levels(1.5e-9, 6.0e-8, 4) == Levels{3.0e-9, 1.0e-8, 3.0e-8});
    CHECK(stf::round_levels(1.5e-9, 6.0e-8, 2) == Levels{1.0e-8});
    CHECK(stf::round_levels(1.0e-12, 1.0e-3, 8) ==
          Levels{1.0e-11, 1.0e-10, 1.0e-9, 1.0e-8, 1.0e-7, 1.0e-6, 1.0e-5, 1.0e-4});
    CHECK(stf::round_levels(1.0e-12, 1.0e-3, 4) == Levels{1.0e-10, 1.0e-8, 1.0e-6, 1.0e-4});
    CHECK(stf::round_levels(1.0e-12, 1.0e-3, 3) == Levels{1.0e-9, 1.0e-6});
    CHECK(stf::round_levels(1.0e-12, 1.0e-3, 1) == Levels{1.0e-6});
    // The values stay the same ones while the range moves.
    CHECK(stf::round_levels(3.0e-12, 3.0e-3, 4) == Levels{1.0e-10, 1.0e-8, 1.0e-6, 1.0e-4});

    // Between amounts less than three times apart: evenly spaced, as the marks of a ruler
    // are, the closest together that are no more than asked for.
    CHECK(stf::round_levels(3.0e-10, 7.0e-10, 8) ==
          Levels{3.5e-10, 4.0e-10, 4.5e-10, 5.0e-10, 5.5e-10, 6.0e-10, 6.5e-10});
    CHECK(stf::round_levels(2.1e-10, 4.9e-10, 8) == Levels{2.5e-10, 3.0e-10, 3.5e-10, 4.0e-10, 4.5e-10});
    CHECK(stf::round_levels(3.1e-10, 4.9e-10, 8) == Levels{3.5e-10, 4.0e-10, 4.5e-10});
    CHECK(stf::round_levels(3.1e-10, 4.9e-10, 9) ==
          Levels{3.2e-10, 3.4e-10, 3.6e-10, 3.8e-10, 4.0e-10, 4.2e-10, 4.4e-10, 4.6e-10, 4.8e-10});
    CHECK(stf::round_levels(3.1e-10, 4.9e-10, 2) == Levels{4.0e-10});
    CHECK(stf::round_levels(0.95, 2.05, 2) == Levels{1.0, 2.0});
    CHECK(stf::round_levels(0.95, 2.05, 1) == Levels{1.0}); // (of the first kind: as many, and those go first)
    CHECK(stf::round_levels(120.0, 345.0, 7) == Levels{150.0, 200.0, 250.0, 300.0});
    CHECK(stf::round_levels(120.0, 345.0, 3) == Levels{150.0, 200.0, 300.0}); // (likewise: 1.5, 2 and 3 hundred)
    // The Sun's field across a view of the Earth and its Moon: a part in a hundred from one
    // side to the other.
    CHECK(stf::round_levels(9.8e-9, 1.01e-8, 7) == Levels{9.85e-9, 9.9e-9, 9.95e-9, 1.0e-8, 1.005e-8});
    CHECK(stf::round_levels(9.8e-9, 1.01e-8, 4) == Levels{9.9e-9, 1.0e-8});
    CHECK(stf::round_levels(9.8e-9, 1.01e-8, 1) == Levels{1.0e-8});
    // One asked for where the largest step with a mark in reach has two: the first of them.
    CHECK(stf::round_levels(11.0, 14.5, 1) == Levels{12.0});
    // Three times apart or more: as above.
    CHECK(stf::round_levels(3.0e-10, 9.0e-10, 8) == Levels{5.0e-10, 7.0e-10});

    // Whatever the two are: between them, rising, no more than asked for, and never none.
    std::uint64_t seed = 12345;
    const auto random = [&] { // a number from 0 to 1
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<double>(seed >> 11) / 9007199254740992.0;
    };
    for (int i = 0; i < 20000; ++i) {
        const double lowest = std::pow(10.0, -14.0 + 16.0 * random());
        // From a part in a million more to a million times as much.
        const double highest = lowest * (1.0 + std::pow(10.0, -6.0 + 12.0 * random()));
        const auto most = static_cast<std::size_t>(1 + static_cast<int>(12.0 * random()));
        CAPTURE(lowest, highest, most);
        const Levels levels = stf::round_levels(lowest, highest, most);
        REQUIRE_FALSE(levels.empty());
        REQUIRE(levels.size() <= most);
        REQUIRE(levels.front() > lowest);
        REQUIRE(levels.back() < highest);
        REQUIRE(std::ranges::is_sorted(levels));
        REQUIRE(std::ranges::adjacent_find(levels) == levels.end());
        // Round: each is written with three digits at most, or is one of an even row whose
        // step is.
        for (const double level : levels) {
            const std::string digits = std::format("{:.12e}", level);
            const std::string step_digits =
                levels.size() > 1 ? std::format("{:.6e}", levels[1] - levels[0]) : "1.000000e+00";
            const bool round = digits.substr(4, 10) == "0000000000";
            const bool even_step = step_digits[0] == '1' || step_digits[0] == '2' || step_digits[0] == '5' ||
                                   step_digits[0] == '4' ||
                                   step_digits[0] == '9'; // (1.9999.. and 4.9999.. of differences)
            REQUIRE((round || even_step));
        }
    }

    CHECK(stf::round_levels(0.0, 1.0, 8).empty());
    CHECK(stf::round_levels(-1.0, 1.0, 8).empty());
    CHECK(stf::round_levels(2.0, 2.0, 8).empty());
    CHECK(stf::round_levels(2.0, 1.0, 8).empty());
    CHECK(stf::round_levels(1.0, std::numeric_limits<double>::infinity(), 8).empty());
    CHECK(stf::round_levels(1.0e-9, 1.0e-7, 0).empty());
}
