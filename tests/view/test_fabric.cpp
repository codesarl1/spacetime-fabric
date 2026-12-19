// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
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
using stf::Scenario;
using stf::Simulation;
using stf::Vec3;
using stf::gfx::OrbitCamera;
using stf::gfx::SceneFrame;
using stf::view::FabricSettings;
using stf::view::SceneComposer;
using stf::view::SheetPlan;
using stf::view::SheetPlane;
using stf::view::ViewSettings;

namespace {

constexpr std::uint32_t width = 1280;
constexpr std::uint32_t height = 720;

Vec3 as_vec3(const std::array<float, 3>& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

// The Sun, the Earth and the Moon, seen from 2 million km with the Earth in the middle.
struct EarthView {
    Scenario scenario = *stf::make_scenario("sun-earth-moon");
    OrbitCamera camera;

    EarthView() {
        camera.focus = scenario.state.position[1];
        camera.distance = 2.0e9;
    }
    /// The sheet for this view, with the camera following the Earth (or `follow`).
    [[nodiscard]] SheetPlan plan(const FabricSettings& settings, int follow = 1) const {
        ViewSettings view;
        view.focus_body = follow;
        view.fabric = settings;
        return stf::view::plan_sheet(view, scenario.bodies, scenario.gm, scenario.state, camera, height);
    }
};

// Clock slowing at a point from stf.spacetime: an implementation independent of the sheet's.
double reference_slowing(const Scenario& scenario, const std::vector<stf::gfx::SheetSource>& sources,
                         const Vec3& point) {
    stf::Vec3Array positions(sources.size());
    std::vector<double> radii;
    for (std::size_t i = 0; i < sources.size(); ++i) {
        positions.set(i, sources[i].position);
        radii.push_back(sources[i].radius);
    }
    stf::Vec3Array points(1);
    points.set(0, point);
    std::array<double, 1> potential{};
    stf::evaluate_potential({.gm = scenario.gm, .position = positions.view(), .velocity = {}, .radius = radii},
                            points.view(), potential);
    return potential[0] / stf::constants::c2;
}

} // namespace

TEST_CASE("the sheet lies in the ecliptic through the camera's focus by default", "[view][fabric]") {
    const EarthView view;
    const SheetPlan plan = view.plan({});
    CHECK(plan.layout.normal == Vec3::UnitZ());
    CHECK(plan.layout.axis_u == Vec3::UnitX());
    CHECK(plan.layout.axis_v == Vec3::UnitY());
    CHECK(plan.layout.origin == view.camera.focus);
    CHECK(plan.legend.normal == Vec3::UnitZ());
    CHECK(plan.legend.shown);
}

TEST_CASE("the sheet can be laid through two bodies", "[view][fabric]") {
    EarthView view;
    FabricSettings settings;
    settings.plane = SheetPlane::two_bodies;
    settings.plane_body_a = 1; // the Earth
    settings.plane_body_b = 2; // the Moon
    const Vec3 earth = view.scenario.state.position[1];
    const Vec3 moon = view.scenario.state.position[2];

    SECTION("it contains both, and is as close to the ecliptic as that allows") {
        view.camera.focus = earth + Vec3(1.0e8, -2.0e8, 5.0e7); // looking somewhere else
        const SheetPlan plan = view.plan(settings);
        const Vec3 normal = plan.layout.normal;
        CHECK_THAT(normal.norm(), WithinAbs(1.0, 1e-12));
        CHECK(std::abs((earth - plan.layout.origin).dot(normal)) < 1.0e-3);
        CHECK(std::abs((moon - plan.layout.origin).dot(normal)) < 1.0e-3);
        // The Moon's orbit is inclined to the ecliptic by 5 degrees, so the plane is tilted by no more.
        CHECK(normal.z() > std::cos(5.5 * 3.141592653589793 / 180.0));
        CHECK(normal.z() < 1.0);
        // No plane through both is closer: the normal has no part along (line x z), the
        // direction in which it could still turn towards z.
        const Vec3 line = (moon - earth).normalized();
        CHECK(std::abs(normal.dot(line.cross(Vec3::UnitZ()).normalized())) < 1e-12);

        // The centre of the sheet is the point of the plane under the camera's focus.
        const Vec3 to_focus = view.camera.focus - plan.layout.origin;
        CHECK((to_focus - to_focus.dot(normal) * normal).norm() < 1.0e-3);
        // Its axes are at right angles, in the plane, and right-handed with the normal.
        CHECK_THAT(plan.layout.axis_u.norm(), WithinAbs(1.0, 1e-12));
        CHECK(std::abs(plan.layout.axis_u.dot(normal)) < 1e-12);
        CHECK((plan.layout.axis_u.cross(plan.layout.axis_v) - normal).norm() < 1e-12);
    }
    SECTION("without two different bodies it falls back to the ecliptic") {
        settings.plane_body_b = 1;
        CHECK(view.plan(settings).layout.normal == Vec3::UnitZ());
        settings.plane_body_b = 7; // no such body
        CHECK(view.plan(settings).layout.normal == Vec3::UnitZ());
        settings.plane_body_a = stf::view::barycenter;
        settings.plane_body_b = 2;
        CHECK(view.plan(settings).layout.normal == Vec3::UnitZ());
    }
    SECTION("one body straight above the other: a plane standing on the ecliptic") {
        view.scenario.state.position.set(2, earth + Vec3(0.0, 0.0, 3.0e8));
        const SheetPlan plan = view.plan(settings);
        CHECK((plan.layout.normal - Vec3::UnitX()).norm() < 1e-12);
        CHECK_THAT(plan.layout.axis_u.norm(), WithinAbs(1.0, 1e-12));
        CHECK(std::abs(plan.layout.axis_u.dot(plan.layout.normal)) < 1e-12);
        CHECK((plan.layout.axis_u.cross(plan.layout.axis_v) - plan.layout.normal).norm() < 1e-12);
    }
}

TEST_CASE("the sheet can be laid square to the line between two bodies", "[view][fabric]") {
    EarthView view;
    FabricSettings settings;
    settings.plane = SheetPlane::across_two_bodies;
    settings.plane_body_a = 1; // the Earth
    settings.plane_body_b = 2; // the Moon
    const Vec3 earth = view.scenario.state.position[1];
    const Vec3 moon = view.scenario.state.position[2];
    const Vec3 line = (moon - earth).normalized();

    SECTION("it goes through the first, and the second is straight above it") {
        view.camera.focus = earth + Vec3(1.0e8, -2.0e8, 5.0e7);
        const SheetPlan plan = view.plan(settings);
        CHECK((plan.layout.normal - line).norm() < 1e-14);
        CHECK(std::abs((earth - plan.layout.origin).dot(line)) < 1.0e-3); // the Earth is in the plane
        CHECK_THAT((moon - plan.layout.origin).dot(line), WithinRel((moon - earth).norm(), 1e-12));
        // The foot of the Moon in the plane is the Earth.
        const Vec3 foot = moon - (moon - plan.layout.origin).dot(line) * line;
        CHECK((foot - earth).norm() < 1.0e-3);
        // The axes: in the plane, at right angles, right-handed with the normal; the first as
        // near the pole of the ecliptic as the plane allows.
        CHECK_THAT(plan.layout.axis_u.norm(), WithinAbs(1.0, 1e-12));
        CHECK(std::abs(plan.layout.axis_u.dot(line)) < 1e-12);
        CHECK((plan.layout.axis_u.cross(plan.layout.axis_v) - line).norm() < 1e-12);
        CHECK(plan.layout.axis_u.z() > 0.99);
        CHECK(std::abs(plan.layout.axis_u.dot(line.cross(Vec3::UnitZ()).normalized())) < 1e-12);
        // The other way round, the plane goes through the Moon and faces the Earth.
        std::swap(settings.plane_body_a, settings.plane_body_b);
        const SheetPlan back = view.plan(settings);
        CHECK((back.layout.normal + line).norm() < 1e-14);
        CHECK(std::abs((moon - back.layout.origin).dot(line)) < 1.0e-3);
    }
    SECTION("its axes turn steadily as the line between the bodies turns") {
        // Once round the Earth in the plane of the ecliptic, and a little out of it.
        Vec3 last_u = Vec3::Zero();
        for (int step = 0; step <= 360; ++step) {
            const double angle = step * 3.141592653589793 / 180.0;
            view.scenario.state.position.set(
                2, earth + 3.8e8 * Vec3(std::cos(angle), std::sin(angle), 0.09 * std::sin(3.0 * angle)));
            const stf::view::SheetAxes axes = stf::view::sheet_axes(settings, view.scenario.state);
            REQUIRE(axes.through.has_value());
            CHECK(*axes.through == earth);
            CHECK((axes.axis_u.cross(axes.axis_v) - axes.normal).norm() < 1e-12);
            if (step > 0) {
                CHECK((axes.axis_u - last_u).norm() < 0.01); // no jump anywhere on the way round
            }
            last_u = axes.axis_u;
        }
    }
    SECTION("without two different bodies it falls back to the ecliptic") {
        settings.plane_body_b = 1;
        CHECK(view.plan(settings).layout.normal == Vec3::UnitZ());
        settings.plane_body_b = 9;
        const stf::view::SheetAxes axes = stf::view::sheet_axes(settings, view.scenario.state);
        CHECK(axes.normal == Vec3::UnitZ());
        CHECK(axes.axis_u == Vec3::UnitX());
        CHECK(axes.axis_v == Vec3::UnitY());
        CHECK_FALSE(axes.through.has_value());
    }
    SECTION("the second body straight above the first in the ecliptic's own sense") {
        view.scenario.state.position.set(2, earth + Vec3(0.0, 0.0, 3.0e8));
        const SheetPlan plan = view.plan(settings);
        CHECK((plan.layout.normal - Vec3::UnitZ()).norm() < 1e-14);
        CHECK((plan.layout.axis_u.cross(plan.layout.axis_v) - plan.layout.normal).norm() < 1e-12);
    }
}

TEST_CASE("the camera's ground is the plane of the sheet", "[view][fabric]") {
    EarthView view;
    stf::view::ViewSettings settings;
    settings.focus_body = 1;
    const stf::State& state = view.scenario.state;
    // The ecliptic, by default and whenever there is no sheet.
    CHECK(stf::view::view_ground(settings, state) == stf::Mat3::Identity());
    settings.fabric.plane_body_a = 1;
    settings.fabric.plane_body_b = 2;
    for (const SheetPlane plane : {SheetPlane::two_bodies, SheetPlane::across_two_bodies}) {
        settings.fabric.plane = plane;
        settings.fabric.form = stf::view::FabricForm::sheet;
        const stf::Mat3 ground = stf::view::view_ground(settings, state);
        const stf::view::SheetAxes axes = stf::view::sheet_axes(settings.fabric, state);
        CHECK(ground.col(0) == axes.axis_u);
        CHECK(ground.col(1) == axes.axis_v);
        CHECK(ground.col(2) == axes.normal);
        CHECK((ground * ground.transpose() - stf::Mat3::Identity()).norm() < 1e-12);
        CHECK_THAT(ground.determinant(), WithinAbs(1.0, 1e-12)); // a rotation: right-handed
        CHECK(ground != stf::Mat3::Identity());
        // The sheet that is planned lies in it.
        const SheetPlan plan = view.plan(settings.fabric);
        CHECK(plan.layout.normal == axes.normal);
        CHECK(plan.layout.axis_u == axes.axis_u);
        CHECK(plan.layout.axis_v == axes.axis_v);
        for (const auto form : {stf::view::FabricForm::lattice, stf::view::FabricForm::none}) {
            settings.fabric.form = form;
            CHECK(stf::view::view_ground(settings, state) == stf::Mat3::Identity());
        }
    }
}

TEST_CASE("the grid stays with the followed body when the view is panned", "[view][fabric]") {
    EarthView view;
    ViewSettings settings;
    settings.focus_body = 1;
    const Vec3 earth = view.scenario.state.position[1];
    const auto plan = [&] {
        return stf::view::plan_sheet(settings, view.scenario.bodies, view.scenario.gm, view.scenario.state, view.camera,
                                     height);
    };
    CHECK(plan().layout.grid_anchor == std::array<double, 2>{0.0, 0.0});

    // Panned: the sheet is centred on what the camera looks at, and its lines still cross at
    // the Earth's foot.
    settings.focus_offset = Vec3(3.0e8, -1.2e8, 5.0e7);
    view.camera.focus = earth + settings.focus_offset;
    const SheetPlan panned = plan();
    const stf::gfx::SheetDescription& sheet = panned.layout;
    CHECK((sheet.origin - Vec3(earth.x() + 3.0e8, earth.y() - 1.2e8, view.camera.focus.z())).norm() < 1e-3);
    const Vec3 crossing = sheet.origin + sheet.grid_anchor[0] * sheet.axis_u + sheet.grid_anchor[1] * sheet.axis_v;
    CHECK((crossing - Vec3(earth.x(), earth.y(), sheet.origin.z())).norm() < 1e-3);

    // The same in a plane laid through two bodies, which is tilted.
    settings.fabric.plane = SheetPlane::two_bodies;
    settings.fabric.plane_body_a = 1;
    settings.fabric.plane_body_b = 2;
    const SheetPlan tilted = plan();
    const stf::gfx::SheetDescription& slanted = tilted.layout;
    const Vec3 on_plane =
        slanted.origin + slanted.grid_anchor[0] * slanted.axis_u + slanted.grid_anchor[1] * slanted.axis_v;
    CHECK((on_plane - earth).norm() < 1e-3); // the Earth is in that plane: the crossing is at the Earth itself
}

TEST_CASE("the size, detail and grid of the sheet follow the camera", "[view][fabric]") {
    EarthView view;
    FabricSettings settings;
    const SheetPlan plan = view.plan(settings);
    CHECK_THAT(plan.layout.radius, WithinRel(3.0 * 2.0e9, 1e-12));
    CHECK_THAT(plan.legend.sheet_radius, WithinRel(6.0e9, 1e-12));
    // The finest rings are half a pixel across.
    CHECK_THAT(plan.layout.finest_detail, WithinRel(0.5 * view.camera.metres_per_pixel(2.0e9, height), 1e-12));

    settings.extent = 5.0;
    CHECK_THAT(view.plan(settings).layout.radius, WithinRel(1.0e10, 1e-12));

    // Three levels of detail: each four times the triangles of the one before.
    std::uint32_t before = 0;
    for (const int detail : {0, 1, 2}) {
        settings.detail = detail;
        const SheetPlan level = view.plan(settings);
        CHECK(level.layout.rings * level.layout.sectors > 3 * before);
        before = level.layout.rings * level.layout.sectors;
    }
    settings.detail = 99;
    CHECK(view.plan(settings).layout.rings * view.plan(settings).layout.sectors == before);

    SECTION("grid lines are a power of ten apart, a hundredth to a tenth of the distance") {
        for (const double distance : {3.0e5, 1.0e7, 2.0e9, 7.7e11, 9.99e12}) {
            CAPTURE(distance);
            view.camera.distance = distance;
            const SheetPlan at = view.plan({});
            const double spacing = at.layout.grid_spacing;
            CHECK(spacing > 0.01 * distance * (1.0 - 1e-9));
            CHECK(spacing <= 0.1 * distance * (1.0 + 1e-9));
            CHECK_THAT(std::log10(spacing), WithinAbs(std::round(std::log10(spacing)), 1e-9));
            CHECK(at.legend.grid_spacing == spacing);
            CHECK(at.layout.grid_strength == 1.0);
        }
    }
    SECTION("zooming out, each kind of line fades into the kind below it") {
        // Just before the distance reaches 10^10 m the lines are 10^8 m apart and nearly gone,
        // and the main ones are down to half; just after, the lines 10^9 m apart, the main
        // ones until then, are the lines, at that half.
        view.camera.distance = 0.999e10;
        const SheetPlan before_switch = view.plan({});
        CHECK_THAT(before_switch.layout.grid_spacing, WithinRel(1.0e8, 1e-9));
        CHECK(before_switch.layout.grid_minor_strength < 0.001);
        CHECK_THAT(before_switch.layout.grid_main_strength, WithinAbs(0.5, 0.001));
        view.camera.distance = 1.001e10;
        const SheetPlan after_switch = view.plan({});
        CHECK_THAT(after_switch.layout.grid_spacing, WithinRel(1.0e9, 1e-9));
        CHECK_THAT(after_switch.layout.grid_minor_strength, WithinAbs(0.5, 0.001));
        CHECK(after_switch.layout.grid_main_strength > 0.999);
        // Half-way (in the logarithm).
        view.camera.distance = 1.0e10 * std::sqrt(10.0);
        CHECK_THAT(view.plan({}).layout.grid_minor_strength, WithinAbs(0.25, 1e-9));
        CHECK_THAT(view.plan({}).layout.grid_main_strength, WithinAbs(0.75, 1e-9));
    }
    SECTION("no line changes strength abruptly at any distance, and coarser lines are never the weaker") {
        // The strength of the lines a given distance apart, at a given distance of the camera.
        const auto strength = [&](double apart, double distance) {
            view.camera.distance = distance;
            const stf::gfx::SheetDescription layout = view.plan({}).layout;
            const double steps = std::log10(apart / layout.grid_spacing);
            if (steps < -0.5) {
                return 0.0; // finer than the grid: not drawn
            }
            return steps < 0.5 ? layout.grid_minor_strength : steps < 1.5 ? layout.grid_main_strength : 1.0;
        };
        for (const double apart : {1.0e6, 1.0e8, 1.0e9, 1.0e10, 1.0e11}) {
            CAPTURE(apart);
            double nearer = strength(apart, 1.0e7);
            for (double distance = 1.0e7; distance < 1.0e13; distance *= 1.01) {
                const double now = strength(apart, distance);
                CHECK(std::abs(now - nearer) < 0.01);
                CHECK(now <= nearer + 1e-12); // zooming out, lines only fade
                CHECK(strength(10.0 * apart, distance) >= now);
                nearer = now;
            }
        }
    }
    SECTION("the grid can be turned off") {
        settings.show_grid = false;
        CHECK(view.plan(settings).layout.grid_strength == 0.0);
    }
    SECTION("the flat grid to compare the sheet with is drawn faintly unless turned off") {
        CHECK(plan.layout.flat_grid_strength > 0.2);
        CHECK(plan.layout.flat_grid_strength < 0.6);
        CHECK(plan.legend.flat_grid);
        // At full strength where the sheet is six pixels or more below its plane.
        CHECK_THAT(plan.layout.flat_grid_onset, WithinRel(6.0 * view.camera.metres_per_pixel(2.0e9, height), 1e-12));
        view.camera.distance = 4.0e9;
        CHECK_THAT(view.plan(settings).layout.flat_grid_onset, WithinRel(2.0 * plan.layout.flat_grid_onset, 1e-12));

        // It does not go with the sheet's own lines.
        settings.show_grid = false;
        CHECK(view.plan(settings).layout.flat_grid_strength == plan.layout.flat_grid_strength);

        settings.show_flat_grid = false;
        const SheetPlan left_out = view.plan(settings);
        CHECK(left_out.layout.flat_grid_strength == 0.0);
        CHECK_FALSE(left_out.legend.flat_grid);
    }
}

TEST_CASE("the scale of the sheet is fitted to the clock slowing found on it", "[view][fabric]") {
    const EarthView view;
    FabricSettings settings;
    settings.frame = stf::view::FieldFrame::barycentric;
    settings.flatten = false;
    const SheetPlan plan = view.plan(settings);
    const stf::gfx::SheetDescription sheet = plan.description();
    REQUIRE(plan.sources.size() == 3);
    CHECK(plan.legend.local_to == stf::view::barycenter);
    CHECK(sheet.trend.value == 0.0);
    CHECK(sheet.trend.gradient == Vec3::Zero());

    // The sheet's own sum agrees with the field of stf.spacetime, outside and inside bodies.
    const Vec3 earth = view.scenario.state.position[1];
    for (const Vec3& offset : {Vec3(0.0, 0.0, 0.0), Vec3(3.0e6, 1.0e6, 0.0), Vec3(6.5e6, 0.0, 0.0),
                               Vec3(-4.0e8, 2.0e9, 0.0), Vec3(1.0e7, -3.0e7, 2.0e7)}) {
        const Vec3 point = earth + offset;
        CHECK_THAT(stf::gfx::sheet_slowing(plan.sources, point),
                   WithinRel(reference_slowing(view.scenario, plan.sources, point), 1e-13));
    }

    // The deepest place is the centre of the Earth: 1.5 GM/(R c^2) = 1.04e-9 of its own, on
    // top of the Sun's 9.9e-9 (which is nearly the same all over this sheet) and the Moon's.
    const double at_centre = reference_slowing(view.scenario, plan.sources, earth);
    CHECK_THAT(plan.legend.deepest_slowing, WithinRel(at_centre, 1e-13));
    CHECK_THAT(plan.fitted.highest, WithinRel(at_centre, 1e-13));
    const double earth_own = 1.5 * view.scenario.gm[1] / (view.scenario.bodies[1].radius * stf::constants::c2);
    CHECK_THAT(earth_own, WithinRel(1.044e-9, 1e-3));
    const double from_sun =
        view.scenario.gm[0] / ((earth - view.scenario.state.position[0]).norm() * stf::constants::c2);
    const double from_moon =
        view.scenario.gm[2] / ((earth - view.scenario.state.position[2]).norm() * stf::constants::c2);
    CHECK_THAT(from_sun, WithinRel(1.0e-8, 0.02)); // 9.87e-9 at 1 au; in January the Sun is nearer
    CHECK_THAT(at_centre, WithinRel(earth_own + from_sun + from_moon, 1e-13));

    // The level of the sheet is the shallowest place on it: nowhere is the slowing less.
    CHECK(plan.legend.mapping.floor == plan.fitted.lowest);
    CHECK(plan.fitted.lowest < at_centre - 0.99 * earth_own);
    for (int i = 0; i < 500; ++i) {
        const double radius = plan.layout.radius * std::sqrt((i + 0.5) / 500.0);
        const Vec3 point =
            sheet.origin + radius * (std::cos(2.4 * i) * sheet.axis_u + std::sin(2.4 * i) * sheet.axis_v);
        CHECK(stf::gfx::sheet_slowing(plan.sources, point) >= plan.fitted.lowest * (1.0 - 1e-6));
    }

    // It is drawn an eighth of the camera's distance deep.
    CHECK_THAT(plan.legend.deepest, WithinRel(0.125 * 2.0e9, 1e-9));
    CHECK_THAT(plan.legend.mapping.depth(at_centre), WithinRel(0.25e9, 1e-9));
    CHECK(plan.legend.mapping.depth(plan.fitted.lowest) == 0.0);
    CHECK(plan.legend.view_size == 2.0e9);

    // What the renderer is told is the same mapping.
    for (const double slowing : {plan.fitted.lowest, 1.0e-8, 1.05e-8, at_centre}) {
        CHECK_THAT(stf::gfx::sheet_depth(sheet, slowing), WithinAbs(plan.legend.mapping.depth(slowing), 1.0e-3));
    }
    CHECK_THAT(sheet.deepest, WithinRel(0.25e9, 1e-9));

    SECTION("the depth setting is a fraction of the camera's distance") {
        settings.depth = 0.1;
        CHECK_THAT(view.plan(settings).legend.deepest, WithinRel(0.2e9, 1e-9));
        settings.depth = 0.0; // flat
        CHECK(view.plan(settings).legend.deepest < 1.0);
    }
    SECTION("in true proportion depth is proportional to slowing; the logarithmic scale compresses") {
        // A place a twentieth of the way from the level of the sheet to the deepest slowing.
        const double shallow = plan.fitted.lowest + 0.05 * (plan.fitted.highest - plan.fitted.lowest);
        settings.transform = stf::DepthTransform::linear;
        const SheetPlan linear = view.plan(settings);
        CHECK_FALSE(linear.layout.logarithmic);
        CHECK_THAT(stf::gfx::sheet_depth(linear.description(), shallow), WithinRel(0.05 * linear.legend.deepest, 1e-9));
        // Compressed over three decades it is drawn more than half as deep: ln(51) / ln(1001).
        CHECK(plan.layout.logarithmic);
        CHECK_THAT(stf::gfx::sheet_depth(sheet, shallow),
                   WithinRel(std::log(51.0) / std::log(1001.0) * plan.legend.deepest, 1e-9));
    }
    SECTION("at this scale the Sun tilts the whole sheet") {
        // Across a sheet 12 million km wide the Sun's part changes by 8e-10: as much as the
        // Earth's whole well. The side towards the Sun is lower than the side away from it.
        const Vec3 to_sun = (view.scenario.state.position[0] - earth).normalized();
        const Vec3 in_plane = Vec3(to_sun.x(), to_sun.y(), 0.0).normalized();
        const double towards = stf::gfx::sheet_slowing(plan.sources, earth + 5.0e9 * in_plane);
        const double away = stf::gfx::sheet_slowing(plan.sources, earth - 5.0e9 * in_plane);
        CHECK_THAT(towards - away,
                   WithinRel(2.0 * from_sun * 5.0e9 / (earth - view.scenario.state.position[0]).norm(), 0.01));
        CHECK(towards - away > 0.5 * earth_own);
    }
}

TEST_CASE("the scale is fitted to what can be seen of a well, and the legend states its bottom",
          "[view][fabric][fit]") {
    const double c2 = stf::constants::c2;

    SECTION("a body too small to see: its well as wide as the dot it is drawn as") {
        const Scenario scenario = *stf::make_scenario("earth-moon");
        ViewSettings settings = stf::view::default_settings(scenario);
        settings.focus_body = 0;
        settings.fabric.frame = stf::view::FieldFrame::barycentric;
        settings.fabric.flatten = false;
        OrbitCamera camera;
        camera.focus = scenario.state.position[0];
        const double earth_radius = scenario.bodies[0].radius;
        const double from_moon =
            scenario.gm[1] / ((scenario.state.position[1] - scenario.state.position[0]).norm() * c2);
        const double at_centre = 1.5 * scenario.gm[0] / (earth_radius * c2) + from_moon;

        // From 100 000 km the Earth is a disc 90 pixels across, and the scale runs to its centre.
        camera.distance = 1.0e8;
        const SheetPlan near =
            stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
        CHECK(near.sources[0].drawn_radius == earth_radius);
        CHECK_THAT(near.fitted.highest, WithinRel(at_centre, 1e-12));
        CHECK_THAT(near.legend.deepest_slowing, WithinRel(at_centre, 1e-12));
        CHECK_FALSE(near.legend.bottom_out_of_sight);
        CHECK_FALSE(near.legend.at_horizon);
        CHECK_THAT(near.legend.mapping.depth(near.legend.deepest_slowing), WithinRel(near.legend.deepest, 1e-12));

        // From 40 million km it is a dot of three pixels, twenty times its size.
        camera.distance = 4.0e10;
        const SheetPlan far =
            stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
        const double dot = far.sources[0].drawn_radius;
        CHECK(dot > 15.0 * earth_radius);
        CHECK(dot < 30.0 * earth_radius);
        // The scale runs to the bottom of the well a body of that size would have,
        CHECK_THAT(far.fitted.highest, WithinRel(1.5 * scenario.gm[0] / (dot * c2) + from_moon, 1e-12));
        CHECK(far.fitted.highest < 0.1 * at_centre);
        // which is where the Earth is placed, the full depth down;
        const stf::gfx::SheetDescription sheet = far.description();
        CHECK_THAT(stf::gfx::sheet_placement_level(sheet, camera.focus), WithinRel(far.fitted.highest, 1e-12));
        CHECK_THAT(far.legend.deepest, WithinRel(settings.fabric.depth * camera.distance, 1e-9));
        CHECK_THAT(sheet.deepest, WithinRel(far.legend.deepest, 1e-12));
        // the legend states the bottom there is, and that it is not in the picture.
        CHECK_THAT(far.legend.deepest_slowing, WithinRel(at_centre, 1e-12));
        CHECK(far.legend.bottom_out_of_sight);
        CHECK_FALSE(far.legend.at_horizon);
        CHECK(far.legend.mapping.depth(far.legend.deepest_slowing) > 1.2 * far.legend.deepest);
        // The sheet itself is the true one: only its scale is chosen by what can be seen.
        CHECK_THAT(stf::gfx::sheet_level(sheet, camera.focus), WithinRel(at_centre, 1e-12));
        // A third of the way out to the dot's edge the well is deeper than the scale, and at
        // the dot's edge it is two thirds of the scale deep (1 / r against 1.5 / R).
        const Vec3 beside = camera.focus + Vec3(dot, 0.0, 0.0);
        CHECK_THAT(stf::gfx::sheet_level(sheet, beside) - from_moon,
                   WithinRel((far.fitted.highest - from_moon) / 1.5, 1e-3));
    }
    SECTION("a neutron star: a quarter of a second in every second, in a well no pixel shows") {
        const Scenario scenario = *stf::make_scenario("hulse-taylor");
        ViewSettings settings = stf::view::default_settings(scenario);
        settings.focus_body = 0;
        OrbitCamera camera = stf::view::frame_bodies(scenario.state, settings);
        const SheetPlan plan =
            stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
        REQUIRE(scenario.bodies[0].kind == stf::BodyKind::neutron_star);
        const double at_centre = 1.5 * scenario.gm[0] / (12.0e3 * c2);
        CHECK_THAT(at_centre, WithinRel(0.265, 2e-3));
        CHECK_THAT(plan.legend.deepest_slowing - plan.legend.mapping.floor, WithinRel(at_centre, 1e-4));
        CHECK(plan.legend.bottom_out_of_sight);
        CHECK_FALSE(plan.legend.at_horizon);
        CHECK(plan.fitted.highest < 1.0e-3 * at_centre);
        CHECK(plan.sources[0].drawn_radius > 1000.0 * scenario.bodies[0].radius);
        // The companion's well, as deep, gets as much of the depth: both can be seen.
        const stf::gfx::SheetDescription sheet = plan.description();
        const double other = stf::gfx::sheet_placement_level(sheet, scenario.state.position[1]);
        CHECK(plan.legend.mapping.depth(other) > 0.9 * plan.legend.deepest);
    }
    SECTION("a black hole: its well ends at the horizon, where clocks stand still") {
        const Scenario scenario = *stf::make_scenario("gaia-bh1");
        std::size_t hole = 0;
        std::size_t star = 1;
        if (scenario.bodies[0].kind != stf::BodyKind::black_hole) {
            std::swap(hole, star);
        }
        REQUIRE(scenario.bodies[hole].kind == stf::BodyKind::black_hole);
        const double horizon = scenario.bodies[hole].radius;
        CHECK_THAT(horizon, WithinRel(scenario.gm[hole] / c2, 1e-12));
        ViewSettings settings = stf::view::default_settings(scenario);
        settings.focus_body = static_cast<int>(hole);
        settings.fabric.frame = stf::view::FieldFrame::barycentric;
        settings.fabric.flatten = false;
        OrbitCamera camera = stf::view::frame_bodies(scenario.state, settings);
        camera.focus = scenario.state.position[hole];
        const double from_star =
            scenario.gm[star] / ((scenario.state.position[star] - scenario.state.position[hole]).norm() * c2);

        // With its star in view the hole is a dot ten million times its size.
        const SheetPlan far =
            stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
        CHECK(far.legend.at_horizon);
        CHECK(far.legend.bottom_out_of_sight);
        CHECK_THAT(far.legend.deepest_slowing, WithinRel(1.0 + from_star, 1e-12));
        const double dot = far.sources[hole].drawn_radius;
        CHECK(dot > 1.0e4 * horizon);
        CHECK_THAT(far.fitted.highest, WithinRel(1.5 * horizon / dot + from_star, 1e-9));
        // The star's own well shows as well: it is placed a tenth of the depth down or more.
        const stf::gfx::SheetDescription sheet = far.description();
        const double at_star = stf::gfx::sheet_placement_level(sheet, scenario.state.position[star]);
        CHECK(far.legend.mapping.depth(at_star) > 0.1 * far.legend.deepest);

        // From 300 km the horizon is a disc, and the scale runs to it. Inside, the sheet as it
        // is computed is level with it: clocks stand still there, and nothing is slower.
        camera.distance = 3.0e5;
        const SheetPlan near =
            stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
        CHECK(near.sources[hole].drawn_radius == horizon);
        CHECK(near.legend.at_horizon);
        CHECK_FALSE(near.legend.bottom_out_of_sight);
        CHECK_THAT(near.fitted.highest, WithinRel(1.0 + from_star, 1e-12));
        CHECK_THAT(near.legend.deepest_slowing, WithinRel(1.0 + from_star, 1e-12));
        CHECK_THAT(stf::gfx::sheet_level(near.description(), camera.focus), WithinRel(1.0 + from_star, 1e-12));

        // A star in its place has no horizon: the scale runs to its centre.
        Scenario with_star = scenario;
        with_star.bodies[hole].kind = stf::BodyKind::star;
        const SheetPlan as_star =
            stf::view::plan_sheet(settings, with_star.bodies, with_star.gm, with_star.state, camera, height);
        CHECK_FALSE(as_star.legend.at_horizon);
        CHECK_THAT(as_star.fitted.highest, WithinRel(1.5 + from_star, 1e-12));
        CHECK_THAT(as_star.legend.deepest_slowing, WithinRel(1.5 + from_star, 1e-12));
    }
}

TEST_CASE("falling with the body it follows, the camera sees that body's well and the others' tides",
          "[view][fabric]") {
    const EarthView view;
    FabricSettings settings;
    settings.flatten = false;
    REQUIRE(settings.frame == stf::view::FieldFrame::local); // the default
    const SheetPlan plan = view.plan(settings);
    const stf::gfx::SheetDescription sheet = plan.description();
    CHECK(plan.legend.local_to == 1);

    const Vec3 sun = view.scenario.state.position[0];
    const Vec3 earth = view.scenario.state.position[1];
    const Vec3 moon = view.scenario.state.position[2];
    const double c2 = stf::constants::c2;

    // What is taken off is the value and the slope, at the Earth, of the Sun's and the Moon's part.
    const double others_at_earth =
        view.scenario.gm[0] / ((earth - sun).norm() * c2) + view.scenario.gm[2] / ((earth - moon).norm() * c2);
    CHECK_THAT(sheet.trend.value, WithinRel(others_at_earth, 1e-13));
    CHECK(sheet.trend.about == earth);
    const Vec3 pull = view.scenario.gm[0] * (sun - earth) / (std::pow((sun - earth).norm(), 3) * c2) +
                      view.scenario.gm[2] * (moon - earth) / (std::pow((moon - earth).norm(), 3) * c2);
    CHECK((sheet.trend.gradient - pull).norm() < 1e-12 * pull.norm());

    // At the centre of the Earth only the Earth's own well is left: 1.5 GM / (R c^2).
    const double earth_own = 1.5 * view.scenario.gm[1] / (view.scenario.bodies[1].radius * c2);
    CHECK_THAT(stf::gfx::sheet_level(sheet, earth), WithinRel(earth_own, 1e-9));
    CHECK_THAT(plan.legend.deepest_slowing, WithinRel(earth_own, 1e-9));

    // The Sun no longer tilts the sheet: 5 million km towards the Sun and away from it the
    // level differs by its tide only, a few 1e-13, where the whole field differs by 7e-10.
    const Vec3 to_sun = (sun - earth).normalized();
    const double towards = stf::gfx::sheet_level(sheet, earth + 5.0e9 * to_sun);
    const double away = stf::gfx::sheet_level(sheet, earth - 5.0e9 * to_sun);
    INFO("towards the Sun " << towards << ", away from it " << away);
    CHECK(std::abs(towards - away) < 0.01 * earth_own);
    // The tide itself: both sides are raised alike, by GM x^2 / (c^2 d^3) = 1.1e-11 at 5e9 m.
    const double tide = view.scenario.gm[0] * 25.0e18 / (std::pow((sun - earth).norm(), 3) * c2);
    const double earth_there = view.scenario.gm[1] / (5.0e9 * c2);
    CHECK_THAT(towards - earth_there, WithinRel(tide, 0.15));
    CHECK_THAT(away - earth_there, WithinRel(tide, 0.15));

    // Not following a body, there is no one to fall with: the field is the whole one.
    const SheetPlan unattached = view.plan(settings, stf::view::barycenter);
    CHECK(unattached.legend.local_to == stf::view::barycenter);
    CHECK(unattached.layout.trend.value == 0.0);

    // The scale is fitted to what is graphed: the level of the sheet is no longer the Sun's 1e-8.
    CHECK(plan.fitted.lowest < 0.05 * earth_own);
    CHECK_THAT(plan.legend.deepest, WithinRel(0.125 * 2.0e9, 1e-9));
}

TEST_CASE("the exaggeration of the sheet is depth against true proportion", "[view][fabric]") {
    const EarthView view;
    FabricSettings settings;

    SECTION("linear: the same everywhere") {
        settings.transform = stf::DepthTransform::linear;
        const SheetPlan plan = view.plan(settings);
        const double range = plan.fitted.highest - plan.fitted.lowest;
        // An eighth of the view deep for a range of clock slowing of about 1e-9.
        const double expected = 0.125 / range;
        CHECK_THAT(plan.legend.exaggeration(plan.fitted.lowest), WithinRel(expected, 1e-9));
        CHECK_THAT(plan.legend.exaggeration(plan.fitted.highest), WithinRel(expected, 1e-9));
        CHECK(expected > 1.0e8);
        CHECK(expected < 1.0e9);
        // What it means: a difference in slowing ds is drawn exaggeration * ds * view size deep.
        const double ds = 0.3 * range;
        CHECK_THAT(plan.legend.mapping.depth(plan.fitted.lowest + ds),
                   WithinRel(plan.legend.exaggeration(plan.fitted.lowest) * ds * plan.legend.view_size, 1e-9));
    }
    SECTION("logarithmic: largest at the level of the sheet, least in the deepest well") {
        const SheetPlan plan = view.plan(settings);
        const double shallow = plan.legend.exaggeration(plan.fitted.lowest);
        const double deep = plan.legend.exaggeration(plan.fitted.highest);
        CHECK_THAT(shallow / deep, WithinRel(1.0 + settings.dynamic_range, 1e-9));
        // It is the slope of depth against slowing, over the size of the view.
        const double s = 0.5 * (plan.fitted.lowest + plan.fitted.highest);
        const double ds = 1.0e-6 * (plan.fitted.highest - plan.fitted.lowest);
        const double slope = (plan.legend.mapping.depth(s + ds) - plan.legend.mapping.depth(s - ds)) / (2.0 * ds);
        CHECK_THAT(plan.legend.exaggeration(s), WithinRel(slope / plan.legend.view_size, 1e-6));
        // Below the level of the sheet nothing is drawn deeper: the rate there is that at the level.
        CHECK(plan.legend.exaggeration(plan.fitted.lowest - 1.0e-9) == shallow);
    }
    SECTION("asked for without depth, the sheet is a flat map") {
        CHECK_FALSE(view.plan(settings).layout.flat);
        settings.depth = 0.0;
        const SheetPlan plan = view.plan(settings);
        CHECK(plan.layout.flat);
        // Nothing on it is drawn as deep as a millionth of the finest detail, but it still
        // tells the wells apart, for its colour.
        CHECK(plan.legend.deepest < 1.0e-6 * plan.layout.finest_detail);
        CHECK(plan.legend.deepest > 0.0);
        CHECK(plan.layout.deepest > 0.0);
        const stf::gfx::SheetDescription sheet = plan.description();
        const Vec3 earth = view.scenario.state.position[1];
        CHECK((stf::gfx::embed_in_sheet(sheet, earth) - earth).norm() < 1.0e-6 * plan.layout.finest_detail);
        settings.depth = -1.0; // less than none is none
        CHECK(view.plan(settings).layout.flat);
    }
}

TEST_CASE("flattening puts every body's well under it", "[view][fabric]") {
    const EarthView view;
    FabricSettings settings;
    settings.frame = stf::view::FieldFrame::barycentric;
    const Vec3 moon = view.scenario.state.position[2];
    const Vec3 earth = view.scenario.state.position[1];
    const double off_plane = (moon - earth).z();
    INFO("the Moon is " << off_plane / 1000.0 << " km off the ecliptic through the Earth");
    REQUIRE(std::abs(off_plane) > 1.0e6);

    settings.flatten = true;
    const SheetPlan flat = view.plan(settings);
    CHECK(flat.layout.flatten);
    for (const stf::gfx::SheetSource& source : flat.sources) {
        CHECK(std::abs((source.position - flat.layout.origin).z()) < 1.0e-3);
    }
    // Distances across the plane are kept.
    CHECK_THAT((flat.sources[2].position - flat.sources[1].position).norm(),
               WithinRel(std::hypot((moon - earth).x(), (moon - earth).y()), 1e-12));

    settings.flatten = false;
    const SheetPlan slice = view.plan(settings);
    CHECK_FALSE(slice.layout.flatten);
    CHECK(slice.sources[2].position == moon);

    // Under the Moon the flattened sheet is as deep as the Moon's centre is; the true slice,
    // which passes the Moon by, is shallower there.
    const Vec3 foot(moon.x(), moon.y(), earth.z());
    const double moon_own = 1.5 * view.scenario.gm[2] / (view.scenario.bodies[2].radius * stf::constants::c2);
    const double elsewhere = stf::gfx::sheet_slowing(flat.sources, foot) - moon_own;
    CHECK_THAT(stf::gfx::sheet_slowing(slice.sources, foot) - elsewhere,
               WithinRel(view.scenario.gm[2] / (std::abs(off_plane) * stf::constants::c2), 1e-6));
    CHECK(stf::gfx::sheet_slowing(slice.sources, foot) < stf::gfx::sheet_slowing(flat.sources, foot));
}

TEST_CASE("things are placed on the sheet no deeper than where a well is as wide as its body is drawn",
          "[view][fabric]") {
    // From 2 million km a pixel is 2000 km: the Earth (6371 km) is drawn at its size, the Moon
    // (1737 km) as a dot of 3 pixels, 6000 km in radius.
    const EarthView view;
    ViewSettings settings;
    settings.focus_body = 1;
    const auto plan_with = [&](const ViewSettings& with) {
        return stf::view::plan_sheet(with, view.scenario.bodies, view.scenario.gm, view.scenario.state, view.camera,
                                     height);
    };
    const SheetPlan plan = plan_with(settings);
    const double pixel = view.camera.metres_per_pixel(view.camera.distance, height);
    CHECK_THAT(pixel, WithinRel(2.0e9 * 2.0 * std::tan(0.35) / 720.0, 1e-9));
    const double moon_radius = view.scenario.bodies[2].radius;
    CHECK(plan.sources[1].drawn_radius == plan.sources[1].radius);
    CHECK_THAT(plan.sources[2].drawn_radius, WithinRel(3.0 * pixel, 1e-9));
    CHECK(plan.sources[2].radius == moon_radius);

    // The sheet itself has the Moon's well whole: at its centre 1.5 GM / (R c^2) of its own.
    const stf::gfx::SheetDescription sheet = plan.description();
    const Vec3 moon = plan.sources[2].position;
    const double own = view.scenario.gm[2] / stf::constants::c2;
    const double rest = stf::gfx::sheet_level(sheet, moon) - 1.5 * own / moon_radius;
    // The Moon's dot is placed where a Moon as large as the dot would be: shallower.
    CHECK_THAT(stf::gfx::sheet_placement_level(sheet, moon), WithinRel(rest + 1.5 * own / (3.0 * pixel), 1e-9));
    const double as_drawn = (moon - stf::gfx::embed_in_sheet(sheet, moon)).z();
    const double to_the_bottom = stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, moon));
    INFO("the Moon's dot is drawn " << as_drawn << " m down; the bottom of its well is " << to_the_bottom << " m down");
    CHECK(as_drawn < 0.9 * to_the_bottom);
    // It still sits in a dimple: lower than the sheet at the edge of the dot.
    const Vec3 rim = moon + Vec3(3.0 * pixel, 0.0, 0.0);
    CHECK(as_drawn > stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, rim)));
    // The Earth, drawn at its size, is at the bottom of its well.
    const Vec3 earth = plan.sources[1].position;
    CHECK(stf::gfx::sheet_placement_level(sheet, earth) == stf::gfx::sheet_level(sheet, earth));

    // Enlarged bodies likewise: at 100 times its size the Earth is placed as a body of that size.
    settings.body_scale = 100.0;
    CHECK_THAT(plan_with(settings).sources[1].drawn_radius, WithinRel(100.0 * view.scenario.bodies[1].radius, 1e-12));
    // Without dots, bodies drawn at their size go to the bottom.
    settings.body_scale = 1.0;
    settings.min_body_pixels = 0.0;
    CHECK(plan_with(settings).sources[2].drawn_radius == moon_radius);
}

