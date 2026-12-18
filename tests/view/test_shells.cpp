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
#include <functional>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::BodyInfo;
using stf::Scenario;
using stf::Simulation;
using stf::State;
using stf::Vec3;
using stf::gfx::OrbitCamera;
using stf::gfx::SceneFrame;
using stf::view::FabricForm;
using stf::view::FieldFrame;
using stf::view::SceneComposer;
using stf::view::ShellPlan;
using stf::view::ViewSettings;

namespace {

constexpr std::uint32_t width = 1280;
constexpr std::uint32_t height = 720;
constexpr double c2 = stf::constants::c2;

namespace gm {
constexpr double earth = 3.9860043550702266e14;
} // namespace gm

// Bodies made up for a test, the camera looking at the origin.
struct Made {
    std::vector<BodyInfo> bodies;
    std::vector<double> gms;
    State state;
    OrbitCamera camera;
    ViewSettings view;

    Made() {
        camera.focus = Vec3::Zero();
        camera.distance = 1.0e8;
        view.focus_body = stf::view::barycenter;
        view.fabric.form = FabricForm::shells;
    }
    void add(double body_gm, double radius, const Vec3& position) {
        bodies.push_back({.key = "body" + std::to_string(bodies.size()),
                          .name = "Body " + std::to_string(bodies.size()),
                          .gm = body_gm,
                          .radius = radius});
        gms.push_back(body_gm);
        state.add(position, Vec3::Zero());
    }
    [[nodiscard]] ShellPlan plan() const { return stf::view::plan_shells(view, bodies, gms, state, camera, height); }
    [[nodiscard]] double pixel() const { return camera.metres_per_pixel(camera.distance, height); }
};

// Sun 0, Earth 1, Moon 2; the camera on the Earth.
struct EarthView {
    Scenario scenario = *stf::make_scenario("sun-earth-moon");
    OrbitCamera camera;
    ViewSettings view;

    explicit EarthView(double distance = 2.0e9) {
        camera.focus = scenario.state.position[1];
        camera.distance = distance;
        view.focus_body = 1;
        view.fabric.form = FabricForm::shells;
    }
    [[nodiscard]] ShellPlan plan() const {
        return stf::view::plan_shells(view, scenario.bodies, scenario.gm, scenario.state, camera, height);
    }
    [[nodiscard]] Vec3 at(std::size_t body) const { return scenario.state.position[body]; }
};

// The corners of one shell of a region.
std::vector<Vec3> corners_of(const ShellPlan::Region& region, std::size_t level) {
    const auto& surface = region.surfaces.surfaces[level];
    return {region.surfaces.positions.begin() + surface.first_vertex,
            region.surfaces.positions.begin() + surface.first_vertex + surface.vertex_count};
}

} // namespace

TEST_CASE("the shells of a lone body are spheres at round amounts of clock slowing", "[view][shells]") {
    Made made;
    made.add(gm::earth, 6.371e6, Vec3::Zero());
    const ShellPlan plan = made.plan();

    // In a ball as large as the camera is far.
    CHECK(plan.legend.shown);
    CHECK(plan.legend.radius == 1.0e8);
    REQUIRE(plan.regions.size() == 1);
    CHECK(plan.regions[0].body == -1);
    CHECK(plan.regions[0].radius == 1.0e8);
    CHECK(plan.regions[0].grid.center == Vec3::Zero());

    // From what is found at the edge of the ball's core to what is found half a radius above
    // the body: here 5.5e-11 to 4.6e-10, and the round values between them.
    const double w = gm::earth / c2;
    CHECK(plan.levels == std::vector<double>{7.0e-11, 1.0e-10, 1.5e-10, 2.0e-10, 3.0e-10});
    for (const double level : plan.levels) {
        CHECK(level > w / (0.8 * 1.0e8));
        CHECK(level < w / (1.5 * 6.371e6));
    }

    // Each a sphere around the body, of the radius at which clocks are that slow.
    for (std::size_t level = 0; level < plan.levels.size(); ++level) {
        CAPTURE(level);
        const std::vector<Vec3> corners = corners_of(plan.regions[0], level);
        REQUIRE(corners.size() > 500);
        const double radius = w / plan.levels[level];
        for (const Vec3& corner : corners) {
            REQUIRE_THAT(corner.norm(), WithinRel(radius, 1e-12));
        }
    }
    // The field the plan names is the one they are surfaces of.
    const stf::SlowingField field = plan.field();
    CHECK_THAT(field.at(Vec3(3.0e7, 0.0, 4.0e7)), WithinRel(w / 5.0e7, 1e-14));
    CHECK(plan.trend.value == 0.0);
    CHECK(plan.trend.gradient == Vec3::Zero());
    CHECK(plan.legend.local_to == -1);
}

TEST_CASE("the legend names each shell's slowing and its colour, the outermost first", "[view][shells]") {
    Made made;
    made.add(gm::earth, 6.371e6, Vec3::Zero());
    made.view.fabric.shell_cut = true;
    const ShellPlan plan = made.plan();

    REQUIRE(plan.legend.shells.size() == plan.levels.size());
    REQUIRE(plan.regions[0].parts.size() == plan.levels.size());
    std::uint32_t corners = 0;
    for (std::size_t level = 0; level < plan.levels.size(); ++level) {
        CHECK(plan.legend.shells[level].slowing == plan.levels[level]);
        CHECK(plan.legend.shells[level].color == stf::view::shell_color(level, plan.levels.size()));
        // And the corners of each shell are told to the renderer in that colour.
        const stf::gfx::ShellPart& part = plan.regions[0].parts[level];
        CHECK(part.color == stf::view::shell_color(level, plan.levels.size()));
        CHECK(part.first_vertex == plan.regions[0].surfaces.surfaces[level].first_vertex);
        CHECK(part.vertex_count == plan.regions[0].surfaces.surfaces[level].vertex_count);
        corners += part.vertex_count;
    }
    CHECK(corners == plan.regions[0].surfaces.positions.size());
    CHECK(plan.legend.cut);
    CHECK(plan.legend.normal == Vec3::UnitZ());
}

