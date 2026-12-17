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

#include <cmath>
#include <utility>

import stf.core;
import stf.gfx;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Mat3;
using stf::Mat4;
using stf::Vec3;
using stf::Vec4;
using stf::gfx::OrbitCamera;

namespace {

OrbitCamera some_camera() {
    OrbitCamera camera;
    camera.focus = Vec3(1.5e11, -3.0e10, 2.0e9);
    camera.distance = 4.0e8;
    camera.yaw = 1.1;
    camera.pitch = 0.4;
    return camera;
}

// Clip-space position of a world point, in doubles.
Vec4 clip(const OrbitCamera& camera, const Vec3& world, double aspect) {
    const Vec3 eye_axes = camera.view_rotation() * (world - camera.eye());
    return camera.projection(aspect) * Vec4(eye_axes.x(), eye_axes.y(), eye_axes.z(), 1.0);
}

} // namespace

TEST_CASE("the camera's axes are orthonormal and right-handed", "[gfx][camera]") {
    // Straight down and straight up included: the yaw says which way is up in the picture.
    for (const double yaw : {-2.5, 0.0, 0.6, 3.0}) {
        for (const double pitch : {-OrbitCamera::pitch_limit, -1.5, -0.3, 0.0, 0.5, 1.5, OrbitCamera::pitch_limit}) {
            OrbitCamera camera;
            camera.yaw = yaw;
            camera.pitch = pitch;
            const Vec3 r = camera.right();
            const Vec3 u = camera.up();
            const Vec3 f = camera.forward();
            CHECK_THAT(r.norm(), WithinAbs(1.0, 1e-14));
            CHECK_THAT(u.norm(), WithinAbs(1.0, 1e-14));
            CHECK_THAT(f.norm(), WithinAbs(1.0, 1e-14));
            CHECK_THAT(r.dot(u), WithinAbs(0.0, 1e-14));
            CHECK_THAT(r.dot(f), WithinAbs(0.0, 1e-14));
            CHECK_THAT(u.dot(f), WithinAbs(0.0, 1e-14));
            CHECK((r.cross(u) + f).norm() < 1e-14); // right x up points back at the viewer
            CHECK(u.z() >= 0.0);                    // north is up on the screen, or lies in it
            // The rotation takes those axes to x, y and -z.
            const Mat3 rotation = camera.view_rotation();
            CHECK((rotation * r - Vec3::UnitX()).norm() < 1e-14);
            CHECK((rotation * u - Vec3::UnitY()).norm() < 1e-14);
            CHECK((rotation * f + Vec3::UnitZ()).norm() < 1e-14);
            CHECK_THAT(rotation.determinant(), WithinAbs(1.0, 1e-14));
        }
    }
}

TEST_CASE("the camera's angles can be counted from another ground than the ecliptic", "[gfx][camera]") {
    // A ground tilted any way: a rotation about some axis by some angle.
    const Vec3 axis = Vec3(0.3, -0.8, 0.5).normalized();
    const Mat3 ground = Eigen::AngleAxisd(1.9, axis).toRotationMatrix();
    for (const double yaw : {-2.5, 0.0, 0.6}) {
        for (const double pitch : {-OrbitCamera::pitch_limit, -0.3, 0.0, 0.5, OrbitCamera::pitch_limit}) {
            CAPTURE(yaw, pitch);
            OrbitCamera level = some_camera();
            level.yaw = yaw;
            level.pitch = pitch;
            OrbitCamera tilted = level;
            tilted.ground = ground;
            // Everything about the camera is turned as the ground is: its axes,
            CHECK((tilted.forward() - ground * level.forward()).norm() < 1e-14);
            CHECK((tilted.right() - ground * level.right()).norm() < 1e-14);
            CHECK((tilted.up() - ground * level.up()).norm() < 1e-14);
            // its eye around the focus, which stays (to the rounding of coordinates as large as the focus's),
            CHECK((tilted.eye() - (level.focus + ground * (level.eye() - level.focus))).norm() <
                  1e-15 * level.focus.norm());
            CHECK_THAT((tilted.eye() - tilted.focus).norm(), WithinRel(level.distance, 1e-12));
            CHECK(tilted.focus == level.focus);
            // and so the picture of a thing that is turned about the focus with it is the same.
            const Vec3 thing(2.0e7, -6.0e7, 4.0e7);
            const auto seen_level = stf::gfx::project_to_screen(level, level.focus + thing, 800.0, 600.0);
            const auto seen_tilted = stf::gfx::project_to_screen(tilted, tilted.focus + ground * thing, 800.0, 600.0);
            REQUIRE((seen_level.has_value() && seen_tilted.has_value()));
            CHECK_THAT(seen_tilted->x, WithinAbs(seen_level->x, 1e-9));
            CHECK_THAT(seen_tilted->y, WithinAbs(seen_level->y, 1e-9));
            CHECK_THAT(seen_tilted->range, WithinRel(seen_level->range, 1e-13));
            // The axes stay orthonormal and right-handed.
            const Mat3 rotation = tilted.view_rotation();
            CHECK((rotation * rotation.transpose() - Mat3::Identity()).norm() < 1e-14);
            CHECK_THAT(rotation.determinant(), WithinAbs(1.0, 1e-14));
            // The pole of the ground is up in the picture, or lies in it.
            CHECK(tilted.up().dot(ground.col(2)) >= -1e-15);
        }
    }
    // From straight above the ground, the camera looks along its pole.
    OrbitCamera above;
    above.ground = ground;
    above.pitch = OrbitCamera::pitch_limit;
    CHECK((above.forward() + ground.col(2)).norm() < 1e-15);
    // The identity is the ecliptic: nothing changes.
    CHECK(OrbitCamera{}.ground == Mat3::Identity());
}

