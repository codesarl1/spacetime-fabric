// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

// Arithmetic on the Eigen-backed types needs Eigen's own header as well as the module import.
#include <Eigen/Core>
#include <Eigen/Geometry>

import stf.core;

using Catch::Matchers::WithinAbs;

TEST_CASE("vector types exported by the module behave as Eigen vectors", "[core][types]") {
    const stf::Vec3 x(1.0, 0.0, 0.0);
    const stf::Vec3 y(0.0, 1.0, 0.0);

    const stf::Vec3 z = x.cross(y);
    CHECK(z.isApprox(stf::Vec3(0.0, 0.0, 1.0)));
    CHECK(x.dot(y) == 0.0);

    const stf::Vec3 scaled = 2.0 * x + 3.0 * y; // free-function operator from Eigen's header
    CHECK_THAT(scaled.norm(), WithinAbs(3.605551275463989, 1e-15));
}

TEST_CASE("matrix types exported by the module behave as Eigen matrices", "[core][types]") {
    stf::Mat3 rotation;
    rotation << 0.0, -1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0; // quarter turn about z

    const stf::Vec3 rotated = rotation * stf::Vec3(1.0, 0.0, 0.0);
    CHECK(rotated.isApprox(stf::Vec3(0.0, 1.0, 0.0)));
    CHECK_THAT(rotation.determinant(), WithinAbs(1.0, 1e-15));
    CHECK((rotation.transpose() * rotation).isApprox(stf::Mat3::Identity()));

    CHECK(stf::Mat4::Identity().trace() == 4.0);
    CHECK(stf::Vec4::Zero().norm() == 0.0);
}
