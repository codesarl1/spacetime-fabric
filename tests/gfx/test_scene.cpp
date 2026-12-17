// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <cmath>
#include <cstddef>
#include <cstdint>

import stf.core;
import stf.gfx;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::gfx::Color;
using stf::gfx::OrbitCamera;
using stf::gfx::SceneBuilder;
using stf::gfx::SceneFrame;

namespace {

// A camera near the Earth's distance from the origin, looking at a point 20 000 km away.
OrbitCamera far_from_the_origin() {
    OrbitCamera camera;
    camera.focus = Vec3(1.4959787e11, 2.5e10, -3.0e7);
    camera.distance = 2.0e7;
    return camera;
}

} // namespace

TEST_CASE("colours pack into four bytes, red first", "[gfx][scene]") {
    CHECK(Color{1.0F, 0.0F, 0.0F, 1.0F}.packed() == 0xFF0000FFU);
    CHECK(Color{0.0F, 1.0F, 0.0F, 0.0F}.packed() == 0x0000FF00U);
    CHECK(Color{0.0F, 0.0F, 1.0F, 0.5F}.packed() == 0x80FF0000U);
    CHECK(Color{2.0F, -1.0F, 0.2F, 1.0F}.packed() == 0xFF3300FFU); // out-of-range values are clamped
    CHECK(Color{}.with_alpha(0.25F).a == 0.25F);
}

TEST_CASE("starting a frame sets it up for the camera and clears the previous one", "[gfx][scene]") {
    SceneFrame frame;
    frame.spheres.resize(3);
    frame.line_points.resize(5);
    frame.line_strips.resize(2);
    frame.light = {1.0F, 2.0F, 3.0F, 1.0F};

    const OrbitCamera camera = far_from_the_origin();
    const SceneBuilder builder(frame, camera, 1280, 720);
    CHECK(frame.width == 1280);
    CHECK(frame.height == 720);
    CHECK(frame.spheres.empty());
    CHECK(frame.line_points.empty());
    CHECK(frame.line_strips.empty());
    CHECK(frame.light[3] == 0.0F); // no light until one is set
    CHECK(frame.view_rotation == stf::gfx::to_gpu([&] {
              stf::Mat4 rotation = stf::Mat4::Identity();
              rotation.block<3, 3>(0, 0) = camera.view_rotation();
              return rotation;
          }()));
    CHECK(frame.projection == stf::gfx::to_gpu(camera.projection(1280.0 / 720.0)));
    CHECK(frame.depth_rule == static_cast<float>(camera.near_plane())); // perspective: positive
    CHECK(frame.depth_rule > 0.0F);
    CHECK(frame.view_rotation[15] == 1.0F);
    CHECK(frame.view_rotation[12] == 0.0F); // no translation: positions are relative to the eye

    SceneFrame empty;
    const SceneBuilder tiny(empty, camera, 0, 0);
    CHECK(empty.width == 1); // never a picture without pixels
    CHECK(empty.height == 1);
}

// The reason positions are made relative to the eye before they become floats: a float holds
// 1.5e11 m only to the nearest 16 km, but the 2e7 m between the eye and its subject to 2 m.
TEST_CASE("positions far from the origin keep their precision near the camera", "[gfx][scene]") {
    SceneFrame frame;
    const OrbitCamera camera = far_from_the_origin();
    SceneBuilder builder(frame, camera, 800, 600);

    const Vec3 body = camera.focus + Vec3(1234.5, -987.25, 4321.0); // a few km from the focus
    builder.add_sphere(body, 100.0, Color{}, false);
    REQUIRE(frame.spheres.size() == 1);

    const Vec3 exact = body - camera.eye();
    const auto& stored = frame.spheres[0].center;
    const Vec3 as_stored(double{stored[0]}, double{stored[1]}, double{stored[2]});
    INFO("error of the eye-relative position: " << (as_stored - exact).norm() << " m");
    CHECK((as_stored - exact).norm() < 2.0);

    // Converting the absolute position to floats instead would be off by kilometres.
    const Vec3 naive(double{static_cast<float>(body.x())}, double{static_cast<float>(body.y())},
                     double{static_cast<float>(body.z())});
    CHECK((naive - body).norm() > 1000.0);

    CHECK(frame.spheres[0].radius == 100.0F);
    CHECK(frame.spheres[0].emissive == 0.0F);
}

