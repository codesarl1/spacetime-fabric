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

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

import stf.core;
import stf.gfx;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::gfx::SheetDescription;
using stf::gfx::SheetFrame;
using stf::gfx::SheetPatch;
using stf::gfx::SheetSource;

namespace {

// GM / c^2 and radii of the Sun, the Earth and the Moon [m].
constexpr double sun_gm = 1476.6;
constexpr double earth_gm = 4.435e-3;
constexpr double moon_gm = 5.455e-5;
constexpr double sun_radius = 6.957e8;
constexpr double earth_radius = 6.371e6;
constexpr double moon_radius = 1.7374e6;
constexpr double au = 1.495978707e11;

// The Sun at the origin, the Earth an astronomical unit away, the Moon beside it.
std::vector<SheetSource> sun_earth_moon() {
    return {{Vec3::Zero(), sun_gm, sun_radius},
            {Vec3(au, 0.0, 0.0), earth_gm, earth_radius},
            {Vec3(au + 2.5e8, 2.9e8, 0.0), moon_gm, moon_radius}};
}

// What the renderer's shader computes for a point of a patch, in single precision as there:
// (clock slowing - floor) / reference, built up from the patch's baseline and the difference
// each source makes between the patch's centre and the point.
//
// Written so that nothing large is subtracted from something large. With r0 and r the
// distances of the source from the centre and from the point, and R its radius:
//   both outside:  1/r - 1/r0 = (r0^2 - r^2) / ((r0 + r) r r0)
//   both inside:   (r0^2 - r^2) / (2 R^3)
//   and across the surface the two pieces on either side of it are added,
// with r0^2 - r^2 from the offsets directly and r0^2 - R^2 given per patch ("edge"). The
// trend, a linear function, comes off as its slope times the offset from the centre.
float shader_value(const SheetFrame& sheet, const SheetPatch& patch, float x, float y) {
    float value = patch.baseline - (sheet.tilt[0] * x + sheet.tilt[1] * y);
    for (std::size_t i = 0; i < sheet.source_count; ++i) {
        const float du = patch.sources[i][0];
        const float dv = patch.sources[i][1];
        const float h = patch.sources[i][2];
        const float g = patch.sources[i][3];
        const float radius = sheet.source_radii[i];
        const float edge = patch.edges[i];
        const float dx = x - du;
        const float dy = y - dv;
        if (stf::gfx::sheet_takes_whole(edge, radius, patch.outer_radius)) {
            // The centre of the patch is inside this body, which is small in the patch: its
            // part is not in the baseline, and is added whole.
            const float whole2 = dx * dx + dy * dy + h * h;
            value +=
                g * (whole2 < radius * radius ? (3.0F * radius * radius - whole2) / (2.0F * radius * radius) / radius
                                              : 1.0F / std::sqrt(whole2));
            continue;
        }
        const float r0 = std::sqrt(du * du + dv * dv + h * h);
        const float r = std::sqrt(dx * dx + dy * dy + h * h);
        const float difference = x * (2.0F * du - x) + y * (2.0F * dv - y); // r0^2 - r^2
        const float inside = difference - edge;                             // R^2 - r^2
        const float twice_square = 2.0F * radius * radius; // not the cube: that of a large black hole overflows
        float term = 0.0F;
        if (edge >= 0.0F && inside <= 0.0F) {
            term = difference / ((r0 + r) * r) / r0;
        } else if (edge < 0.0F && inside > 0.0F) {
            term = difference / twice_square / radius;
        } else if (inside > 0.0F) { // the point inside, the centre outside
            term = inside / twice_square / radius + edge / ((r0 + radius) * radius) / r0;
        } else { // the point outside, the centre inside
            term = inside / ((r + radius) * radius) / r + edge / twice_square / radius;
        }
        value += g * term;
    }
    return value;
}

SheetDescription describe(const std::vector<SheetSource>& sources, const Vec3& origin, double radius) {
    SheetDescription sheet;
    sheet.origin = origin;
    sheet.radius = radius;
    sheet.sources = sources;
    sheet.finest_detail = 1.0e-3 * radius;
    // Depth from the slowing at the rim to that at the origin.
    sheet.floor = stf::gfx::sheet_slowing(sources, origin + Vec3(0.0, radius, 0.0));
    sheet.reference = (stf::gfx::sheet_slowing(sources, origin) - sheet.floor) / 1000.0;
    sheet.depth_scale = 0.1 * radius;
    return sheet;
}

} // namespace

TEST_CASE("clock slowing is GM over c squared r outside a body and rounded off inside", "[gfx][sheet]") {
    const std::vector<SheetSource> earth = {{Vec3(1.0e9, 0.0, 0.0), earth_gm, earth_radius}};
    // At the surface: 6.96e-10, the well-known figure for the Earth.
    CHECK_THAT(stf::gfx::sheet_slowing(earth, Vec3(1.0e9 + earth_radius, 0.0, 0.0)), WithinRel(6.961e-10, 1e-3));
    CHECK_THAT(stf::gfx::sheet_slowing(earth, Vec3(1.0e9, 2.0e7, 0.0)), WithinRel(earth_gm / 2.0e7, 1e-14));
    // Inside: continuous at the surface, and half as deep again at the centre.
    const double surface = earth_gm / earth_radius;
    CHECK_THAT(stf::gfx::sheet_slowing(earth, Vec3(1.0e9, 0.0, earth_radius * (1.0 - 1e-9))), WithinRel(surface, 1e-8));
    CHECK_THAT(stf::gfx::sheet_slowing(earth, Vec3(1.0e9, 0.0, 0.0)), WithinRel(1.5 * surface, 1e-14));
    CHECK_THAT(stf::gfx::sheet_slowing(earth, Vec3(1.0e9, 0.5 * earth_radius, 0.0)), WithinRel(1.375 * surface, 1e-14));

    // Slowings add.
    const std::vector<SheetSource> all = sun_earth_moon();
    const Vec3 point(0.7 * au, 1.0e10, 3.0e9);
    double sum = 0.0;
    for (const SheetSource& source : all) {
        sum += source.gm_over_c2 / (point - source.position).norm();
    }
    CHECK_THAT(stf::gfx::sheet_slowing(all, point), WithinRel(sum, 1e-14));
    // A point mass has no inside, and no value at its own position.
    const std::vector<SheetSource> point_mass = {{Vec3::Zero(), 1.0, 0.0}};
    CHECK(stf::gfx::sheet_slowing(point_mass, Vec3(2.0, 0.0, 0.0)) == 0.5);
    CHECK(stf::gfx::sheet_slowing(point_mass, Vec3::Zero()) == 0.0);
}