TEST_CASE("bodies without mass or size are handled", "[view][fabric]") {
    EarthView view;
    view.scenario.gm[2] = 0.0; // the Moon as a test particle
    SheetPlan plan = view.plan({});
    CHECK(plan.sources.size() == 2);

    // A mass without a size gets the finest detail as its size, so that its well has a bottom.
    view.scenario.bodies[1].radius = 0.0;
    plan = view.plan({});
    REQUIRE(plan.sources.size() == 2);
    CHECK(plan.sources[1].radius == plan.layout.finest_detail);
    CHECK(std::isfinite(plan.legend.deepest_slowing));
    CHECK_THAT(plan.legend.deepest, WithinRel(0.25e9, 1e-9));

    // No masses at all: a flat sheet.
    view.scenario.gm[0] = 0.0;
    view.scenario.gm[1] = 0.0;
    plan = view.plan({});
    CHECK(plan.sources.empty());
    CHECK(plan.legend.deepest == 0.0);
    CHECK(plan.fitted.lowest == 0.0);
}

TEST_CASE("on the sheet, bodies and trails are drawn in its surface", "[view][fabric]") {
    Simulation simulation(*stf::make_scenario("earth-moon"));
    simulation.configure_history(4096, 1);
    for (int i = 0; i < 50; ++i) {
        simulation.step();
    }
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    REQUIRE(settings.fabric.form == stf::view::FabricForm::sheet);
    const OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
    SceneFrame frame;
    SceneComposer composer;
    composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);

    REQUIRE(frame.sheet.enabled);
    REQUIRE_FALSE(frame.sheet.patches.empty());
    REQUIRE(composer.legend().shown);
    // The flat grid to compare the sheet with is in the picture with it, unless left out.
    CHECK(frame.sheet.flat_grid_strength > 0.0F);
    CHECK(frame.sheet.flat_grid_onset > 0.0F);
    CHECK(composer.legend().flat_grid);
    {
        ViewSettings sheet_alone = settings;
        sheet_alone.fabric.show_flat_grid = false;
        SceneFrame other;
        SceneComposer another;
        another.compose(simulation, simulation.state(), simulation.time(), camera, sheet_alone, width, height, other);
        CHECK(other.sheet.enabled);
        CHECK(other.sheet.flat_grid_strength == 0.0F);
        CHECK_FALSE(another.legend().flat_grid);
    }
    const SheetPlan plan = stf::view::plan_sheet(settings, simulation.bodies(), simulation.scenario().gm,
                                                 simulation.state(), camera, height);
    const stf::gfx::SheetDescription sheet = plan.description();
    CHECK(composer.legend().deepest == plan.legend.deepest);

    // The Earth, which the camera follows, is at the bottom of the deepest well: an eighth of
    // the camera's distance below the plane. The camera looks at it there.
    const Vec3 earth = simulation.state().position[0];
    const Vec3 drawn_earth = stf::gfx::embed_in_sheet(sheet, earth);
    CHECK_THAT((earth - drawn_earth).z(), WithinRel(0.125 * camera.distance, 1e-9));
    CHECK(composer.drawn_position(earth) == drawn_earth);
    CHECK(composer.camera().focus == drawn_earth);
    CHECK(composer.camera().distance == camera.distance);
    CHECK(composer.camera().yaw == camera.yaw);
    CHECK_THAT(composer.markers()[0].screen.x, WithinAbs(0.5 * width, 1e-6));
    CHECK_THAT(composer.markers()[0].screen.y, WithinAbs(0.5 * height, 1e-6));

    // Each body is drawn where the sheet puts it, relative to that camera.
    REQUIRE(frame.spheres.size() == 2);
    const Vec3 eye = composer.camera().eye();
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 expected = stf::gfx::embed_in_sheet(sheet, simulation.state().position[i]) - eye;
        CHECK((as_vec3({frame.spheres[i].center[0], frame.spheres[i].center[1], frame.spheres[i].center[2]}) - expected)
                  .norm() < 1.0e-6 * camera.distance);
    }
    // The Moon's well is shallower, so the Moon is drawn higher than the Earth.
    CHECK(frame.spheres[1].center[2] > frame.spheres[0].center[2]);

    // Trails are handed over as the true paths, marked to be laid on the sheet by the renderer.
    REQUIRE(frame.line_strips.size() == 2);
    for (const stf::gfx::LineStrip& strip : frame.line_strips) {
        CHECK(strip.on_sheet);
    }
    const stf::gfx::LineStrip& moon_trail = frame.line_strips[1];
    const Vec3 end = as_vec3(frame.line_points[moon_trail.first + moon_trail.count - 1].position);
    CHECK((end - (simulation.state().position[1] - eye)).norm() < 1.0e-6 * camera.distance);

    SECTION("without the sheet everything is where it is") {
        settings.fabric.form = stf::view::FabricForm::none;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK_FALSE(frame.sheet.enabled);
        CHECK_FALSE(composer.legend().shown);
        CHECK(composer.camera().focus == camera.focus);
        CHECK(composer.drawn_position(earth) == earth);
        for (const stf::gfx::LineStrip& strip : frame.line_strips) {
            CHECK_FALSE(strip.on_sheet);
        }
        CHECK_THAT(composer.markers()[0].screen.y, WithinAbs(0.5 * height, 1e-6));
    }
}

