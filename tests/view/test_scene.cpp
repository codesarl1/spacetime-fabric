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
#include <string>
#include <utility>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Simulation;
using stf::Vec3;
using stf::gfx::SceneFrame;
using stf::view::SceneComposer;
using stf::view::ViewSettings;

namespace {

Simulation simulation_of(std::string_view key) {
    return Simulation(*stf::make_scenario(key));
}

Vec3 as_vec3(const std::array<float, 3>& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

constexpr std::uint32_t width = 1280;
constexpr std::uint32_t height = 720;

} // namespace

TEST_CASE("the default view follows the heaviest body", "[view]") {
    CHECK(stf::view::default_settings(*stf::make_scenario("earth-moon")).focus_body == 0);
    const stf::Scenario solar_system = *stf::make_scenario("solar-system");
    const ViewSettings settings = stf::view::default_settings(solar_system);
    REQUIRE(settings.focus_body >= 0);
    CHECK(solar_system.bodies[static_cast<std::size_t>(settings.focus_body)].key == "sun");

    CHECK(stf::view::find_body_index(solar_system, "moon") >= 0);
    CHECK(solar_system.bodies[static_cast<std::size_t>(stf::view::find_body_index(solar_system, "moon"))].name ==
          "Moon");
    CHECK(stf::view::find_body_index(solar_system, "vulcan") == stf::view::barycenter);
}

TEST_CASE("the camera looks at the focus body or at the barycentre", "[view]") {
    const stf::Scenario scenario = *stf::make_scenario("sun-earth-moon");
    ViewSettings settings;
    settings.focus_body = 1;
    CHECK(stf::view::focus_position(scenario.state, settings) == scenario.state.position[1]);
    settings.focus_body = stf::view::barycenter;
    CHECK(stf::view::focus_position(scenario.state, settings) == Vec3::Zero());
    settings.focus_body = 99; // no such body
    CHECK(stf::view::focus_position(scenario.state, settings) == Vec3::Zero());

    // Panned, it looks that far beside whatever it follows.
    settings.focus_offset = Vec3(1.0e8, -2.0e8, 3.0e7);
    CHECK(stf::view::focus_position(scenario.state, settings) == Vec3(1.0e8, -2.0e8, 3.0e7));
    settings.focus_body = 1;
    CHECK(stf::view::focus_position(scenario.state, settings) ==
          scenario.state.position[1] + Vec3(1.0e8, -2.0e8, 3.0e7));
}

TEST_CASE("the camera can be turned to the views of a technical drawing", "[view]") {
    using stf::view::Outlook;
    stf::gfx::OrbitCamera camera;
    camera.focus = Vec3(1.0e11, 2.0e10, -3.0e9);
    camera.distance = 4.0e9;
    camera.yaw = 2.0;
    camera.pitch = 0.3;
    const stf::gfx::OrbitCamera before = camera;
    const auto unchanged_otherwise = [&] {
        CHECK(camera.focus == before.focus);
        CHECK(camera.distance == before.distance);
        CHECK(camera.vertical_fov == before.vertical_fov);
    };

    stf::view::look_from(camera, Outlook::above);
    CHECK(camera.orthographic);
    CHECK((camera.forward() + Vec3::UnitZ()).norm() < 1e-12); // straight down on the plane
    CHECK(camera.yaw == 2.0);
    unchanged_otherwise();

    stf::view::look_from(camera, Outlook::side);
    CHECK(camera.orthographic);
    CHECK_THAT(camera.forward().z(), WithinAbs(0.0, 1e-15)); // along the plane: it is seen edge-on
    CHECK((camera.up() - Vec3::UnitZ()).norm() < 1e-12);
    CHECK(camera.yaw == 2.0);
    unchanged_otherwise();

    // Isometric: the three axes are equally long in the picture and equally far apart, and the
    // side looked from is the nearest of the four there are to the one looked from before.
    for (const double yaw : {2.0, -0.9, 0.1, -3.0, 1.5707963267948966}) {
        CAPTURE(yaw);
        camera.yaw = yaw;
        stf::view::look_from(camera, Outlook::isometric);
        CHECK(camera.orthographic);
        CHECK(std::abs(std::remainder(camera.yaw - yaw, 6.283185307179586)) <= 0.7853981633974484 + 1e-12);
        const double pixel = camera.metres_per_pixel(camera.distance, 1000.0);
        const auto centre = *stf::gfx::project_to_screen(camera, camera.focus, 1000.0, 1000.0);
        std::array<Vec3, 3> seen;
        for (int axis = 0; axis < 3; ++axis) {
            const Vec3 unit = Vec3::Unit(axis);
            const auto tip = *stf::gfx::project_to_screen(camera, camera.focus + 100.0 * pixel * unit, 1000.0, 1000.0);
            seen[static_cast<std::size_t>(axis)] = Vec3(tip.x - centre.x, tip.y - centre.y, 0.0);
            CHECK_THAT(seen[static_cast<std::size_t>(axis)].norm(), WithinRel(100.0 * std::sqrt(2.0 / 3.0), 1e-9));
        }
        // (Sixty degrees between the lines of the axes: 60 or 120 between their positive ends,
        // by the side looked from.)
        CHECK_THAT(std::abs(seen[0].dot(seen[1])) / seen[0].norm() / seen[1].norm(), WithinAbs(0.5, 1e-9));
        CHECK_THAT(std::abs(seen[1].dot(seen[2])) / seen[1].norm() / seen[2].norm(), WithinAbs(0.5, 1e-9));
        CHECK_THAT(seen[2].x(), WithinAbs(0.0, 1e-9)); // north is straight up in the picture
        CHECK(seen[2].y() < 0.0);
        unchanged_otherwise();
    }

    // And back to how a scenario is first seen.
    camera.yaw = 2.0;
    stf::view::look_from(camera, Outlook::oblique);
    CHECK_FALSE(camera.orthographic);
    CHECK_THAT(camera.pitch, WithinAbs(0.5236, 1e-12));
    CHECK(camera.yaw == 2.0);
    unchanged_otherwise();
}

TEST_CASE("panning moves the picture with the mouse", "[view]") {
    constexpr double tall = 800.0;
    constexpr double wide = 1200.0;
    stf::gfx::OrbitCamera camera;
    camera.focus = Vec3(1.0e11, 2.0e10, 0.0);
    camera.distance = 4.0e9;
    camera.yaw = 2.0;
    camera.pitch = 0.6;
    const double pixel = camera.metres_per_pixel(camera.distance, tall);

    SECTION("across the view, when there is no plane to stay in") {
        const Vec3 shift = stf::view::pan_shift(camera, 30.0, -12.0, tall);
        CHECK((shift - (-30.0 * pixel * camera.right() - 12.0 * pixel * camera.up())).norm() < 1e-6 * pixel);
        CHECK_THAT(shift.dot(camera.forward()), WithinAbs(0.0, 1e-6 * pixel));
        CHECK(stf::view::pan_shift(camera, 0.0, 0.0, tall) == Vec3::Zero());
    }
    SECTION("along a plane, what is under the mouse stays under it") {
        // In an orthographic picture exactly, wherever on the plane it is.
        camera.orthographic = true;
        for (const Vec3& normal :
             {Vec3(Vec3::UnitZ()), Vec3(Vec3(0.3, -0.2, 1.0).normalized()), Vec3(-Vec3::UnitZ())}) {
            for (const auto [dx, dy] : {std::pair{40.0, 0.0}, std::pair{0.0, 25.0}, std::pair{-17.0, -33.0}}) {
                CAPTURE(normal.x(), normal.z(), dx, dy);
                const Vec3 shift = stf::view::pan_shift(camera, dx, dy, tall, normal);
                CHECK_THAT(shift.dot(normal), WithinAbs(0.0, 1e-6 * pixel)); // the focus stays in the plane
                stf::gfx::OrbitCamera panned = camera;
                panned.focus += shift;
                for (const Vec3& on_plane : {camera.focus, Vec3(camera.focus + 1.0e9 * normal.cross(Vec3::UnitX()))}) {
                    const auto before = *stf::gfx::project_to_screen(camera, on_plane, wide, tall);
                    const auto after = *stf::gfx::project_to_screen(panned, on_plane, wide, tall);
                    CHECK_THAT(after.x - before.x, WithinAbs(dx, 1e-6));
                    CHECK_THAT(after.y - before.y, WithinAbs(dy, 1e-6));
                }
            }
        }
        // In perspective, for what is as far away as the focus, nearly: a drag changes the
        // distance to it a little.
        camera.orthographic = false;
        const Vec3 shift = stf::view::pan_shift(camera, 6.0, 4.0, tall, Vec3(Vec3::UnitZ()));
        stf::gfx::OrbitCamera panned = camera;
        panned.focus += shift;
        const auto after = *stf::gfx::project_to_screen(panned, camera.focus, wide, tall);
        CHECK_THAT(after.x - 0.5 * wide, WithinAbs(6.0, 0.05));
        CHECK_THAT(after.y - 0.5 * tall, WithinAbs(4.0, 0.05));
    }
    SECTION("seen from the ground, the plane goes by faster than the mouse, up to a limit") {
        // From 30 degrees up, a drag down the picture moves the focus twice as far along the ground.
        camera.pitch = 0.5235987755982988;
        const Vec3 at_thirty = stf::view::pan_shift(camera, 0.0, 10.0, tall, Vec3(Vec3::UnitZ()));
        CHECK_THAT(at_thirty.norm(), WithinRel(20.0 * pixel, 1e-9));
        CHECK_THAT(at_thirty.z(), WithinAbs(0.0, 1e-6 * pixel));
        // Edge-on there is no telling how far: five times the mouse's distance, and no more.
        for (const double pitch : {0.0, 0.01, -0.01, 0.1}) {
            CAPTURE(pitch);
            camera.pitch = pitch;
            const Vec3 shift = stf::view::pan_shift(camera, 0.0, 10.0, tall, Vec3(Vec3::UnitZ()));
            CHECK(std::isfinite(shift.norm()));
            CHECK_THAT(shift.norm(), WithinRel(50.0 * pixel, 1e-9));
            CHECK_THAT(shift.z(), WithinAbs(0.0, 1e-6 * pixel));
            // Sideways nothing is lost to the angle.
            const Vec3 sideways = stf::view::pan_shift(camera, 10.0, 0.0, tall, Vec3(Vec3::UnitZ()));
            CHECK((sideways + 10.0 * pixel * camera.right()).norm() < 1e-6 * pixel);
        }
        // Straight down on it, the plane's own directions are the picture's.
        camera.pitch = stf::gfx::OrbitCamera::pitch_limit;
        const Vec3 from_above = stf::view::pan_shift(camera, 10.0, -10.0, tall, Vec3(Vec3::UnitZ()));
        CHECK((from_above - (-10.0 * pixel * camera.right() - 10.0 * pixel * camera.up())).norm() < 1e-6 * pixel);
    }
}

TEST_CASE("framing a scenario puts every body in the picture", "[view]") {
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        CAPTURE(std::string(info.key));
        const Simulation simulation = simulation_of(info.key);
        const ViewSettings settings = stf::view::default_settings(simulation.scenario());
        // Asked for all of them, whatever the scenario's first view is of.
        const stf::gfx::OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
        CHECK(camera.focus == stf::view::focus_position(simulation.state(), settings));
        // With room to draw back five times as far before the camera's limit.
        CHECK(camera.distance <= stf::gfx::OrbitCamera::max_distance / 5.0);

        SceneFrame frame;
        SceneComposer composer;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        REQUIRE(composer.markers().size() == simulation.body_count());
        double farthest = 0.0;
        for (const stf::view::BodyMarker& marker : composer.markers()) {
            CAPTURE(marker.body);
            CHECK(marker.in_front);
            CHECK(marker.screen.x > 0.0);
            CHECK(marker.screen.x < width);
            CHECK(marker.screen.y > 0.0);
            CHECK(marker.screen.y < height);
            farthest = std::max(farthest, std::hypot(marker.screen.x - 0.5 * width, marker.screen.y - 0.5 * height));
        }
        // Not lost in the middle either: the outermost body is a good way towards the edge.
        // (Face on it would be at 0.4 of the height from the middle; straight ahead on the
        // ground, seen from 30 degrees above, at half that.)
        CHECK(farthest > 0.15 * height);
    }
}