TEST_CASE("shell colours run from blue where clocks run least slow to a warm white", "[view][shells]") {
    using stf::view::shell_color;
    const std::array<float, 3> outermost = shell_color(0, 7);
    const std::array<float, 3> innermost = shell_color(6, 7);
    CHECK(outermost == std::array<float, 3>{0.30F, 0.52F, 1.00F});
    CHECK(innermost == std::array<float, 3>{1.00F, 0.86F, 0.58F});
    CHECK(shell_color(3, 7) == std::array<float, 3>{0.42F, 0.92F, 0.80F}); // the middle one
    // Evenly between: red rises all the way.
    for (std::size_t i = 1; i < 7; ++i) {
        CHECK(shell_color(i, 7)[0] > shell_color(i - 1, 7)[0]);
        CHECK(shell_color(i, 7)[2] < shell_color(i - 1, 7)[2]);
    }
    CHECK_THAT(double{shell_color(1, 5)[0]}, WithinAbs(0.36, 1e-6));
    CHECK_THAT(double{shell_color(3, 5)[1]}, WithinAbs(0.89, 1e-6));
    // The ends whatever the number; one shell alone has the middle colour.
    CHECK(shell_color(0, 2) == outermost);
    CHECK(shell_color(1, 2) == innermost);
    CHECK(shell_color(0, 1) == shell_color(3, 7));
    CHECK(shell_color(0, 0) == shell_color(3, 7));
    CHECK(shell_color(9, 4) == shell_color(3, 4)); // past the last: the last
}

TEST_CASE("the size of the shells' ball, their number and how finely they are looked for can be chosen",
          "[view][shells]") {
    Made made;
    made.add(gm::earth, 6.371e6, Vec3::Zero());

    SECTION("the ball: a multiple of the camera's distance") {
        made.view.fabric.shell_extent = 2.5;
        const ShellPlan plan = made.plan();
        CHECK(plan.regions[0].radius == 2.5e8);
        CHECK(plan.legend.radius == 2.5e8);
        CHECK(plan.patches[0].radius == 2.5e8);
        // Shells further out come in with it.
        CHECK(plan.levels.front() < 5.0e-11);
        made.camera.distance = 4.0e8;
        CHECK(made.plan().regions[0].radius == 1.0e9);
        made.view.fabric.shell_extent = 0.001; // not less than a tenth
        CHECK(made.plan().regions[0].radius == 4.0e7);
        made.view.fabric.shell_extent = 1000.0; // nor more than ten
        CHECK(made.plan().regions[0].radius == 4.0e9);
    }
    SECTION("how many shells at most") {
        made.view.fabric.shell_count = 3;
        CHECK(made.plan().levels == std::vector<double>{1.0e-10, 2.0e-10}); // 1, 2, 5: five would be too many
        made.view.fabric.shell_count = 2;
        CHECK(made.plan().levels == std::vector<double>{1.0e-10, 2.0e-10});
        made.view.fabric.shell_count = 1;
        CHECK(made.plan().levels == std::vector<double>{1.0e-10});
        made.view.fabric.shell_count = 0; // at least one
        CHECK(made.plan().levels == std::vector<double>{1.0e-10});
        made.view.fabric.shell_count = 500; // at most twelve
        made.camera.distance = 1.0e10;
        CHECK(made.plan().levels.size() <= 12);
        CHECK(made.plan().levels.size() >= 6);
        // Twelve where there are that many round values: from 3 200 km... the ball of a view
        // from 400 000 km holds nine of the densest kind, which seven would not allow.
        made.camera.distance = 4.0e8;
        made.view.fabric.shell_count = 12;
        const std::vector<double> twelve = made.plan().levels;
        CHECK(twelve.size() > 7);
        CHECK(twelve.size() <= 12);
        made.view.fabric.shell_count = 500;
        CHECK(made.plan().levels == twelve);
        made.view.fabric.shell_count = 7;
        CHECK(made.plan().levels.size() <= 7);
    }
    SECTION("the grid: finer with more detail, its cells as long as they are wide") {
        const double pixel = made.pixel();
        std::size_t before = 0;
        for (const auto& [detail, parallels] : {std::pair{0, 16U}, std::pair{1, 24U}, std::pair{2, 40U}}) {
            CAPTURE(detail);
            made.view.fabric.detail = detail;
            const ShellPlan plan = made.plan();
            const stf::ShellGrid& grid = plan.regions[0].grid;
            CHECK(grid.parallels == parallels);
            CHECK(grid.meridians == 2 * parallels);
            CHECK(grid.to_center);
            CHECK(grid.axis == Vec3::UnitZ());
            // From sphere to sphere as far as from parallel to parallel.
            const double step = std::numbers::pi / parallels;
            CHECK_THAT(std::log(grid.radius(1) / grid.radius(0)), WithinRel(step, 1e-9));
            // It reaches a cell and a half beyond the ball, and in to half a pixel or less.
            CHECK_THAT(grid.outer_radius, WithinRel(1.0e8 * std::exp(1.5 * step), 1e-12));
            CHECK(grid.inner_radius <= 0.5 * pixel);
            CHECK(grid.inner_radius > 0.5 * pixel * std::exp(-step));
            // More corners, the same shells.
            CHECK(plan.regions[0].surfaces.positions.size() > before);
            before = plan.regions[0].surfaces.positions.size();
            CHECK(plan.levels.size() == 5);
        }
        made.view.fabric.detail = 7;
        CHECK(made.plan().regions[0].grid.parallels == 40);
        made.view.fabric.detail = -3;
        CHECK(made.plan().regions[0].grid.parallels == 16);
    }
    SECTION("how bright") {
        made.view.fabric.shell_opacity = 0.3;
        CHECK(made.plan().description().opacity == 0.3);
        made.view.fabric.shell_opacity = 4.0;
        CHECK(made.plan().description().opacity == 1.0);
        made.view.fabric.shell_opacity = -1.0;
        CHECK(made.plan().description().opacity == 0.0);
    }
}