TEST_CASE("in a true slice a body off the plane is joined to the place of the sheet it is over", "[view][fabric]") {
    Simulation simulation(*stf::make_scenario("earth-moon"));
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.show_trails = false;
    const OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
    const Vec3 earth = simulation.state().position[0];
    const Vec3 moon = simulation.state().position[1];
    SceneFrame frame;
    SceneComposer composer;
    const auto compose = [&] {
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
    };

    // Flattened, as by default, every body is on the sheet: nothing to join.
    REQUIRE(settings.fabric.flatten);
    compose();
    CHECK(frame.line_strips.empty());

    // A true slice in the ecliptic through the Earth: the Moon is some thousands of
    // kilometres off it, and a line runs straight down (or up) from it to the sheet.
    settings.fabric.flatten = false;
    compose();
    const double height_of_moon = (moon - earth).z();
    REQUIRE(std::abs(height_of_moon) > 1.0e6);
    REQUIRE(frame.line_strips.size() == 1); // the Earth is in the plane: none for it
    {
        const stf::gfx::LineStrip& stem = frame.line_strips[0];
        CHECK(stem.count == 2);
        CHECK_FALSE(stem.on_sheet); // it is where it is drawn: nothing is to move it
        const Vec3 eye = composer.camera().eye();
        const Vec3 from = as_vec3(frame.line_points[stem.first].position) + eye;
        const Vec3 to = as_vec3(frame.line_points[stem.first + 1].position) + eye;
        const Vec3 foot(moon.x(), moon.y(), earth.z());
        CHECK((to - composer.drawn_position(moon)).norm() < 1.0e-6 * camera.distance);
        CHECK((from - composer.drawn_position(foot)).norm() < 1.0e-6 * camera.distance);
        CHECK_THAT((to - from).z(), WithinRel(height_of_moon, 1e-4));
        CHECK(std::hypot((to - from).x(), (to - from).y()) < 1.0e-6 * camera.distance);
        // In the body's colour, fainter, the same from end to end.
        CHECK((frame.line_points[stem.first].color >> 24U) == (frame.line_points[stem.first + 1].color >> 24U));
        CHECK((frame.line_points[stem.first].color >> 24U) < 200);
        CHECK((frame.line_points[stem.first].color >> 24U) > 60);
    }

    // The slice square to the line between the two: the Moon straight above the Earth, the
    // line from it ending in the middle of the Earth's well.
    settings.fabric.plane = SheetPlane::across_two_bodies;
    settings.fabric.plane_body_a = 0;
    settings.fabric.plane_body_b = 1;
    compose();
    REQUIRE(frame.line_strips.size() == 1);
    {
        const stf::gfx::LineStrip& stem = frame.line_strips[0];
        const Vec3 eye = composer.camera().eye();
        const Vec3 from = as_vec3(frame.line_points[stem.first].position) + eye;
        const Vec3 to = as_vec3(frame.line_points[stem.first + 1].position) + eye;
        CHECK((from - composer.drawn_position(earth)).norm() < 1.0e-6 * camera.distance);
        CHECK((to - from - (moon - earth)).norm() < 1.0e-6 * camera.distance);
    }

    // A body hardly off the plane, within the size it is drawn at, has none.
    settings.fabric.plane = SheetPlane::ecliptic;
    settings.min_body_pixels = 400.0; // a marker far larger than the Moon's height above the plane
    compose();
    CHECK(frame.line_strips.empty());
    // And without a sheet there is nothing to be off.
    settings.min_body_pixels = 3.0;
    settings.fabric.form = stf::view::FabricForm::none;
    compose();
    CHECK(frame.line_strips.empty());
}