TEST_CASE("the first view of a scenario with a far companion is of its close pair", "[view]") {
    // Alpha Centauri A and B are 35 au apart; Proxima is 13 000 au from them.
    const Simulation simulation = simulation_of("alpha-centauri");
    REQUIRE(simulation.scenario().framed == 2);
    const ViewSettings settings = stf::view::default_settings(simulation.scenario());
    const stf::gfx::OrbitCamera all = stf::view::frame_bodies(simulation.state(), settings);
    const stf::gfx::OrbitCamera pair =
        stf::view::frame_bodies(simulation.state(), settings, simulation.scenario().framed);
    CHECK(pair.focus == all.focus);
    CHECK(all.distance > 300.0 * pair.distance);
    // Asked to frame more bodies than there are, or all there are, it frames all.
    CHECK(stf::view::frame_bodies(simulation.state(), settings, 3).distance == all.distance);
    CHECK(stf::view::frame_bodies(simulation.state(), settings, 7).distance == all.distance);

    SceneFrame frame;
    SceneComposer composer;
    composer.compose(simulation, simulation.state(), 0.0, pair, settings, width, height, frame);
    REQUIRE(composer.markers().size() == 3);
    for (const std::size_t body : {0U, 1U}) {
        const stf::view::BodyMarker& marker = composer.markers()[body];
        CHECK(marker.in_front);
        CHECK(marker.screen.x > 0.0);
        CHECK(marker.screen.x < width);
        CHECK(marker.screen.y > 0.0);
        CHECK(marker.screen.y < height);
    }
    // B is a good way from A, which is in the middle; Proxima is not in the picture. (In
    // perspective what is far away on the sheet is near the horizon, not far across the screen.)
    const stf::view::BodyMarker& b = composer.markers()[1];
    CHECK(std::hypot(b.screen.x - 0.5 * width, b.screen.y - 0.5 * height) > 0.15 * height);
    const stf::view::BodyMarker& proxima = composer.markers()[2];
    const bool in_the_picture = proxima.in_front && proxima.screen.x > 0.0 && proxima.screen.x < width &&
                                proxima.screen.y > 0.0 && proxima.screen.y < height;
    CHECK_FALSE(in_the_picture);

    // A session starts with that view, and "frame all" shows the three.
    stf::view::Session session(*stf::make_scenario("alpha-centauri"));
    CHECK(session.camera().distance == pair.distance);
    session.frame_all();
    CHECK(session.camera().distance == all.distance);

    // Carried on with another set of bodies, it is seen as it is when loaded: the close pair
    // again, not the comet a hundred astronomical units out, nor Proxima.
    stf::Scenario with_a_comet = session.simulation().scenario();
    stf::add_body(with_a_comet, {.key = "comet", .name = "Comet"},
                  {.position = Vec3(0.0, 100.0 * stf::constants::au, 0.0), .velocity = Vec3::Zero()}, 0);
    REQUIRE(with_a_comet.framed == 2);
    session.change(with_a_comet);
    REQUIRE(session.simulation().body_count() == 4);
    CHECK(session.camera().distance == pair.distance);
}