TEST_CASE("the innermost shell is outside the body as it is drawn", "[view][shells]") {
    Made made;
    made.add(gm::earth, 6.371e6, Vec3::Zero());
    const double w = gm::earth / c2;

    // Drawn twice its size: nothing within three radii.
    made.view.body_scale = 2.0;
    ShellPlan plan = made.plan();
    CHECK(plan.levels.back() < w / (3.0 * 6.371e6));
    CHECK(plan.levels.back() == 2.0e-10);
    // From far away the body is a marker some pixels in size: nothing within one and a half of those.
    made.view.body_scale = 1.0;
    made.camera.distance = 1.0e10;
    const double marker = made.view.min_body_pixels * made.pixel();
    REQUIRE(marker > 6.371e6);
    plan = made.plan();
    CHECK(plan.levels.back() < w / (1.5 * marker));
    CHECK(plan.levels.back() > 0.4 * w / (1.5 * marker)); // and the round value next below that
    // A heavy body far outside the ball of the view adds its field to all of it, and that is
    // all: what is found just outside its own surface is not in the view, and no shell is
    // asked for that is not either.
    Made beside_a_star;
    beside_a_star.add(gm::earth, 6.371e6, Vec3::Zero());
    beside_a_star.add(1.32712440041e20, 6.957e8, Vec3(1.496e11, 0.0, 0.0));
    plan = beside_a_star.plan();
    REQUIRE(plan.regions.size() == 1); // the star's ball is not in the view either
    REQUIRE(plan.levels.size() >= 2);
    const stf::SlowingField field = plan.field();
    double most = 0.0;
    for (const Vec3& direction :
         {Vec3(1.0, 0.0, 0.0), Vec3(-1.0, 0.0, 0.0), Vec3(0.0, 1.0, 0.0), Vec3(0.0, 0.0, 1.0)}) {
        most = std::max(most, field.at(1.5 * 6.371e6 * direction));
    }
    CHECK(plan.levels.back() <= most); // 1.03e-8: the star's 9.9e-9 and the Earth's own
    CHECK(plan.levels.back() < 1.1e-8);
    CHECK(plan.levels.front() > 9.8e-9);
    // A body that has no size is given that of a pixel.
    Made point;
    point.add(gm::earth, 0.0, Vec3::Zero());
    plan = point.plan();
    REQUIRE(plan.radii.size() == 1);
    CHECK(plan.radii[0] == point.pixel());
    CHECK_FALSE(plan.levels.empty());
}

TEST_CASE("a body without mass has no shells and changes none", "[view][shells]") {
    Made made;
    made.add(gm::earth, 6.371e6, Vec3::Zero());
    const ShellPlan alone = made.plan();
    made.add(0.0, 2.0, Vec3(3.0e7, 1.0e7, 0.0)); // a spacecraft
    const ShellPlan with = made.plan();

    CHECK(with.gm == std::vector<double>{gm::earth});
    CHECK(with.bodies == std::vector<std::size_t>{0});
    CHECK(with.positions.size() == 1);
    CHECK(with.levels == alone.levels);
    REQUIRE(with.regions.size() == 1); // no finer grid around it either
    CHECK(with.regions[0].surfaces.positions == alone.regions[0].surfaces.positions);

    SECTION("nothing with mass: no shells, and nothing goes wrong") {
        Made empty;
        empty.add(0.0, 2.0, Vec3(3.0e7, 1.0e7, 0.0));
        const ShellPlan plan = empty.plan();
        CHECK(plan.levels.empty());
        CHECK(plan.gm.empty());
        REQUIRE(plan.regions.size() == 1);
        CHECK(plan.regions[0].surfaces.positions.empty());
        CHECK(plan.legend.shells.empty());
        CHECK(plan.legend.shown);
        const Made nothing;
        CHECK(nothing.plan().levels.empty());
    }
}