TEST_CASE("the gradient of the clock slowing is its rate of change", "[gfx][sheet]") {
    const std::vector<SheetSource> all = sun_earth_moon();
    // Outside everything, inside the Earth, and just either side of its surface.
    for (const Vec3& point : {Vec3(0.7 * au, 1.0e10, 3.0e9), Vec3(au + 2.0e6, 1.0e6, -3.0e6),
                              Vec3(au + 6.3e6, 0.0, 0.0), Vec3(au, 6.4e6, 0.0)}) {
        const Vec3 gradient = stf::gfx::sheet_slowing_gradient(all, point);
        const double h = 1.0e-3 * (point - all[1].position).norm();
        for (int axis = 0; axis < 3; ++axis) {
            Vec3 step = Vec3::Zero();
            step[axis] = h;
            const double difference =
                (stf::gfx::sheet_slowing(all, point + step) - stf::gfx::sheet_slowing(all, point - step)) / (2.0 * h);
            CHECK_THAT(gradient[axis], WithinAbs(difference, 1e-5 * gradient.norm()));
        }
    }
    // It points at the mass: down the well.
    const std::vector<SheetSource> earth = {{Vec3::Zero(), earth_gm, earth_radius}};
    const Vec3 outside = stf::gfx::sheet_slowing_gradient(earth, Vec3(1.0e7, 0.0, 0.0));
    CHECK_THAT(outside.x(), WithinRel(-earth_gm / 1.0e14, 1e-14));
    CHECK(outside.y() == 0.0);
    CHECK(stf::gfx::sheet_slowing_gradient(earth, Vec3::Zero()).norm() == 0.0);
}

TEST_CASE("a trend is taken off the clock slowing before it becomes depth", "[gfx][sheet]") {
    const std::vector<SheetSource> all = sun_earth_moon();
    const std::vector<SheetSource> sun = {all[0]};
    SheetDescription sheet;
    sheet.sources = all;
    sheet.origin = all[1].position;
    sheet.reference = 1.0e-12;
    sheet.depth_scale = 1.0e6;
    const Vec3 point = all[1].position + Vec3(4.0e7, -9.0e7, 0.0);

    // Without one, the sheet graphs the slowing.
    CHECK(stf::gfx::sheet_level(sheet, point) == stf::gfx::sheet_slowing(all, point));

    // The Sun's uniform part at the Earth: its value and its slope there.
    sheet.trend = {.about = all[1].position,
                   .value = stf::gfx::sheet_slowing(sun, all[1].position),
                   .gradient = stf::gfx::sheet_slowing_gradient(sun, all[1].position)};
    CHECK(sheet.trend.at(all[1].position) == sheet.trend.value);
    // What is left of the Sun near the Earth is its tide: for a mass at distance d, of the
    // order GM x^2 / (c^2 d^3) at distance x from the Earth. 1e8 m away that is 4e-17, against
    // 1e-8 for the Sun's slowing itself.
    const double without_sun = stf::gfx::sheet_slowing(std::vector<SheetSource>{all[1], all[2]}, point);
    const double tide = stf::gfx::sheet_level(sheet, point) - without_sun;
    const double scale = sun_gm * 1.0e16 / (au * au * au);
    INFO("the Sun's tide there is " << tide << "; GM x^2 / (c^2 d^3) is " << scale);
    CHECK(std::abs(tide) < 2.0 * scale);
    CHECK(std::abs(tide) > 0.05 * scale);

    // Depth and placement follow what is graphed.
    sheet.floor = 0.0;
    const Vec3 placed = stf::gfx::embed_in_sheet(sheet, point);
    CHECK_THAT((point - placed).z(),
               WithinRel(stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, point)), 1e-12));

    // The renderer gets the slope along the plane's axes, in units of the reference, and the
    // value at the centre of each patch folded into its baseline.
    stf::gfx::OrbitCamera camera;
    camera.focus = sheet.origin;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    sheet.radius = 1.0e9;
    builder.set_sheet(sheet);
    CHECK_THAT(double{frame.sheet.tilt[0]}, WithinRel(sheet.trend.gradient.x() / sheet.reference, 1e-6));
    CHECK_THAT(double{frame.sheet.tilt[1]}, WithinRel(sheet.trend.gradient.y() / sheet.reference, 1e-6));
    // Each patch starts from the level at its centre, less the part of the body it is centred
    // in, which the renderer adds whole.
    REQUIRE(frame.sheet.patches.size() == 2);
    const double earth_at_its_centre = 1.5 * all[1].gm_over_c2 / all[1].radius;
    const double moon_at_its_centre = 1.5 * all[2].gm_over_c2 / all[2].radius;
    CHECK_THAT(double{frame.sheet.patches[0].baseline},
               WithinRel((stf::gfx::sheet_level(sheet, sheet.origin) - earth_at_its_centre) / sheet.reference, 1e-5));
    CHECK_THAT(double{frame.sheet.patches[1].baseline},
               WithinRel((stf::gfx::sheet_level(sheet, all[2].position) - moon_at_its_centre) / sheet.reference, 1e-5));
    CHECK_THAT(double{shader_value(frame.sheet, frame.sheet.patches[0], 0.0F, 0.0F)},
               WithinRel(stf::gfx::sheet_level(sheet, sheet.origin) / sheet.reference, 1e-6));
    CHECK_THAT(double{shader_value(frame.sheet, frame.sheet.patches[1], 0.0F, 0.0F)},
               WithinRel(stf::gfx::sheet_level(sheet, all[2].position) / sheet.reference, 1e-6));
}