TEST_CASE("small bodies are drawn as markers of a minimum size", "[gfx][scene]") {
    SceneFrame frame;
    const OrbitCamera camera = far_from_the_origin();
    SceneBuilder builder(frame, camera, 800, 600);
    const double pixel = camera.metres_per_pixel(camera.distance, 600.0);

    // Much smaller than a pixel: enlarged to the requested three pixels.
    const double marker = builder.add_sphere(camera.focus, 0.01 * pixel, Color{1.0F, 0.5F, 0.25F, 1.0F}, true, 3.0);
    CHECK_THAT(marker, WithinRel(3.0 * pixel, 1e-12));
    CHECK_THAT(double{frame.spheres[0].radius}, WithinRel(3.0 * pixel, 1e-6));
    CHECK(frame.spheres[0].emissive == 1.0F);
    CHECK(frame.spheres[0].color[1] == 0.5F);

    // Already larger: left at its true size.
    CHECK(builder.add_sphere(camera.focus, 50.0 * pixel, Color{}, false, 3.0) == 50.0 * pixel);
    // No minimum asked for: true size, however small.
    CHECK(builder.add_sphere(camera.focus, 0.01 * pixel, Color{}, false) == 0.01 * pixel);
    // The marker of a body twice as far away is twice as large in metres.
    const Vec3 twice_as_far = camera.eye() + 2.0 * camera.distance * camera.forward();
    CHECK_THAT(builder.add_sphere(twice_as_far, 1.0, Color{}, false, 3.0), WithinRel(6.0 * pixel, 1e-9));
    // What counts is the distance along the line of sight: off to the side at the same depth,
    // the marker is the same size in metres, and so the same size in the picture.
    const Vec3 aside = camera.focus + 0.4 * camera.distance * camera.right();
    CHECK_THAT(builder.add_sphere(aside, 1.0, Color{}, false, 3.0), WithinRel(3.0 * pixel, 1e-9));
    // Behind the camera nothing is visible, so nothing is enlarged.
    CHECK(builder.add_sphere(camera.eye() - camera.distance * camera.forward(), 1.0, Color{}, false, 3.0) == 1.0);
    CHECK(frame.spheres.size() == 6);
}

TEST_CASE("an orthographic camera gives the frame its projection and its rule for depth", "[gfx][scene]") {
    SceneFrame frame;
    OrbitCamera camera = far_from_the_origin();
    camera.orthographic = true;
    SceneBuilder builder(frame, camera, 800, 600);
    CHECK(frame.projection == stf::gfx::to_gpu(camera.projection(800.0 / 600.0)));
    CHECK(frame.projection[15] == 1.0F); // w is 1: nothing is divided by the distance
    CHECK(frame.depth_rule == static_cast<float>(camera.depth_rule()));
    CHECK(frame.depth_rule < 0.0F);
    CHECK_THAT(double{frame.depth_rule}, WithinRel(-0.5 / OrbitCamera::orthographic_reach, 1e-6));

    // Markers are the same size in metres wherever they are, behind the eye too: the scale
    // of the picture is the same everywhere.
    const double pixel = camera.metres_per_pixel(camera.distance, 600.0);
    CHECK_THAT(builder.add_sphere(camera.focus, 1.0, Color{}, false, 3.0), WithinRel(3.0 * pixel, 1e-12));
    const Vec3 twice_as_far = camera.eye() + 2.0 * camera.distance * camera.forward();
    CHECK_THAT(builder.add_sphere(twice_as_far, 1.0, Color{}, false, 3.0), WithinRel(3.0 * pixel, 1e-12));
    const Vec3 behind = camera.eye() - camera.distance * camera.forward();
    CHECK_THAT(builder.add_sphere(behind, 1.0, Color{}, false, 3.0), WithinRel(3.0 * pixel, 1e-12));
    // Positions are relative to the eye as ever.
    const Vec3 exact = twice_as_far - camera.eye();
    CHECK_THAT(double{frame.spheres[1].center[0]}, WithinRel(exact.x(), 1e-6));
}