TEST_CASE("falling with the body followed, the others' field loses its value and its slope there", "[view][shells]") {
    EarthView earth;
    REQUIRE(earth.view.fabric.frame == FieldFrame::local);
    const ShellPlan plan = earth.plan();

    // What the Sun and the Moon do at the Earth.
    double value = 0.0;
    Vec3 slope = Vec3::Zero();
    for (const std::size_t other : {std::size_t{0}, std::size_t{2}}) {
        const Vec3 offset = earth.at(1) - earth.at(other);
        value += earth.scenario.gm[other] / (c2 * offset.norm());
        slope -= earth.scenario.gm[other] * offset / (c2 * std::pow(offset.norm(), 3));
    }
    CHECK(plan.legend.local_to == 1);
    CHECK(plan.trend.about == earth.at(1));
    CHECK_THAT(plan.trend.value, WithinRel(value, 1e-13));
    CHECK((plan.trend.gradient - slope).norm() < 1e-13 * slope.norm());
    CHECK(plan.trend.value > 9.0e-9); // the Sun's 1e-8, nearly all of it

    // Left of them near the Earth: their tide, far less than the Earth's own part.
    const stf::SlowingField field = plan.field();
    const Vec3 near = earth.at(1) + Vec3(0.0, 0.0, 5.0e7);
    const double own = earth.scenario.gm[1] / (c2 * 5.0e7);
    CHECK_THAT(field.at(near), WithinRel(own, 1e-3));
    // So the Earth's shells are round, though the Sun's field slopes across them.
    REQUIRE(plan.levels.size() >= 4);
    const std::size_t inner = plan.levels.size() - 1;
    for (const Vec3& corner : corners_of(plan.regions[0], inner)) {
        REQUIRE_THAT((corner - earth.at(1)).norm(), WithinRel(earth.scenario.gm[1] / (c2 * plan.levels[inner]), 1e-4));
    }
    // Every corner is where the plan's field has the shell's value.
    for (std::size_t level = 0; level < plan.levels.size(); ++level) {
        for (const ShellPlan::Region& region : plan.regions) {
            for (const Vec3& corner : corners_of(region, level)) {
                REQUIRE_THAT(field.at(corner), WithinRel(plan.levels[level], 1e-9));
            }
        }
    }

    SECTION("the whole field: nothing taken off, and near the Earth the Sun's part is by far the largest") {
        earth.view.fabric.frame = FieldFrame::barycentric;
        const ShellPlan whole = earth.plan();
        CHECK(whole.legend.local_to == -1);
        CHECK(whole.trend.value == 0.0);
        CHECK(whole.trend.gradient == Vec3::Zero());
        CHECK_THAT(whole.field().at(near), WithinRel(value + own, 1e-3));
        REQUIRE_FALSE(whole.levels.empty());
        CHECK(whole.levels.front() > 9.0e-9);
    }
    SECTION("following no body there is none to fall with") {
        earth.view.focus_body = stf::view::barycenter;
        const ShellPlan whole = earth.plan();
        CHECK(whole.legend.local_to == -1);
        CHECK(whole.trend.value == 0.0);
        earth.view.focus_body = 17; // nor with one that is not there
        CHECK(earth.plan().legend.local_to == -1);
    }
}

TEST_CASE("around a body away from the centre the shells are looked for again, more finely", "[view][shells]") {
    EarthView earth;
    const ShellPlan plan = earth.plan();
    const double moon_away = (earth.at(2) - earth.at(1)).norm();

    // The whole view, and the Moon: the Earth is at the centre, where the grid is finest
    // anyway, and the Sun is 75 times further away than the ball reaches.
    REQUIRE(plan.regions.size() == 2);
    CHECK(plan.regions[0].body == -1);
    CHECK(plan.regions[0].grid.center == earth.camera.focus);
    const ShellPlan::Region& moon = plan.regions[1];
    CHECK(moon.body == 2);
    CHECK(moon.grid.center == earth.at(2));
    // Three tenths of the way to the nearest place that is already fine: the Earth.
    CHECK_THAT(moon.radius, WithinRel(0.3 * moon_away, 1e-12));
    CHECK(moon.grid.outer_radius > moon.radius);
    CHECK(moon.grid.parallels == plan.regions[0].grid.parallels);
    CHECK(moon.grid.axis == plan.regions[0].grid.axis);
    // Its cells are far smaller there than the whole view's: those are an eighth of the
    // Moon's distance in size.
    const double coarse = moon_away * std::numbers::pi / plan.regions[0].grid.parallels;
    const double pixel = earth.camera.metres_per_pixel(earth.camera.distance, height);
    CHECK(moon.grid.inner_radius <= std::max(0.25 * earth.scenario.bodies[2].radius, 0.5 * pixel));
    CHECK(moon.grid.inner_radius < 0.05 * coarse);
    CHECK(moon.radius * std::numbers::pi / moon.grid.parallels < 0.31 * coarse); // and at its edge three times smaller

    // One patch for the renderer of each, in that order, made of the region's own lists.
    REQUIRE(plan.patches.size() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(plan.patches[i].center == plan.regions[i].grid.center);
        CHECK(plan.patches[i].radius == plan.regions[i].radius);
        CHECK(plan.patches[i].positions.data() == plan.regions[i].surfaces.positions.data());
        CHECK(plan.patches[i].positions.size() == plan.regions[i].surfaces.positions.size());
        CHECK(plan.patches[i].normals.data() == plan.regions[i].surfaces.normals.data());
        CHECK(plan.patches[i].triangles.data() == plan.regions[i].surfaces.triangles.data());
        CHECK(plan.patches[i].triangles.size() == plan.regions[i].surfaces.triangles.size());
        CHECK(plan.patches[i].parts.data() == plan.regions[i].parts.data());
        CHECK(plan.patches[i].parts.size() == plan.regions[i].parts.size());
    }
    const stf::gfx::ShellDescription description = plan.description();
    CHECK(description.patches.data() == plan.patches.data());
    CHECK(description.patches.size() == 2);
    // A plan that is moved takes its lists along: what it says still refers to them.
    ShellPlan first = earth.plan();
    const Vec3* const corners = first.regions[1].surfaces.positions.data();
    const ShellPlan moved = std::move(first);
    CHECK(moved.description().patches[1].positions.data() == corners);
    CHECK(moved.field().sources.gm.data() == moved.gm.data());

    SECTION("from too far away for it to show, not") {
        earth.camera.distance = 3.0e10; // the Moon's ball would be a few pixels across
        const ShellPlan far = earth.plan();
        CHECK(far.regions.size() == 1);
        CHECK(far.patches.size() == 1);
    }
    SECTION("nor for a ball that does not reach into the view") {
        earth.camera.distance = 2.0e8; // the Moon is outside, and its ball too
        CHECK(earth.plan().regions.size() == 1);
        earth.camera.distance = 3.0e8; // outside, but its ball reaches in
        const ShellPlan reaching = earth.plan();
        REQUIRE(reaching.regions.size() == 2);
        CHECK(reaching.regions[1].body == 2);
        CHECK_THAT(reaching.regions[1].radius, WithinRel(0.3 * moon_away, 1e-12));
    }
    SECTION("looking at the Moon, it is the Earth that gets a grid of its own") {
        earth.camera.focus = earth.at(2);
        earth.view.focus_body = 2;
        const ShellPlan from_moon = earth.plan();
        REQUIRE(from_moon.regions.size() == 2);
        CHECK(from_moon.regions[1].body == 1);
        CHECK(from_moon.regions[1].grid.center == earth.at(1));
        // Nothing heavier is nearer than the centre of the view.
        CHECK_THAT(from_moon.regions[1].radius, WithinRel(0.3 * moon_away, 1e-12));
    }
}