TEST_CASE("the eye is at the viewing distance from the focus, looking at it", "[gfx][camera]") {
    const OrbitCamera camera = some_camera();
    CHECK_THAT((camera.eye() - camera.focus).norm(), WithinRel(camera.distance, 1e-14));
    CHECK(((camera.focus - camera.eye()).normalized() - camera.forward()).norm() < 1e-12);

    OrbitCamera above;
    above.pitch = 0.5;
    CHECK(above.eye().z() > 0.0); // a positive pitch looks down from the north
    OrbitCamera along_x;
    along_x.yaw = 0.0;
    along_x.pitch = 0.0;
    along_x.distance = 7.0;
    CHECK((along_x.eye() - Vec3(7.0, 0.0, 0.0)).norm() < 1e-14);
}

TEST_CASE("the focus appears in the middle of the picture", "[gfx][camera]") {
    const OrbitCamera camera = some_camera();
    const auto point = stf::gfx::project_to_screen(camera, camera.focus, 1600.0, 900.0);
    REQUIRE(point.has_value());
    // The focus is 1.5e11 m from the origin and 4e8 m from the eye: this is double precision.
    CHECK_THAT(point->x, WithinAbs(800.0, 1e-4));
    CHECK_THAT(point->y, WithinAbs(450.0, 1e-4));
    CHECK_THAT(point->range, WithinRel(camera.distance, 1e-9));
}

TEST_CASE("right is right and up is up on the screen", "[gfx][camera]") {
    const OrbitCamera camera = some_camera();
    const double step = 0.1 * camera.distance;
    const auto centre = *stf::gfx::project_to_screen(camera, camera.focus, 1000.0, 1000.0);
    const auto to_the_right =
        *stf::gfx::project_to_screen(camera, camera.focus + step * camera.right(), 1000.0, 1000.0);
    const auto above = *stf::gfx::project_to_screen(camera, camera.focus + step * camera.up(), 1000.0, 1000.0);
    CHECK(to_the_right.x > centre.x + 10.0);
    CHECK_THAT(to_the_right.y, WithinAbs(centre.y, 1e-6));
    CHECK(above.y < centre.y - 10.0); // screen y grows downwards
    CHECK_THAT(above.x, WithinAbs(centre.x, 1e-6));

    // The size of things on screen follows from the field of view.
    const double pixel = camera.metres_per_pixel(camera.distance, 1000.0);
    CHECK_THAT(to_the_right.x - centre.x, WithinRel(step / pixel, 1e-9));
    CHECK_THAT(centre.y - above.y, WithinRel(step / pixel, 1e-9));
}

TEST_CASE("the edges of the field of view land on the edges of the picture", "[gfx][camera]") {
    OrbitCamera camera = some_camera();
    camera.vertical_fov = 0.9;
    const double half_height = camera.distance * std::tan(0.5 * camera.vertical_fov);
    const double aspect = 16.0 / 9.0;

    const Vec4 top = clip(camera, camera.focus + half_height * camera.up(), aspect);
    CHECK_THAT(top.y() / top.w(), WithinAbs(1.0, 1e-9));
    const Vec4 right_edge = clip(camera, camera.focus + aspect * half_height * camera.right(), aspect);
    CHECK_THAT(right_edge.x() / right_edge.w(), WithinAbs(1.0, 1e-9));
}