TEST_CASE("a lone body is framed at a sensible distance", "[view]") {
    stf::State state;
    state.add(Vec3(1.0e11, 0.0, 0.0), Vec3::Zero());
    const stf::gfx::OrbitCamera camera = stf::view::frame_bodies(state, ViewSettings{});
    CHECK(camera.distance > 1.0e6);
    CHECK(camera.distance < 1.0e9);
    CHECK(camera.focus == Vec3(1.0e11, 0.0, 0.0));
}

TEST_CASE("bodies far apart are framed no farther than the camera goes", "[view]") {
    // A system of one's own, a thousand light-years across: the camera stops at its limit.
    stf::State state;
    state.add(Vec3::Zero(), Vec3::Zero());
    state.add(Vec3(1.0e3 * stf::constants::light_year, 0.0, 0.0), Vec3::Zero());
    const stf::gfx::OrbitCamera camera = stf::view::frame_bodies(state, ViewSettings{});
    CHECK(camera.distance == stf::gfx::OrbitCamera::max_distance);
}

TEST_CASE("bodies are drawn at their true size, or as markers when that is too small to see", "[view]") {
    const Simulation simulation = simulation_of("earth-moon");
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.show_trails = false;
    settings.fabric.form = stf::view::FabricForm::none; // bodies where they are; on the sheet: see test_fabric.cpp
    stf::gfx::OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
    SceneFrame frame;
    SceneComposer composer;

    SECTION("from far away the Moon is a marker and the Earth is not") {
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        REQUIRE(frame.spheres.size() == 2);
        const double earth_radius = simulation.bodies()[0].radius;
        const double moon_radius = simulation.bodies()[1].radius;
        const double pixel = camera.metres_per_pixel(camera.distance, height);
        INFO("one pixel is " << pixel / 1000.0 << " km at the Earth");

        // The Earth (6371 km) covers a few pixels at this distance; the Moon (1737 km) would not.
        CHECK_FALSE(composer.markers()[0].is_marker);
        CHECK_THAT(double{frame.spheres[0].radius}, WithinRel(earth_radius, 1e-6));
        CHECK_THAT(composer.markers()[0].radius_pixels, WithinRel(earth_radius / pixel, 1e-6));
        CHECK(composer.markers()[1].is_marker);
        CHECK(double{frame.spheres[1].radius} > moon_radius);
        CHECK_THAT(composer.markers()[1].radius_pixels, WithinRel(settings.min_body_pixels, 1e-9));

        // The focus body is in the middle of the picture.
        CHECK_THAT(composer.markers()[0].screen.x, WithinAbs(0.5 * width, 1e-6));
        CHECK_THAT(composer.markers()[0].screen.y, WithinAbs(0.5 * height, 1e-6));
        // Colours come from the catalogue.
        CHECK(frame.spheres[1].color[0] == simulation.bodies()[1].color[0]);
        CHECK(frame.spheres[1].color[3] == 1.0F);
    }
    SECTION("the scale factor enlarges bodies, not the distances between them") {
        settings.body_scale = 10.0;
        settings.min_body_pixels = 0.0;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK_THAT(double{frame.spheres[0].radius}, WithinRel(10.0 * simulation.bodies()[0].radius, 1e-6));
        CHECK_THAT(double{frame.spheres[1].radius}, WithinRel(10.0 * simulation.bodies()[1].radius, 1e-6));
        const Vec3 separation = as_vec3(frame.spheres[1].center) - as_vec3(frame.spheres[0].center);
        const Vec3 true_separation = simulation.state().position[1] - simulation.state().position[0];
        CHECK((separation - true_separation).norm() < 1.0e-6 * true_separation.norm());
    }
    SECTION("close up, nothing is a marker") {
        settings.focus_body = 1;
        camera.focus = simulation.state().position[1];
        camera.distance = 2.0e7;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK_FALSE(composer.markers()[1].is_marker);
        CHECK(composer.markers()[1].radius_pixels > 50.0);
    }
    SECTION("a body behind the camera is reported as such") {
        camera.focus = simulation.state().position[1] * 2.0; // beyond the Moon, looking outwards
        camera.yaw = std::atan2(-camera.focus.y(), -camera.focus.x());
        camera.pitch = 0.0;
        camera.distance = 1.0e6;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK_FALSE(composer.markers()[0].in_front);
        CHECK_FALSE(composer.markers()[1].in_front);
    }
}