TEST_CASE("in a real system every corner of every shell is on its shell, and on its own side of its body",
          "[view][shells]") {
    // Seen whole, a planet is a dot, and the cells at the centre of the grid around it are
    // half a pixel long: far larger than the shells that close around the planet alone, of
    // the values that near the Sun are large enough to see. Those are found all the same,
    // and as what they are: spheres some thousandths of a pixel across.
    const auto [key, focus, distance] =
        GENERATE(std::tuple<std::string_view, std::size_t, double>{"solar-system", 0, 1.2e13},
                 std::tuple<std::string_view, std::size_t, double>{"sun-earth-moon", 0, 4.0e11},
                 std::tuple<std::string_view, std::size_t, double>{"sun-earth-moon", 1, 2.0e9});
    CAPTURE(key, focus, distance);
    const Scenario scenario = *stf::make_scenario(key);
    OrbitCamera camera;
    camera.focus = scenario.state.position[focus];
    camera.distance = distance;
    ViewSettings view;
    view.focus_body = static_cast<int>(focus);
    view.fabric.form = FabricForm::shells;
    const ShellPlan plan = stf::view::plan_shells(view, scenario.bodies, scenario.gm, scenario.state, camera, height);
    REQUIRE(plan.levels.size() >= 2);
    const stf::SlowingField field = plan.field();

    std::size_t corners = 0;
    std::size_t small_ones = 0;
    double furthest_off = 0.0;
    for (const ShellPlan::Region& region : plan.regions) {
        CAPTURE(region.body);
        const stf::LevelSurfaces& found = region.surfaces;
        for (const stf::LevelSurfaces::Surface& surface : found.surfaces) {
            CAPTURE(surface.level);
            double furthest = 0.0;
            for (std::uint32_t v = surface.first_vertex; v < surface.first_vertex + surface.vertex_count; ++v) {
                const double off = std::abs(field.at(found.positions[v]) / surface.level - 1.0);
                furthest_off = std::max(furthest_off, off);
                if (off > 1.0e-9) { // (1.2e-11 at most: what the rounding of a place 30 au from the origin comes to)
                    CAPTURE(v, off, found.positions[v].x(), found.positions[v].y(), found.positions[v].z());
                    FAIL("a corner that is not on its shell");
                }
                furthest = std::max(furthest, (found.positions[v] - region.grid.center).norm());
                ++corners;
            }
            // A shell all of which is within the cells at the centre of a body's grid is a
            // sphere around that body: every triangle of it faces away from the body.
            if (region.body < 0 || surface.vertex_count == 0 || furthest >= region.grid.inner_radius) {
                continue;
            }
            ++small_ones;
            std::size_t facing_inwards = 0;
            for (std::uint32_t t = surface.first_index; t < surface.first_index + surface.index_count; t += 3) {
                const Vec3& a = found.positions[found.triangles[t]];
                const Vec3& b = found.positions[found.triangles[t + 1]];
                const Vec3& c = found.positions[found.triangles[t + 2]];
                const Vec3 middle = (a + b + c) / 3.0;
                facing_inwards += (b - a).cross(c - a).dot(middle - region.grid.center) > 0.0 ? 0 : 1;
            }
            CHECK(facing_inwards == 0);
            // closed: twice as many triangles as corners, less four
            CHECK(surface.index_count >= 3 * surface.vertex_count);
        }
    }
    CAPTURE(corners, small_ones, furthest_off);
    CHECK(corners > 10000);
    if (key == "solar-system") {
        CHECK(small_ones >= 8); // around the giant planets, of several values each
    }
}