TEST_CASE("depth follows the mapping, and bodies are embedded at the sheet's depth", "[gfx][sheet]") {
    SheetDescription sheet;
    sheet.floor = 1.0e-9;
    sheet.reference = 2.0e-9;
    sheet.depth_scale = 100.0;

    sheet.logarithmic = false;
    CHECK_THAT(stf::gfx::sheet_depth(sheet, 5.0e-9), WithinRel(200.0, 1e-12));
    CHECK(stf::gfx::sheet_depth(sheet, 0.5e-9) == 0.0); // shallower than the floor: flat
    sheet.logarithmic = true;
    CHECK_THAT(stf::gfx::sheet_depth(sheet, 5.0e-9), WithinRel(100.0 * std::log(3.0), 1e-12));
    CHECK(stf::gfx::sheet_depth(sheet, 1.0e-9) == 0.0);

    // A tilted plane through a body: the body moves down the normal by the depth at its centre.
    const std::vector<SheetSource> earth = {{Vec3(1.0e9, 2.0e9, -3.0e8), earth_gm, earth_radius}};
    sheet.sources = earth;
    sheet.origin = earth[0].position;
    sheet.normal = Vec3(0.0, 0.6, 0.8);
    sheet.axis_u = Vec3(1.0, 0.0, 0.0);
    sheet.axis_v = Vec3(0.0, 0.8, -0.6);
    sheet.floor = 0.0;
    sheet.reference = 1.0e-10;
    const double depth_at_centre = stf::gfx::sheet_depth(sheet, 1.5 * earth_gm / earth_radius);
    const Vec3 embedded = stf::gfx::embed_in_sheet(sheet, earth[0].position);
    CHECK((embedded - (earth[0].position - depth_at_centre * sheet.normal)).norm() < 1e-6);

    // A point above the plane keeps its height above the sheet: it moves by the depth at its foot.
    const Vec3 foot = sheet.origin + 3.0e7 * sheet.axis_u - 1.0e7 * sheet.axis_v;
    const Vec3 above = foot + 5.0e6 * sheet.normal;
    const double depth_at_foot = stf::gfx::sheet_depth(sheet, stf::gfx::sheet_slowing(earth, foot));
    CHECK((stf::gfx::embed_in_sheet(sheet, above) - (above - depth_at_foot * sheet.normal)).norm() < 1e-6);
    CHECK(depth_at_foot < depth_at_centre);

    // Unless the sheet flattens: then it is drawn on the sheet, where its foot is.
    sheet.flatten = true;
    CHECK((stf::gfx::embed_in_sheet(sheet, above) - (foot - depth_at_foot * sheet.normal)).norm() < 1e-6);
    CHECK((stf::gfx::embed_in_sheet(sheet, foot) - (foot - depth_at_foot * sheet.normal)).norm() < 1e-6);
}

TEST_CASE("things are placed as if a body drawn larger than it is had the size it is drawn with", "[gfx][sheet]") {
    // The Moon, drawn as a dot 20 000 km in radius, beside the Earth, drawn at its size.
    std::vector<SheetSource> sources = sun_earth_moon();
    const double dot = 2.0e7;
    sources[2].drawn_radius = dot;
    sources[1].drawn_radius = 0.5 * earth_radius; // smaller than the body: no effect
    SheetDescription sheet;
    sheet.sources = sources;
    sheet.origin = sources[1].position;
    sheet.reference = 1.0e-12;
    sheet.depth_scale = 1.0e6;
    const Vec3 moon = sources[2].position;

    // Outside the dot, and anywhere near the Earth, placement follows the sheet.
    for (const Vec3& point : {Vec3(moon + Vec3(dot * 1.001, 0.0, 0.0)), Vec3(moon + Vec3(0.0, -3.0e8, 0.0)),
                              sources[1].position, Vec3(sources[1].position + Vec3(3.0e6, 0.0, 0.0))}) {
        CHECK(stf::gfx::sheet_placement_level(sheet, point) == stf::gfx::sheet_level(sheet, point));
    }
    // Inside it, the Moon's part is that of a uniform sphere the size of the dot.
    const std::vector<SheetSource> others = {sources[0], sources[1]};
    for (const double r : {0.0, 1.0e6, moon_radius, 5.0e6, 1.9e7}) {
        const Vec3 point = moon + Vec3(0.6 * r, -0.8 * r, 0.0);
        const double expected =
            stf::gfx::sheet_slowing(others, point) + moon_gm * (3.0 * dot * dot - r * r) / (2.0 * dot * dot * dot);
        CHECK_THAT(stf::gfx::sheet_placement_level(sheet, point), WithinRel(expected, 1e-13));
        CHECK(stf::gfx::sheet_placement_level(sheet, point) < stf::gfx::sheet_level(sheet, point));
    }
    // No jump at the edge of the dot.
    CHECK_THAT(stf::gfx::sheet_placement_level(sheet, moon + Vec3(dot * (1.0 - 1e-9), 0.0, 0.0)),
               WithinRel(stf::gfx::sheet_level(sheet, moon + Vec3(dot, 0.0, 0.0)), 1e-9));

    // That is the level things are placed at.
    const Vec3 placed = stf::gfx::embed_in_sheet(sheet, moon);
    CHECK_THAT((moon - placed).z(),
               WithinRel(stf::gfx::sheet_depth(sheet, stf::gfx::sheet_placement_level(sheet, moon)), 1e-12));
    CHECK((moon - placed).z() < stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, moon)));

    // The renderer is told both radii; the drawn one is never the smaller.
    stf::gfx::OrbitCamera camera;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    sheet.radius = 1.0e9;
    builder.set_sheet(sheet);
    CHECK_THAT(double{frame.sheet.source_radii[2]}, WithinRel(moon_radius, 1e-6));
    CHECK_THAT(double{frame.sheet.drawn_radii[2]}, WithinRel(dot, 1e-6));
    CHECK(frame.sheet.drawn_radii[1] == frame.sheet.source_radii[1]);
    CHECK(frame.sheet.drawn_radii[0] == frame.sheet.source_radii[0]);
}