TEST_CASE("depth runs from 1 at the near plane to 0 at infinity", "[gfx][camera]") {
    const OrbitCamera camera = some_camera();
    const double near = camera.near_plane();
    CHECK(near > 0.0);
    CHECK(near < camera.distance);

    const auto depth_at = [&](double range) {
        const Vec4 c = clip(camera, camera.eye() + range * camera.forward(), 1.5);
        CHECK_THAT(c.w(), WithinRel(range, 1e-9));
        return c.z() / c.w();
    };
    CHECK_THAT(depth_at(near), WithinRel(1.0, 1e-9));
    CHECK_THAT(depth_at(camera.distance), WithinRel(near / camera.distance, 1e-9));
    // No far plane: something a light-year away is still in front of "infinity".
    const double light_year = 9.46e15;
    CHECK(depth_at(light_year) > 0.0);
    CHECK(depth_at(light_year) < depth_at(1.0e13));
    CHECK(depth_at(2.0 * near) > depth_at(3.0 * near)); // nearer is larger
}

TEST_CASE("points behind the camera are not on screen", "[gfx][camera]") {
    const OrbitCamera camera = some_camera();
    CHECK_FALSE(stf::gfx::project_to_screen(camera, camera.eye() - 1.0e6 * camera.forward(), 800.0, 600.0));
    CHECK_FALSE(stf::gfx::project_to_screen(camera, camera.eye(), 800.0, 600.0));
    // Off to the side but in front: returned, with coordinates outside the picture.
    const auto aside =
        stf::gfx::project_to_screen(camera, camera.focus + 10.0 * camera.distance * camera.right(), 800.0, 600.0);
    REQUIRE(aside.has_value());
    CHECK(aside->x > 800.0);
}

TEST_CASE("an orthographic picture has one scale, however far away things are", "[gfx][camera]") {
    OrbitCamera camera = some_camera();
    camera.orthographic = true;
    const double pixel = camera.metres_per_pixel(camera.distance, 1000.0);
    CHECK(camera.metres_per_pixel(0.01 * camera.distance, 1000.0) == pixel);
    CHECK(camera.metres_per_pixel(50.0 * camera.distance, 1000.0) == pixel);

    // The same step across the view is the same step in the picture at the focus, far beyond
    // it and behind the eye; and going away from the viewer moves nothing.
    const double step = 0.03 * camera.distance;
    for (const double away : {-3.0, -0.999, 0.0, 0.5, 40.0}) {
        CAPTURE(away);
        const Vec3 there = camera.focus + away * camera.distance * camera.forward();
        const auto centre = stf::gfx::project_to_screen(camera, there, 1600.0, 1000.0);
        const auto to_the_right = stf::gfx::project_to_screen(camera, there + step * camera.right(), 1600.0, 1000.0);
        const auto above = stf::gfx::project_to_screen(camera, there + step * camera.up(), 1600.0, 1000.0);
        REQUIRE(centre.has_value());
        REQUIRE(to_the_right.has_value());
        REQUIRE(above.has_value());
        CHECK_THAT(centre->x, WithinAbs(800.0, 1e-6));
        CHECK_THAT(centre->y, WithinAbs(500.0, 1e-6));
        CHECK_THAT(centre->range, WithinRel((1.0 + away) * camera.distance, 1e-9));
        CHECK_THAT(to_the_right->x - centre->x, WithinRel(step / pixel, 1e-9));
        CHECK_THAT(centre->y - above->y, WithinRel(step / pixel, 1e-9));
    }
}

TEST_CASE("what is as far away as the focus is the same size in both kinds of picture", "[gfx][camera]") {
    OrbitCamera perspective = some_camera();
    perspective.vertical_fov = 0.9;
    OrbitCamera orthographic = perspective;
    orthographic.orthographic = true;
    CHECK(orthographic.eye() == perspective.eye());
    CHECK(orthographic.metres_per_pixel(orthographic.distance, 700.0) ==
          perspective.metres_per_pixel(perspective.distance, 700.0));

    const double aspect = 16.0 / 9.0;
    const double half_height = perspective.distance * std::tan(0.5 * perspective.vertical_fov);
    for (const OrbitCamera& camera : {perspective, orthographic}) {
        CAPTURE(camera.orthographic);
        const Vec4 top = clip(camera, camera.focus + half_height * camera.up(), aspect);
        CHECK_THAT(top.y() / top.w(), WithinAbs(1.0, 1e-9));
        const Vec4 right_edge = clip(camera, camera.focus + aspect * half_height * camera.right(), aspect);
        CHECK_THAT(right_edge.x() / right_edge.w(), WithinAbs(1.0, 1e-9));
        // The projection matrix and project_to_screen say the same.
        const Vec3 somewhere = camera.focus + 0.3 * half_height * camera.right() - 0.2 * half_height * camera.up();
        const Vec4 c = clip(camera, somewhere, aspect);
        const auto at = stf::gfx::project_to_screen(camera, somewhere, 1600.0, 900.0);
        REQUIRE(at.has_value());
        CHECK_THAT(at->x, WithinAbs((0.5 + 0.5 * c.x() / c.w()) * 1600.0, 1e-6));
        CHECK_THAT(at->y, WithinAbs((0.5 - 0.5 * c.y() / c.w()) * 900.0, 1e-6));
    }
}

