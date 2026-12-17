// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>

module stf.gfx;

import stf.core;

namespace stf::gfx {

Vec3 OrbitCamera::forward() const {
    // The eye sits at focus + distance * (cos p cos y, cos p sin y, sin p), in the axes of
    // the ground, and looks back.
    return -(ground * Vec3(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)));
}

Vec3 OrbitCamera::eye() const {
    return focus - distance * forward();
}

Vec3 OrbitCamera::right() const {
    // forward x pole, normalised, where that exists; and its limit where the camera looks
    // straight along the pole. Taken from the yaw alone, it never vanishes.
    return ground * Vec3(-std::sin(yaw), std::cos(yaw), 0.0);
}

Vec3 OrbitCamera::up() const {
    return right().cross(forward());
}

Mat3 OrbitCamera::view_rotation() const {
    Mat3 rotation;
    rotation.row(0) = right();
    rotation.row(1) = up();
    rotation.row(2) = -forward();
    return rotation;
}

double OrbitCamera::near_plane() const {
    if (orthographic) {
        return distance - orthographic_reach * distance;
    }
    return std::max(distance * 1.0e-4, 0.01);
}

double OrbitCamera::far_plane() const {
    return orthographic ? distance + orthographic_reach * distance : std::numeric_limits<double>::infinity();
}

Mat4 OrbitCamera::projection(double aspect) const {
    Mat4 matrix = Mat4::Zero();
    if (orthographic) {
        // Half the height of the picture is as many metres everywhere as it is at the focus
        // in perspective. Eye z is minus the distance in front of the eye.
        const double half_height = distance * std::tan(0.5 * vertical_fov);
        const double near = near_plane();
        const double far = far_plane();
        matrix(0, 0) = 1.0 / (aspect * half_height);
        matrix(1, 1) = 1.0 / half_height;
        matrix(2, 2) = 1.0 / (far - near); // depth = (far - range) / (far - near)
        matrix(2, 3) = far / (far - near);
        matrix(3, 3) = 1.0;
        return matrix;
    }
    const double f = 1.0 / std::tan(0.5 * vertical_fov);
    matrix(0, 0) = f / aspect;
    matrix(1, 1) = f;
    matrix(2, 3) = near_plane(); // clip z = near, clip w = -z: depth = near / range
    matrix(3, 2) = -1.0;
    return matrix;
}

double OrbitCamera::metres_per_pixel(double range, double viewport_height) const {
    return 2.0 * (orthographic ? distance : range) * std::tan(0.5 * vertical_fov) / viewport_height;
}

double OrbitCamera::depth_rule() const {
    return orthographic ? -distance / (far_plane() - near_plane()) : near_plane();
}

void OrbitCamera::orbit(double delta_yaw, double delta_pitch) {
    constexpr double two_pi = 6.283185307179586;
    yaw = std::remainder(yaw + delta_yaw, two_pi);
    pitch = std::clamp(pitch + delta_pitch, -pitch_limit, pitch_limit);
}

void OrbitCamera::pan(double right_metres, double up_metres) {
    focus += right_metres * right() + up_metres * up();
}

void OrbitCamera::zoom(double factor) {
    if (factor > 0.0) {
        distance = std::clamp(distance * factor, min_distance, max_distance);
    }
}

std::optional<ScreenPoint> project_to_screen(const OrbitCamera& camera, const Vec3& world, double width,
                                             double height) {
    const Vec3 in_eye_axes = camera.view_rotation() * (world - camera.eye());
    const double range = -in_eye_axes.z();
    if (range <= camera.near_plane() || range > camera.far_plane()) {
        return std::nullopt;
    }
    // Half the height of the picture, in metres, where the point is.
    const double half_height = (camera.orthographic ? camera.distance : range) * std::tan(0.5 * camera.vertical_fov);
    const double ndc_x = in_eye_axes.x() / (half_height * (width / height));
    const double ndc_y = in_eye_axes.y() / half_height;
    return ScreenPoint{.x = (0.5 + 0.5 * ndc_x) * width, .y = (0.5 - 0.5 * ndc_y) * height, .range = range};
}

Ray sight_line(const OrbitCamera& camera, double x, double y, double width, double height) {
    // Where the point is across the picture, in halves of the picture's height.
    const double tan_half = std::tan(0.5 * camera.vertical_fov);
    const double across = (2.0 * x / width - 1.0) * (width / height) * tan_half;
    const double upwards = (1.0 - 2.0 * y / height) * tan_half;
    if (camera.orthographic) {
        return {.origin = camera.eye() + camera.distance * (across * camera.right() + upwards * camera.up()),
                .direction = camera.forward()};
    }
    return {.origin = camera.eye(),
            .direction = (camera.forward() + across * camera.right() + upwards * camera.up()).normalized()};
}

Matrix4f to_gpu(const Mat4& matrix) {
    Matrix4f result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            result[static_cast<std::size_t>(4 * column + row)] = static_cast<float>(matrix(row, column));
        }
    }
    return result;
}

} // namespace stf::gfx