TEST_CASE("a polar grid is a disc of counter-clockwise triangles without gaps", "[gfx][sheet]") {
    const std::uint32_t rings = 7;
    const std::uint32_t sectors = 12;
    const std::vector<std::uint32_t> indices = stf::gfx::polar_grid_indices(rings, sectors);
    REQUIRE(indices.size() == 6U * (rings - 1) * sectors + 3U * sectors);

    // Vertex positions as the renderer generates them.
    const auto position = [&](std::uint32_t index) {
        if (index == rings * sectors) {
            return std::array<double, 2>{0.0, 0.0};
        }
        const double radius = 1.0 + index / sectors;
        const double angle = 6.283185307179586 * (index % sectors) / sectors;
        return std::array<double, 2>{radius * std::cos(angle), radius * std::sin(angle)};
    };

    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    double area = 0.0;
    bool counter_clockwise = true;
    for (std::size_t i = 0; i < indices.size(); i += 3) {
        const std::array<std::uint32_t, 3> t = {indices[i], indices[i + 1], indices[i + 2]};
        for (std::size_t k = 0; k < 3; ++k) {
            REQUIRE(t[k] <= rings * sectors);
            ++edges[{t[k], t[(k + 1) % 3]}];
        }
        const auto a = position(t[0]);
        const auto b = position(t[1]);
        const auto c = position(t[2]);
        const double twice_area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        counter_clockwise = counter_clockwise && twice_area > 0.0;
        area += 0.5 * twice_area;
    }
    CHECK(counter_clockwise);

    // Every edge is used once in each direction, except the rim, which is used once.
    int rim_edges = 0;
    bool consistent = true;
    for (const auto& [edge, count] : edges) {
        consistent = consistent && count == 1;
        if (!edges.contains({edge.second, edge.first})) {
            ++rim_edges;
            consistent = consistent && edge.first / sectors == rings - 1 && edge.second / sectors == rings - 1;
        }
    }
    CHECK(consistent);
    CHECK(rim_edges == static_cast<int>(sectors));
    // Together the triangles cover the polygon through the outermost ring (radius 7).
    CHECK_THAT(area, WithinRel(0.5 * sectors * 49.0 * std::sin(6.283185307179586 / sectors), 1e-12));

    CHECK(stf::gfx::polar_grid_indices(0, 12).empty());
    CHECK(stf::gfx::polar_grid_indices(4, 2).empty());
    CHECK(stf::gfx::polar_grid_indices(1, 3).size() == 9); // just the fan
}

TEST_CASE("the sheet's mesh is refined around each body away from the centre", "[gfx][sheet]") {
    const std::vector<SheetSource> sources = sun_earth_moon();
    stf::gfx::OrbitCamera camera;
    camera.focus = sources[1].position; // looking at the Earth
    camera.distance = 1.5e9;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    CHECK_FALSE(frame.sheet.enabled);

    SheetDescription sheet = describe(sources, sources[1].position, 2.0e9);
    sheet.grid_spacing = 1.0e8;
    sheet.grid_minor_strength = 0.25;
    sheet.grid_main_strength = 0.75;
    builder.set_sheet(sheet);
    const SheetFrame& out = frame.sheet;
    REQUIRE(out.enabled);
    CHECK(out.source_count == 3);
    CHECK(out.radius == 2.0e9F);
    CHECK(out.rings == sheet.rings);
    CHECK(out.sectors == sheet.sectors);
    CHECK(out.grid_spacing == 1.0e8F);
    CHECK(out.grid_minor_strength == 0.25F);
    CHECK(out.grid_main_strength == 0.75F);
    CHECK(out.logarithmic);
    CHECK_FALSE(out.flatten);
    CHECK(out.flat_grid_strength == 0.0F); // not unless asked for

    // The origin is given relative to the eye: it is the camera's focus, `distance` ahead.
    const Vec3 expected_origin = camera.focus - camera.eye();
    CHECK_THAT(double{out.origin[0]}, WithinAbs(expected_origin.x(), 200.0));
    CHECK_THAT(double{out.origin[2]}, WithinAbs(expected_origin.z(), 200.0));

    // The base patch spans the sheet around the origin. The Earth is at its centre and needs
    // no patch of its own; the Sun is far off the sheet; the Moon gets one.
    REQUIRE(out.patches.size() == 2);
    const SheetPatch& base = out.patches[0];
    CHECK(base.owner == -1);
    CHECK(base.center[0] == 0.0F);
    CHECK(base.outer_radius == 2.0e9F);
    CHECK(base.inner_radius == 2.0e6F);
    // The centre is the deepest place, 1000 by construction. The Earth, in which it lies, is
    // small in the patch, so its part is not in the baseline: the renderer adds it whole.
    CHECK(stf::gfx::sheet_takes_whole(base.edges[1], out.source_radii[1], base.outer_radius));
    // the Sun, far outside
    CHECK_FALSE(stf::gfx::sheet_takes_whole(base.edges[0], out.source_radii[0], base.outer_radius));
    const double earth_at_its_centre = 1.5 * earth_gm / earth_radius / sheet.reference;
    CHECK_THAT(double{base.baseline}, WithinRel(1000.0 - earth_at_its_centre, 1e-5));
    CHECK(earth_at_its_centre > 900.0);
    CHECK_THAT(double{shader_value(out, base, 0.0F, 0.0F)}, WithinRel(1000.0, 1e-5));

    const SheetPatch& moon = out.patches[1];
    CHECK(moon.owner == 2);
    CHECK_THAT(double{moon.center[0]}, WithinRel(2.5e8, 1e-6));
    CHECK_THAT(double{moon.center[1]}, WithinRel(2.9e8, 1e-6));
    const double moon_distance = std::hypot(2.5e8, 2.9e8);
    CHECK_THAT(double{moon.outer_radius}, WithinRel(0.3 * moon_distance, 1e-6));
    CHECK(moon.inner_radius == base.inner_radius); // nothing finer than the finest detail
    CHECK_THAT(double{out.source_radii[1]}, WithinRel(earth_radius, 1e-6));

    // Sources are given relative to each patch's centre: the Moon is at the centre of its own.
    CHECK(moon.sources[2][0] == 0.0F);
    CHECK(moon.sources[2][1] == 0.0F);
    CHECK_THAT(double{moon.sources[1][0]}, WithinRel(-2.5e8, 1e-6));
    CHECK_THAT(double{base.sources[0][0]}, WithinRel(-au, 1e-6));
    CHECK_THAT(double{moon.sources[0][0]}, WithinRel(-au - 2.5e8, 1e-6));
    // ... with (distance^2 - radius^2) alongside: negative at the centre of a body.
    CHECK_THAT(double{base.edges[1]}, WithinRel(-earth_radius * earth_radius, 1e-6));
    CHECK_THAT(double{moon.edges[2]}, WithinRel(-moon_radius * moon_radius, 1e-6));
    CHECK_THAT(double{moon.edges[1]}, WithinRel(moon_distance * moon_distance - earth_radius * earth_radius, 1e-6));

    // With finer detail asked for, the Moon's rings start inside the Moon.
    sheet.finest_detail = 1.0e3;
    builder.set_sheet(sheet);
    REQUIRE(out.patches.size() == 2);
    CHECK_THAT(double{out.patches[1].inner_radius}, WithinRel(0.03 * moon_radius, 1e-6));

    // A sheet drawn flat is one plane: the base patch draws all of it.
    sheet.flat = true;
    builder.set_sheet(sheet);
    REQUIRE(out.patches.size() == 1);
    CHECK(out.patches[0].owner == -1);
    CHECK(out.source_count == 3); // its colour still comes from every mass
    sheet.flat = false;
    builder.set_sheet(sheet);
    CHECK(out.patches.size() == 2);

    // A new frame has no sheet until it is set again.
    const stf::gfx::SceneBuilder next(frame, camera, 800, 600);
    CHECK_FALSE(frame.sheet.enabled);
    CHECK(frame.sheet.patches.empty());
}