TEST_CASE("the Sun lights the scene and glows; without it bodies are lit from the camera", "[view]") {
    SceneFrame frame;
    SceneComposer composer;

    const Simulation with_sun = simulation_of("sun-earth-moon");
    ViewSettings settings = stf::view::default_settings(with_sun.scenario());
    stf::gfx::OrbitCamera camera = stf::view::frame_bodies(with_sun.state(), settings);
    composer.compose(with_sun, with_sun.state(), 0.0, camera, settings, width, height, frame);
    CHECK(frame.light[3] == 1.0F);
    const Vec3 light = as_vec3({frame.light[0], frame.light[1], frame.light[2]});
    CHECK((light - as_vec3(frame.spheres[0].center)).norm() < 1e-6 * light.norm()); // at the Sun
    CHECK(frame.spheres[0].emissive == 1.0F);
    CHECK(frame.spheres[1].emissive == 0.0F);
    CHECK(frame.spheres[2].emissive == 0.0F);

    const Simulation without_sun = simulation_of("earth-moon");
    settings = stf::view::default_settings(without_sun.scenario());
    camera = stf::view::frame_bodies(without_sun.state(), settings);
    composer.compose(without_sun, without_sun.state(), 0.0, camera, settings, width, height, frame);
    CHECK(frame.light[3] == 0.0F);
    CHECK(frame.spheres[0].emissive == 0.0F);
}