TEST_CASE("of more bodies than a renderer takes balls for, the largest balls are kept", "[view][shells]") {
    // A heavy body in the middle and twenty light ones around it, each lighter and further
    // out than the one before: the ball of each reaches three tenths of the way to the one
    // before it (the first: to the middle).
    Made made;
    made.camera.distance = 1.0e9;
    made.add(gm::earth, 6.371e6, Vec3::Zero());
    std::vector<double> balls;
    for (int k = 0; k < 20; ++k) {
        const double away = (0.2 + 0.03 * k) * 1.0e9;
        const double angle = 0.1 * std::numbers::pi * k;
        const Vec3 position(away * std::cos(angle), away * std::sin(angle), 0.0);
        const Vec3 before = made.state.position[made.state.size() - 1];
        balls.push_back(0.3 * (k == 0 ? away : (position - before).norm()));
        made.add(gm::earth * 1.0e-3 / (1.0 + k), 1.0e5, position);
    }
    const ShellPlan plan = made.plan();
    REQUIRE(plan.regions.size() == stf::gfx::max_shell_patches);
    REQUIRE(plan.patches.size() == stf::gfx::max_shell_patches);

    // Which fifteen: the largest, told in the order of the bodies.
    std::vector<double> sorted = balls;
    std::ranges::sort(sorted, std::greater{});
    const double least = sorted[14];
    REQUIRE(sorted[15] < least); // no two alike at the cut
    std::vector<int> expected;
    for (int k = 0; k < 20; ++k) {
        if (balls[static_cast<std::size_t>(k)] >= least) {
            expected.push_back(k + 1);
        }
    }
    REQUIRE(expected.size() == 15);
    CHECK(plan.regions[0].body == -1);
    for (std::size_t i = 0; i < 15; ++i) {
        CAPTURE(i);
        CHECK(plan.regions[i + 1].body == expected[i]);
        CHECK_THAT(plan.regions[i + 1].radius, WithinRel(balls[static_cast<std::size_t>(expected[i] - 1)], 1e-12));
    }

    // The regions are looked through side by side, each on a thread of its own. What is
    // found in each is what looking through it alone finds, to the last bit and in the same
    // order: sixteen at once is the most there can be.
    REQUIRE(plan.levels.size() >= 2);
    const stf::SlowingField field = plan.field();
    std::size_t corners = 0;
    for (const ShellPlan::Region& region : plan.regions) {
        CAPTURE(region.body);
        const stf::LevelSurfaces alone = stf::level_surfaces(field, region.grid, plan.levels);
        const stf::LevelSurfaces& found = region.surfaces;
        REQUIRE(found.positions.size() == alone.positions.size());
        REQUIRE(found.surfaces.size() == alone.surfaces.size());
        CHECK(std::ranges::equal(found.positions, alone.positions));
        CHECK(std::ranges::equal(found.normals, alone.normals));
        CHECK(std::ranges::equal(found.triangles, alone.triangles));
        for (std::size_t level = 0; level < alone.surfaces.size(); ++level) {
            CHECK(found.surfaces[level].level == plan.levels[level]);
            CHECK(found.surfaces[level].first_vertex == alone.surfaces[level].first_vertex);
            CHECK(found.surfaces[level].vertex_count == alone.surfaces[level].vertex_count);
            CHECK(found.surfaces[level].first_index == alone.surfaces[level].first_index);
            CHECK(found.surfaces[level].index_count == alone.surfaces[level].index_count);
        }
        corners += found.positions.size();
    }
    CHECK(corners > 10000); // there was something to find
    // And the same again when it is done again.
    const ShellPlan again = made.plan();
    REQUIRE(again.regions.size() == plan.regions.size());
    for (std::size_t r = 0; r < plan.regions.size(); ++r) {
        CHECK(std::ranges::equal(again.regions[r].surfaces.positions, plan.regions[r].surfaces.positions));
        CHECK(std::ranges::equal(again.regions[r].surfaces.triangles, plan.regions[r].surfaces.triangles));
    }
}

TEST_CASE("the shells' plane is the sheet's", "[view][shells]") {
    EarthView earth;

    // The ecliptic through what the camera looks at.
    earth.camera.focus = earth.at(1) + Vec3(1.0e7, -2.0e7, 3.0e7);
    ShellPlan plan = earth.plan();
    stf::gfx::ShellDescription description = plan.description();
    CHECK(description.plane_normal == Vec3::UnitZ());
    CHECK(description.plane_origin == earth.camera.focus);
    CHECK_FALSE(description.cut);
    CHECK(description.plane_line == 1.0);
    CHECK(plan.regions[0].grid.axis == Vec3::UnitZ());

    // Through the Earth, square to the line to the Moon: the poles of the grid are on that
    // line, and the plane goes through the Earth however the view is panned.
    earth.view.fabric.plane = stf::view::SheetPlane::across_two_bodies;
    earth.view.fabric.plane_body_a = 1;
    earth.view.fabric.plane_body_b = 2;
    earth.view.fabric.shell_cut = true;
    plan = earth.plan();
    description = plan.description();
    const Vec3 to_moon = (earth.at(2) - earth.at(1)).normalized();
    CHECK((description.plane_normal - to_moon).norm() < 1e-12);
    CHECK(std::abs((description.plane_origin - earth.at(1)).dot(to_moon)) < 1e-3);
    // The point of the plane under what the camera looks at.
    CHECK((description.plane_origin - earth.camera.focus).cross(to_moon).norm() < 1e-3);
    CHECK_THAT((description.plane_origin - earth.camera.focus).norm(),
               WithinRel(std::abs(Vec3(1.0e7, -2.0e7, 3.0e7).dot(to_moon)), 1e-6));
    CHECK(description.cut);
    CHECK(plan.legend.cut);
    CHECK((plan.legend.normal - to_moon).norm() < 1e-12);
    CHECK((plan.regions[0].grid.axis - to_moon).norm() < 1e-12);
    REQUIRE(plan.regions.size() == 2);
    CHECK((plan.regions[1].grid.axis - to_moon).norm() < 1e-12);
}