TEST_CASE("a body's patch stops short of the nearest heavier body", "[gfx][sheet]") {
    // Seen from the Sun: the Earth's patch reaches 0.3 au; the Moon's only 0.3 of the way to
    // the Earth, so it sits inside the Earth's patch and cuts its hole there.
    const std::vector<SheetSource> sources = sun_earth_moon();
    stf::gfx::OrbitCamera camera;
    camera.distance = 3.0e11;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    SheetDescription sheet = describe(sources, Vec3::Zero(), 6.0e11);
    sheet.finest_detail = 1.0e6;
    builder.set_sheet(sheet);

    REQUIRE(frame.sheet.patches.size() == 3);
    CHECK(frame.sheet.patches[1].owner == 1);
    CHECK_THAT(double{frame.sheet.patches[1].outer_radius}, WithinRel(0.3 * au, 1e-6));
    CHECK(frame.sheet.patches[2].owner == 2);
    CHECK_THAT(double{frame.sheet.patches[2].outer_radius}, WithinRel(0.3 * std::hypot(2.5e8, 2.9e8), 1e-6));

    // Two equal masses either side of the centre: each reaches 0.3 of the way to the centre.
    const std::vector<SheetSource> twins = {{Vec3(-1.0e9, 0.0, 0.0), 1.0, 1.0e6}, {Vec3(1.0e9, 0.0, 0.0), 1.0, 1.0e6}};
    sheet = describe(twins, Vec3::Zero(), 5.0e9);
    sheet.finest_detail = 1.0e6;
    builder.set_sheet(sheet);
    REQUIRE(frame.sheet.patches.size() == 3);
    CHECK_THAT(double{frame.sheet.patches[1].outer_radius}, WithinRel(3.0e8, 1e-6));
    CHECK_THAT(double{frame.sheet.patches[2].outer_radius}, WithinRel(3.0e8, 1e-6));
}

// The numbers the GPU works with are single precision. Adding up GM / (c^2 r) directly would
// lose the Earth's well in the rounding of the Sun's term, which is a hundred times larger
// and almost constant across the view. The patches avoid that; this checks the arithmetic the
// shader does, in the precision it does it in, against double precision.
TEST_CASE("single precision is enough for the sheet at any zoom, the way it is computed", "[gfx][sheet]") {
    const std::vector<SheetSource> sources = sun_earth_moon();
    stf::gfx::OrbitCamera camera;
    camera.focus = sources[1].position;

    // The slowing itself; and less the Sun's and the Moon's uniform part at the Earth, as an
    // observer falling with the Earth finds it.
    const bool falling_with_the_earth = GENERATE(false, true);
    CAPTURE(falling_with_the_earth);
    stf::gfx::SheetTrend trend;
    if (falling_with_the_earth) {
        const std::vector<SheetSource> others = {sources[0], sources[2]};
        trend = {.about = sources[1].position,
                 .value = stf::gfx::sheet_slowing(others, sources[1].position),
                 .gradient = stf::gfx::sheet_slowing_gradient(others, sources[1].position)};
    }

    // The Earth-Moon system, the Earth, and patches of ground 200 km and 2 km across.
    for (const double radius : {2.0e9, 2.0e7, 2.0e5, 2.0e3}) {
        CAPTURE(radius);
        camera.distance = radius;
        stf::gfx::SceneFrame frame;
        stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
        // The close views are centred on a point just above the Earth's surface, so that the
        // surface, where the formula changes, runs through the middle of them.
        const Vec3 origin =
            sources[1].position + (radius < 1.0e6 ? Vec3(earth_radius + 0.1 * radius, 0.0, 0.0) : Vec3(Vec3::Zero()));
        SheetDescription sheet = describe(sources, origin, radius);
        sheet.trend = trend;
        // The scale: the difference between the highest and the lowest point is 1000.
        double lowest = 1.0e300;
        double highest = -1.0e300;
        for (int i = 0; i < 400; ++i) {
            const double r = radius * (i + 0.5) / 400.0;
            const Vec3 point = origin + r * Vec3(std::cos(0.7 * i), std::sin(0.7 * i), 0.0);
            lowest = std::min(lowest, stf::gfx::sheet_level(sheet, point));
            highest = std::max(highest, stf::gfx::sheet_level(sheet, point));
        }
        sheet.floor = lowest;
        sheet.reference = (highest - lowest) / 1000.0;
        builder.set_sheet(sheet);

        double worst = 0.0;
        double direct_worst = 0.0;
        for (const SheetPatch& patch : frame.sheet.patches) {
            for (int i = 0; i < 400; ++i) {
                // Points spiralling out from the patch's centre to its edge.
                const double r = double{patch.outer_radius} * (i + 0.5) / 400.0;
                const auto x = static_cast<float>(r * std::cos(0.7 * i));
                const auto y = static_cast<float>(r * std::sin(0.7 * i));
                const Vec3 point = sheet.origin + (double{patch.center[0]} + double{x}) * sheet.axis_u +
                                   (double{patch.center[1]} + double{y}) * sheet.axis_v;
                const double exact = (stf::gfx::sheet_level(sheet, point) - sheet.floor) / sheet.reference;
                worst = std::max(worst, std::abs(double{shader_value(frame.sheet, patch, x, y)} - exact));

                // The direct way, for comparison: single-precision sum, then subtract the floor.
                float sum = 0.0F;
                for (const SheetSource& source : sources) {
                    const auto distance = static_cast<float>((point - source.position).norm());
                    const auto size = static_cast<float>(source.radius);
                    const auto gm = static_cast<float>(source.gm_over_c2);
                    sum += distance >= size
                               ? gm / distance
                               : gm * (3.0F * size * size - distance * distance) / (2.0F * size * size * size);
                }
                const double direct = (double{sum} - trend.at(point) - sheet.floor) / sheet.reference;
                direct_worst = std::max(direct_worst, std::abs(direct - exact));
            }
        }
        INFO("of a range of 1000: error as computed " << worst << "; error of the direct sum " << direct_worst);
        // A hundredth of a pixel on a sheet a thousand pixels deep.
        CHECK(worst < 0.01);
        if (radius < 1.0e4) {
            CHECK(direct_worst > 1.0); // the reason for doing it this way: whole pixels of noise
        }
    }
}