TEST_CASE("the light is given relative to the eye", "[gfx][scene]") {
    SceneFrame frame;
    const OrbitCamera camera = far_from_the_origin();
    SceneBuilder builder(frame, camera, 800, 600);
    builder.set_light(Vec3::Zero()); // the Sun at the origin
    const Vec3 expected = -camera.eye();
    CHECK_THAT(double{frame.light[0]}, WithinRel(expected.x(), 1e-6));
    CHECK_THAT(double{frame.light[1]}, WithinRel(expected.y(), 1e-6));
    CHECK(frame.light[3] == 1.0F);
}

TEST_CASE("polylines become strips of eye-relative points that fade with age", "[gfx][scene]") {
    SceneFrame frame;
    const OrbitCamera camera = far_from_the_origin();
    SceneBuilder builder(frame, camera, 800, 600);

    stf::Vec3Array points(5);
    for (std::size_t i = 0; i < 5; ++i) {
        points.set(i, Vec3(1000.0 * static_cast<double>(i), 0.0, 0.0));
    }
    // Positions relative to the focus, as a trail relative to a body is.
    builder.add_polyline(points.view(), 5, camera.focus, Color{1.0F, 1.0F, 1.0F, 0.8F}, 0.25F);
    builder.add_polyline(points.view(), 3, Vec3::Zero(), Color{0.0F, 1.0F, 0.0F, 1.0F});

    REQUIRE(frame.line_strips.size() == 2);
    CHECK(frame.line_strips[0].first == 0);
    CHECK(frame.line_strips[0].count == 5);
    CHECK(frame.line_strips[1].first == 5);
    CHECK(frame.line_strips[1].count == 3);
    REQUIRE(frame.line_points.size() == 8);

    // First point: the focus, which is `distance` in front of the eye.
    const auto& first = frame.line_points[0].position;
    const Vec3 expected = camera.focus - camera.eye();
    CHECK_THAT(double{first[0]}, WithinAbs(expected.x(), 2.0));
    CHECK_THAT(double{first[1]}, WithinAbs(expected.y(), 2.0));
    CHECK_THAT(double{first[2]}, WithinAbs(expected.z(), 2.0));
    CHECK_THAT(double{frame.line_points[4].position[0]} - double{first[0]}, WithinAbs(4000.0, 4.0));

    // Opacity rises from a quarter of 0.8 at the oldest point to 0.8 at the newest.
    const auto alpha = [&](std::size_t i) { return frame.line_points[i].color >> 24U; };
    CHECK(alpha(0) == 51);  // 0.2 * 255
    CHECK(alpha(4) == 204); // 0.8 * 255
    CHECK(alpha(1) < alpha(2));
    CHECK(alpha(5) == 255); // the second line does not fade
    CHECK((frame.line_points[5].color & 0x00FFFFFFU) == 0x0000FF00U);

    // Lines of fewer than two points are nothing.
    builder.add_polyline(points.view(), 1, Vec3::Zero(), Color{});
    builder.add_polyline(points.view(), 0, Vec3::Zero(), Color{});
    CHECK(frame.line_strips.size() == 2);
    // More points asked for than there are: what there is.
    builder.add_polyline(points.view(), 99, Vec3::Zero(), Color{});
    CHECK(frame.line_strips[2].count == 5);
}