TEST_CASE("a held scale keeps its range of clock slowing while the picture follows the camera", "[view][fabric]") {
    Simulation simulation(*stf::make_scenario("sun-earth-moon"));
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.focus_body = 1;
    // The whole field, in which the Sun's part at the Earth changes through the year.
    settings.fabric.frame = stf::view::FieldFrame::barycentric;
    OrbitCamera camera;
    camera.focus = simulation.state().position[1];
    camera.distance = 2.0e9;
    SceneFrame frame;
    SceneComposer composer;

    composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
    const stf::view::FabricLegend fitted = composer.legend();

    // Thirty days on, the Earth is nearer the Sun or farther: the level of the sheet has moved.
    for (int i = 0; i < 720; ++i) {
        simulation.step();
    }
    camera.focus = simulation.state().position[1];

    SECTION("fitted anew every frame, the scale moves with the field") {
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(composer.legend().mapping.floor != fitted.mapping.floor);
        CHECK_THAT(composer.legend().deepest, WithinRel(0.25e9, 1e-9));
    }
    SECTION("held, it stays, and the change in the field shows as a change in depth") {
        settings.fabric.auto_range = false;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(composer.legend().mapping.floor == fitted.mapping.floor);
        CHECK(composer.legend().mapping.reference == fitted.mapping.reference);
        CHECK(composer.legend().mapping.depth_scale == fitted.mapping.depth_scale);
        CHECK(composer.legend().deepest_slowing != fitted.deepest_slowing);
        CHECK(composer.legend().deepest != fitted.deepest);

        // Zooming keeps the range and scales the depth with the view.
        camera.distance = 4.0e9;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(composer.legend().mapping.floor == fitted.mapping.floor);
        CHECK(composer.legend().mapping.reference == fitted.mapping.reference);
        CHECK_THAT(composer.legend().mapping.depth_scale, WithinRel(2.0 * fitted.mapping.depth_scale, 1e-12));

        // Released, it is fitted again.
        settings.fabric.auto_range = true;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(composer.legend().mapping.floor != fitted.mapping.floor);
    }
    SECTION("holding starts from the scale in use when it is turned on") {
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        const double floor_now = composer.legend().mapping.floor;
        settings.fabric.auto_range = false;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(composer.legend().mapping.floor == floor_now);
    }
}