// The largest things shown: the two black holes of the quasar OJ 287. The heavier has a radius
// of 2.7e13 m, whose cube is beyond single precision, and the view is of 1e16 m.
TEST_CASE("single precision is enough for the sheet around the largest black holes", "[gfx][sheet][large]") {
    const double large = 2.71e13; // GM / c^2 of 18.35 billion solar masses [m]
    const double small = 2.2e11;  // of 150 million
    const std::vector<SheetSource> sources = {{Vec3::Zero(), large, large}, {Vec3(2.4e15, 1.2e15, 0.0), small, small}};
    stf::gfx::OrbitCamera camera;

    struct View {
        Vec3 origin;
        double radius;
    };
    // As far as the camera goes (three times its greatest distance); as the scenario opens;
    // the surface of the larger through the middle of the view; and that of the smaller.
    for (const View& view :
         {View{Vec3::Zero(), 3.0 * stf::gfx::OrbitCamera::max_distance}, View{Vec3::Zero(), 3.0e16},
          View{Vec3(large, 0.0, 0.0), 1.0e13}, View{sources[1].position + Vec3(0.0, small, 0.0), 1.0e11}}) {
        CAPTURE(view.radius);
        camera.focus = view.origin;
        camera.distance = view.radius;
        stf::gfx::SceneFrame frame;
        stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
        SheetDescription sheet = describe(sources, view.origin, view.radius);
        double lowest = 1.0e300;
        double highest = -1.0e300;
        for (int i = 0; i < 400; ++i) {
            const double r = view.radius * (i + 0.5) / 400.0;
            const Vec3 point = view.origin + r * Vec3(std::cos(0.7 * i), std::sin(0.7 * i), 0.0);
            lowest = std::min(lowest, stf::gfx::sheet_level(sheet, point));
            highest = std::max(highest, stf::gfx::sheet_level(sheet, point));
        }
        sheet.floor = lowest;
        sheet.reference = (highest - lowest) / 1000.0;
        builder.set_sheet(sheet);
        REQUIRE(frame.sheet.patches.size() >= 1);

        double worst = 0.0;
        for (const SheetPatch& patch : frame.sheet.patches) {
            CAPTURE(patch.owner);
            // Where the patch is centred: on the sheet's origin, or on the body it is for. The
            // renderer is told in single precision, which puts a patch 2.7e15 m from the
            // origin 1e8 m to the side at most: a hundred-millionth of the view, in which a
            // pixel is a thousandth.
            const Vec3 centre = patch.owner < 0 ? view.origin : sources[static_cast<std::size_t>(patch.owner)].position;
            const Vec3 told =
                sheet.origin + double{patch.center[0]} * sheet.axis_u + double{patch.center[1]} * sheet.axis_v;
            CHECK((told - centre).norm() < 1.0e-7 * view.radius);
            for (int i = 0; i < 400; ++i) {
                const double r = double{patch.outer_radius} * (i + 0.5) / 400.0;
                const auto x = static_cast<float>(r * std::cos(0.7 * i));
                const auto y = static_cast<float>(r * std::sin(0.7 * i));
                const Vec3 point = centre + double{x} * sheet.axis_u + double{y} * sheet.axis_v;
                const double exact = (stf::gfx::sheet_level(sheet, point) - sheet.floor) / sheet.reference;
                const float computed = shader_value(frame.sheet, patch, x, y);
                REQUIRE(std::isfinite(computed));
                worst = std::max(worst, std::abs(double{computed} - exact));
            }
        }
        INFO("of a range of 1000: error " << worst);
        CHECK(worst < 0.01);
    }

    // What went wrong with the cube: a number too large for single precision is infinite,
    // and dividing by it leaves nothing of the half of the well that is inside the hole.
    const auto radius = static_cast<float>(large);
    CHECK(std::isinf(2.0F * radius * radius * radius));
    CHECK(std::isfinite(2.0F * radius * radius));
}