TEST_CASE("stars and neutron stars glow, the heaviest of them lights the rest, and black holes are black",
          "[view][systems]") {
    SceneFrame frame;
    SceneComposer composer;
    const auto compose = [&](std::string_view key) {
        const Simulation simulation = simulation_of(key);
        const ViewSettings settings = stf::view::default_settings(simulation.scenario());
        const stf::gfx::OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        return simulation;
    };
    const auto is_black = [](const stf::gfx::SphereInstance& sphere) {
        return sphere.color[0] == 0.0F && sphere.color[1] == 0.0F && sphere.color[2] == 0.0F && sphere.color[3] == 1.0F;
    };
    const auto light_at = [&](std::size_t body) {
        const Vec3 light = as_vec3({frame.light[0], frame.light[1], frame.light[2]});
        return frame.light[3] == 1.0F && (light - as_vec3(frame.spheres[body].center)).norm() < 1e-6 * light.norm();
    };

    SECTION("a black hole and its star: the star is the light") {
        const Simulation simulation = compose("gaia-bh1");
        const std::size_t hole = simulation.bodies()[0].kind == stf::BodyKind::black_hole ? 0 : 1;
        const std::size_t star = 1 - hole;
        REQUIRE(simulation.bodies()[hole].kind == stf::BodyKind::black_hole);
        REQUIRE(simulation.bodies()[star].kind == stf::BodyKind::star);
        REQUIRE(simulation.scenario().gm[hole] > simulation.scenario().gm[star]); // the heavier is not the light
        CHECK(is_black(frame.spheres[hole]));
        CHECK(frame.spheres[hole].emissive == 0.0F);
        CHECK_FALSE(is_black(frame.spheres[star]));
        CHECK(frame.spheres[star].emissive == 1.0F);
        CHECK(light_at(star));
        // Its marker and its trail keep a colour that shows on the dark sheet.
        const stf::BodyInfo& info = simulation.bodies()[hole];
        CHECK(info.color[0] + info.color[1] + info.color[2] > 1.0F);
    }
    SECTION("two black holes: nothing shines, and they are lit from the camera") {
        compose("oj-287");
        CHECK(frame.light[3] == 0.0F);
        CHECK(is_black(frame.spheres[0]));
        CHECK(is_black(frame.spheres[1]));
        CHECK(frame.spheres[0].emissive == 0.0F);
    }
    SECTION("two neutron stars: both glow") {
        const Simulation simulation = compose("double-pulsar");
        REQUIRE(simulation.bodies()[0].kind == stf::BodyKind::neutron_star);
        CHECK(frame.spheres[0].emissive == 1.0F);
        CHECK(frame.spheres[1].emissive == 1.0F);
        const std::size_t heavier = simulation.scenario().gm[0] >= simulation.scenario().gm[1] ? 0 : 1;
        CHECK(light_at(heavier));
        CHECK_FALSE(light_at(1 - heavier));
    }
    SECTION("three stars: all glow, the heaviest is the light; planets do not glow") {
        const Simulation stars = compose("alpha-centauri");
        CHECK(frame.spheres[0].emissive == 1.0F);
        CHECK(frame.spheres[1].emissive == 1.0F);
        CHECK(frame.spheres[2].emissive == 1.0F);
        REQUIRE(stars.scenario().gm[0] > stars.scenario().gm[1]);
        CHECK(light_at(0));
        // The heaviest, not the first: with B made three times as heavy, B is the light.
        stf::Scenario heavier_b = stars.scenario();
        stf::set_gm(heavier_b, 1, 3.0 * heavier_b.gm[1]);
        const Simulation changed(heavier_b);
        const ViewSettings settings = stf::view::default_settings(heavier_b);
        composer.compose(changed, changed.state(), 0.0, stf::view::frame_bodies(changed.state(), settings), settings,
                         width, height, frame);
        CHECK(light_at(1));
        CHECK_FALSE(light_at(0));
        const Simulation planets = compose("proxima");
        CHECK(frame.spheres[0].emissive == 1.0F);
        CHECK(frame.spheres[1].emissive == 0.0F);
        CHECK(frame.spheres[2].emissive == 0.0F);
        CHECK(light_at(0));
    }
    SECTION("a white dwarf glows too") {
        stf::Scenario scenario = *stf::make_scenario("earth-moon");
        scenario.bodies[1].kind = stf::BodyKind::white_dwarf;
        const Simulation simulation(scenario);
        const ViewSettings settings = stf::view::default_settings(scenario);
        composer.compose(simulation, simulation.state(), 0.0, stf::view::frame_bodies(simulation.state(), settings),
                         settings, width, height, frame);
        CHECK(frame.spheres[0].emissive == 0.0F);
        CHECK(frame.spheres[1].emissive == 1.0F);
        CHECK(light_at(1));
    }
}