TEST_CASE("orthographic depth falls evenly from 1 at the near plane to 0 at the far one", "[gfx][camera]") {
    OrbitCamera camera = some_camera();
    camera.orthographic = true;
    const double near = camera.near_plane();
    const double far = camera.far_plane();
    // As far behind the focus as before it, the eye well inside.
    CHECK_THAT(near, WithinRel(camera.distance - OrbitCamera::orthographic_reach * camera.distance, 1e-12));
    CHECK_THAT(far, WithinRel(camera.distance + OrbitCamera::orthographic_reach * camera.distance, 1e-12));
    CHECK(near < 0.0);

    const auto depth_at = [&](double range) {
        const Vec4 c = clip(camera, camera.eye() + range * camera.forward(), 1.5);
        CHECK(c.w() == 1.0); // nothing is divided by the distance
        return c.z();
    };
    CHECK_THAT(depth_at(near), WithinAbs(1.0, 1e-12));
    CHECK_THAT(depth_at(far), WithinAbs(0.0, 1e-12));
    CHECK_THAT(depth_at(camera.distance), WithinAbs(0.5, 1e-12));
    CHECK(depth_at(0.0) > depth_at(camera.distance)); // nearer is larger
    // Evenly: the same step in distance is the same step in depth anywhere, and the rule that
    // shaders go by says how much a camera's distance makes.
    const double one_distance = depth_at(0.0) - depth_at(camera.distance);
    CHECK_THAT(depth_at(30.0 * camera.distance) - depth_at(31.0 * camera.distance), WithinRel(one_distance, 1e-9));
    CHECK_THAT(camera.depth_rule(), WithinRel(-one_distance, 1e-9));

    // In perspective the rule is the near distance, which depth is the ratio of.
    const OrbitCamera perspective = some_camera();
    CHECK(perspective.depth_rule() == perspective.near_plane());
    CHECK(perspective.depth_rule() > 0.0);
    CHECK(std::isinf(perspective.far_plane()));
}

TEST_CASE("an orthographic picture has a place for what is behind the eye, as far as it reaches", "[gfx][camera]") {
    OrbitCamera camera = some_camera();
    camera.orthographic = true;
    const Vec3 eye = camera.eye();
    CHECK(stf::gfx::project_to_screen(camera, eye, 800.0, 600.0).has_value());
    const auto behind = stf::gfx::project_to_screen(camera, eye - 1.0e6 * camera.forward(), 800.0, 600.0);
    REQUIRE(behind.has_value());
    CHECK(behind->range < 0.0);
    const double reach = OrbitCamera::orthographic_reach * camera.distance;
    CHECK(stf::gfx::project_to_screen(camera, camera.focus - 0.999 * reach * camera.forward(), 800.0, 600.0));
    CHECK_FALSE(stf::gfx::project_to_screen(camera, camera.focus - 1.001 * reach * camera.forward(), 800.0, 600.0));
    CHECK(stf::gfx::project_to_screen(camera, camera.focus + 0.999 * reach * camera.forward(), 800.0, 600.0));
    CHECK_FALSE(stf::gfx::project_to_screen(camera, camera.focus + 1.001 * reach * camera.forward(), 800.0, 600.0));
}