// A black hole of ten solar masses and the star that goes round it, both in view. The scale
// is fitted to what can be seen of the hole's well (see view::plan_sheet), and the bottom of
// that well, which cannot, is ten million times deeper than the scale is long.
TEST_CASE("single precision is enough where the bottom of a well is far below what the sheet shows",
          "[gfx][sheet][compact]") {
    const double hole = 1.4e4; // GM / c^2 of 9.6 solar masses [m], and the radius it is given
    const std::vector<SheetSource> sources = {{Vec3::Zero(), hole, hole}, {Vec3(1.6e11, 1.2e11, 0.0), 1.4e3, 6.6e8}};
    stf::gfx::OrbitCamera camera;
    const double radius = 6.0e11;
    camera.distance = 2.0e11;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    SheetDescription sheet = describe(sources, Vec3::Zero(), radius);
    // From the rim to the level 1e9 m from the hole, where a dot three pixels across ends.
    sheet.floor = stf::gfx::sheet_level(sheet, Vec3(0.0, radius, 0.0));
    sheet.reference = (1.5 * hole / 1.0e9 - sheet.floor) / 1000.0;
    builder.set_sheet(sheet);
    REQUIRE(frame.sheet.patches.size() == 2);
    const SheetPatch& base = frame.sheet.patches[0];
    REQUIRE(stf::gfx::sheet_takes_whole(base.edges[0], frame.sheet.source_radii[0], base.outer_radius));
    // The bottom of the well, on the scale of the sheet: single precision holds such a number
    // to 8, and the baseline would be it were the hole's part taken as a difference.
    const double bottom = (stf::gfx::sheet_level(sheet, Vec3::Zero()) - sheet.floor) / sheet.reference;
    CHECK(bottom > 7.0e7);
    CHECK(std::abs(double{base.baseline}) < 1.0);

    double worst = 0.0;
    double as_a_difference_worst = 0.0;
    for (const SheetPatch& patch : frame.sheet.patches) {
        const Vec3 centre =
            patch.owner < 0 ? Vec3(Vec3::Zero()) : sources[static_cast<std::size_t>(patch.owner)].position;
        for (int i = 0; i < 400; ++i) {
            const double r = double{patch.outer_radius} * (i + 0.5) / 400.0;
            const auto x = static_cast<float>(r * std::cos(0.7 * i));
            const auto y = static_cast<float>(r * std::sin(0.7 * i));
            const Vec3 point = centre + double{x} * sheet.axis_u + double{y} * sheet.axis_v;
            const double exact = (stf::gfx::sheet_level(sheet, point) - sheet.floor) / sheet.reference;
            worst = std::max(worst, std::abs(double{shader_value(frame.sheet, patch, x, y)} - exact));
            if (patch.owner < 0) {
                // The other way: from the level at the centre, the hole's part as the
                // difference between here and there.
                const auto from_bottom = static_cast<float>(bottom);
                const auto g = static_cast<float>(hole / sheet.reference);
                const auto size = static_cast<float>(hole);
                const float distance = std::hypot(x, y);
                const float difference = from_bottom + g * (1.0F / distance - 1.5F / size);
                const double others = (sources[1].gm_over_c2 / (point - sources[1].position).norm() -
                                       sources[1].gm_over_c2 / sources[1].position.norm()) /
                                      sheet.reference;
                as_a_difference_worst = std::max(as_a_difference_worst, std::abs(double{difference} + others - exact));
            }
        }
    }
    INFO("of a range of 1000: error " << worst << "; with the hole's part as a difference " << as_a_difference_worst);
    CHECK(worst < 0.01);
    CHECK(as_a_difference_worst > 1.0); // the reason for taking it whole
    // At the centre itself, the bottom: to single precision.
    CHECK_THAT(double{shader_value(frame.sheet, base, 0.0F, 0.0F)}, WithinRel(bottom, 1e-6));
}

TEST_CASE("with more masses than the sheet takes, the heaviest are used", "[gfx][sheet]") {
    std::vector<SheetSource> sources;
    for (int i = 0; i < 20; ++i) {
        // Masses 1, 2, ..., 20 in a row.
        sources.push_back({Vec3(1.0e6 * (i + 1), 0.0, 0.0), 1.0e-3 * (i + 1), 1.0e3});
    }
    stf::gfx::OrbitCamera camera;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    SheetDescription sheet;
    sheet.radius = 1.0e8;
    sheet.sources = sources;
    sheet.reference = 1.0;
    builder.set_sheet(sheet);

    CHECK(frame.sheet.patches.size() <= stf::gfx::max_sheet_sources + 1);
    REQUIRE(frame.sheet.source_count == stf::gfx::max_sheet_sources);
    // The four lightest (the first four) are left out; the rest keep their order.
    CHECK_THAT(double{frame.sheet.patches[0].sources[0][0]}, WithinRel(5.0e6, 1e-6));
    CHECK_THAT(double{frame.sheet.patches[0].sources[0][3]}, WithinRel(5.0e-3, 1e-6));
    CHECK_THAT(double{frame.sheet.patches[0].sources[15][0]}, WithinRel(2.0e7, 1e-6));
}