TEST_CASE("every scenario has shells, from every body and from the barycentre", "[view][shells]") {
    int others = 0;
    int others_without_shells = 0;
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        const Scenario scenario = *stf::make_scenario(info.key);
        // A mission: from the bodies it is about. Its others are the solar system's, which
        // that scenario has from every body.
        const bool mission = scenario.framed > 0 && std::ranges::any_of(scenario.bodies, [](const stf::BodyInfo& body) {
                                 return body.kind == stf::BodyKind::spacecraft;
                             });
        const int bodies = static_cast<int>(mission ? scenario.framed : scenario.state.size());
        for (int focus = -1; focus < bodies; ++focus) {
            // Each field in the view a scenario is first shown in (of some, the close pair
            // without its far companion) and in the one that shows every body.
            constexpr std::array<std::pair<FieldFrame, bool>, 4> views = {{{FieldFrame::local, false},
                                                                           {FieldFrame::local, true},
                                                                           {FieldFrame::barycentric, false},
                                                                           {FieldFrame::barycentric, true}}};
            for (const auto& [frame, every_body] : views) {
                CAPTURE(std::string(info.key), focus, frame == FieldFrame::local, every_body);
                ViewSettings view = stf::view::default_settings(scenario);
                view.focus_body = focus;
                view.fabric.form = FabricForm::shells;
                view.fabric.frame = frame;
                const OrbitCamera camera =
                    stf::view::frame_bodies(scenario.state, view, every_body ? 0 : scenario.framed);
                const ShellPlan plan =
                    stf::view::plan_shells(view, scenario.bodies, scenario.gm, scenario.state, camera, height);

                REQUIRE(plan.legend.shown);
                REQUIRE(plan.regions.size() >= 1);
                REQUIRE(plan.regions.size() <= stf::gfx::max_shell_patches);
                REQUIRE(plan.patches.size() == plan.regions.size());
                REQUIRE(plan.levels.size() <= 7);
                REQUIRE(std::ranges::is_sorted(plan.levels));
                std::size_t corners = 0;
                for (const ShellPlan::Region& region : plan.regions) {
                    REQUIRE(region.surfaces.surfaces.size() == plan.levels.size());
                    REQUIRE(region.surfaces.triangles.size() % 3 == 0);
                    REQUIRE(region.surfaces.normals.size() == region.surfaces.positions.size());
                    for (const Vec3& corner : region.surfaces.positions) {
                        REQUIRE(corner.allFinite());
                    }
                    corners += region.surfaces.positions.size();
                }
                // Something is there to see: of the whole field always, and in the view a
                // scenario is first shown in, falling with the body it is first looked at
                // from. Falling with a body describes that body's neighbourhood only: from
                // much further away, what is left of the others' field is more than the
                // body's own wherever it could be seen, no shell closes around it, and none
                // is drawn.
                // (Not where the first view has to take in a spacecraft still days or weeks
                // from the body it will pass: the view is then many times wider than the
                // region the body's own field holds sway over.)
                const bool approaching = std::ranges::any_of(
                    std::span(scenario.bodies).first(scenario.framed),
                    [](const stf::BodyInfo& body) { return body.kind == stf::BodyKind::spacecraft; });
                const bool first_view =
                    !every_body && !approaching && focus == stf::view::default_settings(scenario).focus_body;
                if (frame == FieldFrame::barycentric || focus < 0 || first_view) {
                    CHECK(plan.levels.size() >= 2);
                    CHECK(corners > 1000);
                } else {
                    ++others;
                    others_without_shells += plan.levels.empty() ? 1 : 0;
                }
            }
        }
    }
    // Which happens, and not always.
    CHECK(others > 20);
    CHECK(others_without_shells >= 5);
    CHECK(others_without_shells < others);
}

TEST_CASE("the scene has the shells when they are chosen, and nothing else of the fabric", "[view][shells]") {
    const Simulation simulation(*stf::make_scenario("sun-earth-moon"));
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.focus_body = 1;
    settings.fabric.form = FabricForm::shells;
    OrbitCamera camera;
    camera.focus = simulation.state().position[1];
    camera.distance = 2.0e9;
    SceneFrame frame;
    SceneComposer composer;

    composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
    REQUIRE(frame.shells.enabled);
    CHECK_FALSE(frame.sheet.enabled);
    CHECK_FALSE(frame.lattice.enabled);
    CHECK(composer.shell_legend().shown);
    CHECK_FALSE(composer.legend().shown);
    CHECK_FALSE(composer.lattice_legend().shown);

    // What is in the frame is what was worked out: the plan, as the renderer takes it.
    REQUIRE(composer.shells().has_value());
    const ShellPlan& plan = *composer.shells();
    const ShellPlan expected = stf::view::plan_shells(settings, simulation.bodies(), simulation.scenario().gm,
                                                      simulation.state(), camera, height);
    CHECK(plan.levels == expected.levels);
    REQUIRE(plan.regions.size() == expected.regions.size());
    REQUIRE(plan.regions.size() == 2); // the view around the Earth, and the Moon
    std::size_t corners = 0;
    std::size_t indices = 0;
    for (std::size_t i = 0; i < plan.regions.size(); ++i) {
        CHECK(plan.regions[i].body == expected.regions[i].body);
        CHECK(plan.regions[i].radius == expected.regions[i].radius);
        CHECK(plan.regions[i].surfaces.positions.size() == expected.regions[i].surfaces.positions.size());
        corners += plan.regions[i].surfaces.positions.size();
        indices += plan.regions[i].surfaces.triangles.size();
    }
    CHECK(frame.shells.patch_count == 2);
    CHECK(frame.shells.vertices.size() > 1000);
    CHECK(frame.shells.vertices.size() <= corners);
    CHECK(frame.shells.indices.size() > 3000);
    CHECK(frame.shells.indices.size() <= indices);
    CHECK(frame.shells.indices.size() % 3 == 0);
    CHECK(frame.shells.opacity == 0.5F);
    CHECK_FALSE(frame.shells.cut);
    CHECK(composer.shell_legend().shells.size() == plan.levels.size());
    CHECK(composer.shell_legend().local_to == 1);
    CHECK(composer.shell_legend().radius == 2.0e9);

    // Everything is where it is: the camera looks at the Earth itself, and the first ball
    // is around it.
    CHECK(composer.camera().focus == camera.focus);
    const Vec3 eye = composer.camera().eye();
    REQUIRE(frame.spheres.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 at = simulation.state().position[i] - eye;
        const Vec3 sphere(double{frame.spheres[i].center[0]}, double{frame.spheres[i].center[1]},
                          double{frame.spheres[i].center[2]});
        CHECK((sphere - at).norm() <= 1e-6 * at.norm());
    }
    const Vec3 ball(double{frame.shells.balls[0][0]}, double{frame.shells.balls[0][1]},
                    double{frame.shells.balls[0][2]});
    CHECK((ball - (camera.focus - eye)).norm() <= 1e-6 * camera.distance);
    CHECK_THAT(double{frame.shells.balls[0][3]}, WithinRel(2.0e9, 1e-6));

    SECTION("with another form of the fabric nothing of them is left") {
        settings.fabric.form = GENERATE(FabricForm::sheet, FabricForm::lattice, FabricForm::none);
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK_FALSE(frame.shells.enabled);
        CHECK(frame.shells.indices.empty());
        CHECK_FALSE(composer.shell_legend().shown);
        CHECK(composer.shell_legend().shells.empty());
        CHECK_FALSE(composer.shells().has_value());
        CHECK(frame.sheet.enabled == (settings.fabric.form == FabricForm::sheet));
        CHECK(frame.lattice.enabled == (settings.fabric.form == FabricForm::lattice));
    }
    SECTION("cut open, and as bright as asked") {
        settings.fabric.shell_cut = true;
        settings.fabric.shell_opacity = 0.25;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(frame.shells.cut);
        CHECK(frame.shells.opacity == 0.25F);
        CHECK(composer.shell_legend().cut);
    }
}