TEST_CASE("a line of sight passes through everything drawn at its pixel", "[gfx][camera]") {
    for (const bool orthographic : {false, true}) {
        OrbitCamera camera = some_camera();
        camera.orthographic = orthographic;
        for (const auto [x, y] :
             {std::pair{800.0, 450.0}, std::pair{0.0, 0.0}, std::pair{1234.5, 77.25}, std::pair{1600.0, 900.0}}) {
            CAPTURE(orthographic, x, y);
            const stf::gfx::Ray ray = stf::gfx::sight_line(camera, x, y, 1600.0, 900.0);
            CHECK_THAT(ray.direction.norm(), WithinAbs(1.0, 1e-14));
            CHECK(ray.direction.dot(camera.forward()) > 0.5);
            for (const double along : {0.3, 1.0, 7.0}) {
                const auto at = stf::gfx::project_to_screen(
                    camera, ray.origin + along * camera.distance * ray.direction, 1600.0, 900.0);
                REQUIRE(at.has_value());
                CHECK_THAT(at->x, WithinAbs(x, 1e-6));
                CHECK_THAT(at->y, WithinAbs(y, 1e-6));
            }
        }
        // Through the middle of the picture it is the line from the eye to the focus.
        const stf::gfx::Ray middle = stf::gfx::sight_line(camera, 800.0, 450.0, 1600.0, 900.0);
        CHECK((middle.origin - camera.eye()).norm() < 1e-6 * camera.distance);
        CHECK((middle.direction - camera.forward()).norm() < 1e-12);
        // In perspective every line starts at the eye; in an orthographic picture they are parallel.
        const stf::gfx::Ray corner = stf::gfx::sight_line(camera, 0.0, 0.0, 1600.0, 900.0);
        if (orthographic) {
            CHECK((corner.direction - camera.forward()).norm() < 1e-12);
            CHECK((corner.origin - camera.eye()).norm() > 0.1 * camera.distance);
            CHECK_THAT((corner.origin - camera.eye()).dot(camera.forward()), WithinAbs(0.0, 1e-6 * camera.distance));
        } else {
            CHECK(corner.origin == camera.eye());
            CHECK((corner.direction - camera.forward()).norm() > 0.1);
        }
    }
}

TEST_CASE("panning moves the focus across the view and nothing else", "[gfx][camera]") {
    OrbitCamera camera = some_camera();
    const OrbitCamera before = camera;
    camera.pan(3.0e7, -2.0e7);
    CHECK((camera.focus - (before.focus + 3.0e7 * before.right() - 2.0e7 * before.up())).norm() < 1e-3);
    CHECK_THAT((camera.focus - before.focus).dot(before.forward()), WithinAbs(0.0, 1e-3));
    CHECK(camera.distance == before.distance);
    CHECK(camera.yaw == before.yaw);
    CHECK(camera.pitch == before.pitch);
    CHECK((camera.eye() - before.eye() - (camera.focus - before.focus)).norm() < 1e-3); // the eye goes along
    // What was in the middle of the picture is now to the left and above it.
    const auto was_centre = stf::gfx::project_to_screen(camera, before.focus, 1000.0, 1000.0);
    REQUIRE(was_centre.has_value());
    CHECK(was_centre->x < 500.0);
    CHECK(was_centre->y < 500.0);
}

TEST_CASE("orbiting and zooming stay within limits", "[gfx][camera]") {
    OrbitCamera camera;
    camera.orbit(0.0, 10.0);
    CHECK(camera.pitch == OrbitCamera::pitch_limit);
    camera.orbit(0.0, -20.0);
    CHECK(camera.pitch == -OrbitCamera::pitch_limit);
    CHECK_THAT(OrbitCamera::pitch_limit, WithinAbs(std::acos(0.0), 1e-15)); // straight down is allowed
    camera.orbit(100.0, 0.0);
    CHECK(std::abs(camera.yaw) <= 3.1416);

    const Vec3 focus = camera.focus;
    camera.zoom(0.5);
    CHECK(camera.distance == 0.5e9);
    camera.zoom(1e-30);
    CHECK(camera.distance == OrbitCamera::min_distance);
    camera.zoom(1e40);
    CHECK(camera.distance == OrbitCamera::max_distance);
    camera.zoom(0.0); // ignored
    camera.zoom(-2.0);
    CHECK(camera.distance == OrbitCamera::max_distance);
    CHECK(camera.focus == focus);
}

TEST_CASE("matrices are handed to the GPU column by column", "[gfx][camera]") {
    Mat4 matrix;
    matrix << 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16;
    const stf::gfx::Matrix4f gpu = stf::gfx::to_gpu(matrix);
    CHECK(gpu[0] == 1.0F);
    CHECK(gpu[1] == 5.0F); // second row of the first column
    CHECK(gpu[4] == 2.0F);
    CHECK(gpu[12] == 4.0F);
    CHECK(gpu[15] == 16.0F);
}