TEST_CASE("patches are laid out sensibly in awkward cases", "[gfx][sheet]") {
    stf::gfx::OrbitCamera camera;
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
    SheetDescription sheet;
    sheet.radius = 1.0e9;
    sheet.finest_detail = 1.0e6;
    sheet.reference = 1.0e-12;

    SECTION("no masses: a flat sheet with one patch") {
        builder.set_sheet(sheet);
        REQUIRE(frame.sheet.patches.size() == 1);
        CHECK(frame.sheet.source_count == 0);
        CHECK(frame.sheet.patches[0].baseline == 0.0F);
    }
    SECTION("a body far outside the sheet shapes it but gets no patch") {
        const std::vector<SheetSource> sources = {{Vec3(5.0e9, 0.0, 0.0), 1.0, 1.0e6}};
        sheet.sources = sources;
        builder.set_sheet(sheet);
        CHECK(frame.sheet.patches.size() == 1);
        CHECK(frame.sheet.source_count == 1);
    }
    SECTION("a body just outside the sheet gets a patch, because the patch reaches in") {
        const std::vector<SheetSource> sources = {{Vec3(1.2e9, 0.0, 0.0), 1.0, 1.0e6}};
        sheet.sources = sources;
        builder.set_sheet(sheet);
        REQUIRE(frame.sheet.patches.size() == 2);
        CHECK_THAT(double{frame.sheet.patches[1].outer_radius}, WithinRel(0.3 * 1.2e9, 1e-6));
    }
    SECTION("a body close to the centre is left to the base patch") {
        const std::vector<SheetSource> sources = {{Vec3(4.0e6, 0.0, 0.0), 1.0, 1.0e6}};
        sheet.sources = sources;
        builder.set_sheet(sheet);
        CHECK(frame.sheet.patches.size() == 1);
    }
    SECTION("a body above the plane is placed by its foot in the plane") {
        const std::vector<SheetSource> sources = {{Vec3(3.0e8, -4.0e8, 2.0e8), 1.0, 1.0e6}};
        sheet.sources = sources;
        builder.set_sheet(sheet);
        REQUIRE(frame.sheet.patches.size() == 2);
        CHECK_THAT(double{frame.sheet.patches[1].center[0]}, WithinRel(3.0e8, 1e-6));
        CHECK_THAT(double{frame.sheet.patches[1].center[1]}, WithinRel(-4.0e8, 1e-6));
        CHECK_THAT(double{frame.sheet.patches[1].outer_radius}, WithinRel(0.3 * 5.0e8, 1e-6));
        CHECK_THAT(double{frame.sheet.patches[1].sources[0][2]}, WithinRel(2.0e8, 1e-6)); // its height
        CHECK_THAT(double{frame.sheet.patches[1].edges[0]}, WithinRel(4.0e16 - 1.0e12, 1e-6));
        CHECK(frame.sheet.patches[1].sources[0][0] == 0.0F);
    }
    SECTION("the finest detail is kept within reason") {
        sheet.finest_detail = 0.0;
        builder.set_sheet(sheet);
        CHECK(frame.sheet.patches[0].inner_radius == 1.0e3F); // a millionth of the radius
        sheet.finest_detail = 5.0e9;
        builder.set_sheet(sheet);
        CHECK(frame.sheet.patches[0].inner_radius == 1.0e8F); // a tenth of it
    }
    SECTION("a mass without a size is given the size of the finest detail") {
        const std::vector<SheetSource> sources = {{Vec3(3.0e8, 0.0, 0.0), 1.0, 0.0}};
        sheet.sources = sources;
        builder.set_sheet(sheet);
        REQUIRE(frame.sheet.patches.size() == 2);
        CHECK(frame.sheet.source_radii[0] == 1.0e6F);
        // Its well has a bottom: 1.5 GM / (c^2 R) over the reference, a finite number. That is
        // the mass's own part, which its patch takes whole: nothing else is at its centre.
        CHECK_THAT(double{frame.sheet.patches[1].baseline}, WithinAbs(0.0, 1e-3));
        CHECK_THAT(double{shader_value(frame.sheet, frame.sheet.patches[1], 0.0F, 0.0F)},
                   WithinRel(1.5 / 1.0e6 / 1.0e-12, 1e-5));
    }
}

TEST_CASE("the flat grid is handed to the renderer with a strength from nothing to all", "[gfx][sheet]") {
    const std::vector<SheetSource> sources = sun_earth_moon();
    stf::gfx::OrbitCamera camera;
    camera.focus = sources[1].position;
    camera.distance = 1.5e9;
    SheetDescription sheet = describe(sources, sources[1].position, 2.0e9);
    const auto handed_on = [&] {
        stf::gfx::SceneFrame frame;
        stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
        builder.set_sheet(sheet);
        return frame.sheet;
    };

    sheet.flat_grid_strength = 0.4;
    sheet.flat_grid_onset = 5.0e6;
    CHECK(handed_on().flat_grid_strength == 0.4F);
    CHECK(handed_on().flat_grid_onset == 5.0e6F);

    sheet.flat_grid_strength = 1.7;
    CHECK(handed_on().flat_grid_strength == 1.0F);
    sheet.flat_grid_strength = -0.3;
    sheet.flat_grid_onset = -1.0;
    CHECK(handed_on().flat_grid_strength == 0.0F);
    CHECK(handed_on().flat_grid_onset == 0.0F);
}

TEST_CASE("the grid's anchor is handed to the renderer as the nearest crossing of whole lines", "[gfx][sheet]") {
    const std::vector<SheetSource> sources = sun_earth_moon();
    stf::gfx::OrbitCamera camera;
    camera.focus = sources[1].position;
    camera.distance = 1.5e9;
    SheetDescription sheet = describe(sources, sources[1].position, 2.0e9);
    sheet.grid_spacing = 1.0e7;
    const auto handed_on = [&] {
        stf::gfx::SceneFrame frame;
        stf::gfx::SceneBuilder builder(frame, camera, 800, 600);
        builder.set_sheet(sheet);
        return frame.sheet.grid_anchor;
    };
    CHECK(handed_on() == std::array<float, 2>{0.0F, 0.0F}); // unless told otherwise, at the centre of the sheet

    // Lines at full strength are a hundred spacings apart: any crossing of them will do, and
    // the nearest is a number that single precision holds well, however far the anchor is.
    sheet.grid_anchor = {3.0e8, -2.5e8};
    CHECK(handed_on() == std::array<float, 2>{3.0e8F, -2.5e8F});
    sheet.grid_anchor = {7.0e9 + 3.0e8, -4.0e12 - 2.5e8};
    CHECK(handed_on() == std::array<float, 2>{3.0e8F, -2.5e8F});
    sheet.grid_anchor = {1.0e9 + 6.0e8, 0.0}; // nearer the next crossing than this one
    CHECK(handed_on() == std::array<float, 2>{-4.0e8F, 0.0F});
    for (const double far : {1.234567e13, -9.87654e14}) {
        sheet.grid_anchor = {far, -far};
        const std::array<float, 2> anchor = handed_on();
        CHECK(std::abs(anchor[0]) <= 50.0F * 1.0e7F);
        CHECK(std::abs(anchor[1]) <= 50.0F * 1.0e7F);
        // The same lines: it differs from the anchor by a whole number of hundreds of spacings.
        const double hundreds = (far - double{anchor[0]}) / 1.0e9;
        CHECK_THAT(hundreds, WithinAbs(std::round(hundreds), 1e-4));
    }
}