TEST_CASE("shells are kept from one picture to the next while nothing they depend on changes", "[view][shells]") {
    Simulation simulation(*stf::make_scenario("sun-earth-moon"));
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.focus_body = 1;
    settings.fabric.form = FabricForm::shells;
    OrbitCamera camera;
    camera.focus = simulation.state().position[1];
    camera.distance = 2.0e9;
    SceneFrame frame;
    SceneComposer composer;
    CHECK(composer.shells_worked_out() == 0);
    composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
    REQUIRE(composer.shells_worked_out() == 1);
    const std::vector<double> levels = composer.shells()->levels;
    const std::size_t corners = composer.shells()->regions[0].surfaces.positions.size();
    const stf::gfx::ShellVertex first = frame.shells.vertices.front();

    SECTION("the same picture again") {
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 1);
        CHECK(frame.shells.enabled);
        CHECK(frame.shells.vertices.front().position == first.position);
    }
    SECTION("looked at from another side: the same shells, seen from the new place") {
        camera.yaw += 1.0;
        camera.pitch = 0.3;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 1);
        REQUIRE(frame.shells.enabled);
        CHECK(frame.shells.vertices.front().position != first.position);
        CHECK(frame.shells.vertices.front().normal == first.normal);
    }
    SECTION("other settings of the view, which they do not depend on") {
        settings.show_trails = !settings.show_trails;
        settings.fabric.lattice_strength = 2.0; // of the fabric, but not theirs: worked out again all the same
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        settings.show_trails = !settings.show_trails;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }

    // What they do depend on: each alone makes them be worked out again.
    SECTION("the camera nearer") {
        camera.distance = 1.0e9;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        CHECK(composer.shell_legend().radius == 1.0e9);
    }
    SECTION("the camera looking elsewhere") {
        camera.focus += Vec3(1.0e8, 0.0, 0.0);
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("a picture of another height") {
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height / 2, frame);
        CHECK(composer.shells_worked_out() == 2);
        // A picture as wide, of the same height, is the same.
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width / 2, height / 2, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("fewer shells") {
        settings.fabric.shell_count = 2;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        CHECK(composer.shells()->levels.size() <= 2);
        CHECK(composer.shells()->levels != levels);
    }
    SECTION("finer") {
        settings.fabric.detail = 2;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        CHECK(composer.shells()->regions[0].surfaces.positions.size() > corners);
    }
    SECTION("the whole field") {
        settings.fabric.frame = FieldFrame::barycentric;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        CHECK(composer.shell_legend().local_to == -1);
    }
    SECTION("another body followed") {
        settings.focus_body = 2;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        CHECK(composer.shell_legend().local_to == 2);
    }
    SECTION("bodies drawn larger") {
        settings.body_scale = 20.0;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("markers of another size") {
        settings.min_body_pixels *= 2.0;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("the bodies somewhere else") {
        simulation.step();
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("a body of another mass") {
        Scenario heavier = simulation.scenario();
        stf::set_gm(heavier, 2, 2.0 * heavier.gm[2]);
        const Simulation other(heavier);
        composer.compose(other, other.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("a body of another size") {
        Scenario larger = simulation.scenario();
        larger.bodies[1].radius *= 2.0;
        const Simulation other(larger);
        composer.compose(other, other.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
    }
    SECTION("gone and back") {
        settings.fabric.form = FabricForm::sheet;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 1);
        settings.fabric.form = FabricForm::shells;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(composer.shells_worked_out() == 2);
        CHECK(composer.shells()->levels == levels);
    }
}