TEST_CASE("trails lead up to each body", "[view][trails]") {
    Simulation simulation = simulation_of("earth-moon");
    simulation.configure_history(4096, 1);
    for (int i = 0; i < 200; ++i) {
        simulation.step();
    }
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    // trails where the bodies went; on the sheet: see test_fabric.cpp
    settings.fabric.form = stf::view::FabricForm::none;
    settings.trail_fade = 0.25F;
    settings.line_width = 2.5F;
    stf::gfx::OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
    SceneFrame frame;
    SceneComposer composer;

    SECTION("in the barycentric frame every body has one") {
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(frame.line_width == 2.5F);
        REQUIRE(frame.line_strips.size() == 2);
        const std::size_t samples = simulation.history().size(); // the start and 200 steps
        REQUIRE(samples == 201);
        for (std::size_t body = 0; body < 2; ++body) {
            const stf::gfx::LineStrip& strip = frame.line_strips[body];
            REQUIRE(strip.count == samples + 1);
            // The trail ends at the body, and starts where the body started.
            const Vec3 end = as_vec3(frame.line_points[strip.first + strip.count - 1].position);
            CHECK((end - as_vec3(frame.spheres[body].center)).norm() < 1.0);
            const Vec3 start = as_vec3(frame.line_points[strip.first].position);
            const Vec3 expected_start = simulation.scenario().state.position[body] - camera.eye();
            CHECK((start - expected_start).norm() < 1.0e-6 * expected_start.norm());
            // Faded at the old end, full at the new end, in the body's colour.
            CHECK((frame.line_points[strip.first].color >> 24U) == 64);
            CHECK((frame.line_points[strip.first + strip.count - 1].color >> 24U) == 255);
            CHECK((frame.line_points[strip.first].color & 0xFFU) ==
                  static_cast<std::uint32_t>(std::lround(simulation.bodies()[body].color[0] * 255.0F)));
        }
    }
    SECTION("relative to the Earth, the Moon's trail is its orbit around the Earth") {
        settings.trail_frame = 0;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        REQUIRE(frame.line_strips.size() == 1); // the Earth has no trail relative to itself
        const stf::gfx::LineStrip& strip = frame.line_strips[0];
        const Vec3 earth = as_vec3(frame.spheres[0].center);
        double nearest = 1.0e30;
        double farthest = 0.0;
        for (std::uint32_t i = 0; i < strip.count; ++i) {
            const double r = (as_vec3(frame.line_points[strip.first + i].position) - earth).norm();
            nearest = std::min(nearest, r);
            farthest = std::max(farthest, r);
        }
        INFO("the Moon's trail is between " << nearest / 1e3 << " and " << farthest / 1e3 << " km from the Earth");
        CHECK(nearest > 3.5e8);  // perigee is about 363 000 km
        CHECK(farthest < 4.1e8); // apogee about 405 000 km
        const Vec3 end = as_vec3(frame.line_points[strip.first + strip.count - 1].position);
        CHECK((end - as_vec3(frame.spheres[1].center)).norm() < 100.0);
    }
    SECTION("the trail stops at the time displayed, not at the time computed") {
        // What is displayed lies between the last two steps.
        const double display_time = 0.5 * (simulation.previous_time() + simulation.time());
        stf::State shown;
        simulation.interpolate(display_time, shown);
        composer.compose(simulation, shown, display_time, camera, settings, width, height, frame);
        const stf::gfx::LineStrip& moon = frame.line_strips[1];
        CHECK(moon.count == simulation.history().size()); // the newest sample is left out, the present added
        const Vec3 end = as_vec3(frame.line_points[moon.first + moon.count - 1].position);
        CHECK((end - (shown.position[1] - camera.eye())).norm() < 1.0e-6 * camera.distance);
        // No hook at the end: the last two segments point the same way.
        const Vec3 before = as_vec3(frame.line_points[moon.first + moon.count - 2].position);
        const Vec3 earlier = as_vec3(frame.line_points[moon.first + moon.count - 3].position);
        CHECK((end - before).dot(before - earlier) > 0.0);
    }
    SECTION("running backwards, the trail likewise stops at the time displayed") {
        for (int i = 0; i < 50; ++i) {
            simulation.step(-1);
        }
        const double display_time = 0.5 * (simulation.previous_time() + simulation.time());
        stf::State shown;
        simulation.interpolate(display_time, shown);
        composer.compose(simulation, shown, display_time, camera, settings, width, height, frame);
        const stf::gfx::LineStrip& moon = frame.line_strips[1];
        const Vec3 end = as_vec3(frame.line_points[moon.first + moon.count - 1].position);
        const Vec3 before = as_vec3(frame.line_points[moon.first + moon.count - 2].position);
        const Vec3 earlier = as_vec3(frame.line_points[moon.first + moon.count - 3].position);
        CHECK((end - before).dot(before - earlier) > 0.0);
    }
    SECTION("trails can be switched off") {
        settings.show_trails = false;
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, width, height, frame);
        CHECK(frame.line_strips.empty());
        CHECK(frame.line_points.empty());
        CHECK(frame.spheres.size() == 2);
    }
}

TEST_CASE("a simulation that has not moved has trails of no length", "[view][trails]") {
    const Simulation simulation = simulation_of("sun-earth-moon");
    const ViewSettings settings = stf::view::default_settings(simulation.scenario());
    SceneFrame frame;
    SceneComposer composer;
    composer.compose(simulation, simulation.state(), 0.0, stf::view::frame_bodies(simulation.state(), settings),
                     settings, width, height, frame);
    // The starting sample and the present position coincide: two points, drawn as nothing.
    REQUIRE(frame.line_strips.size() == 3);
    CHECK(frame.line_strips[0].count == 2);
}
