// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Tests of the kernels that evaluate the gravitational field at arbitrary points.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <random>
#include <span>
#include <vector>

import stf.core;
import stf.kernels;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Mat3;
using stf::Vec3;
using stf::Vec3Array;
using stf::kernels::KernelSet;
using stf::kernels::SourceView;

// Runs the test once per kernel set compiled into this build.
#define EACH_KERNEL_SET()                                                                                              \
    stf::kernels::available()[GENERATE_COPY(Catch::Generators::range(std::size_t{0}, stf::kernels::available().size()))]

namespace {

// Field sources that own their storage.
struct Sources {
    std::vector<double> gm;
    Vec3Array position;
    std::vector<double> radius;

    void add(double mass, const Vec3& where, double size = 0.0) {
        gm.push_back(mass);
        position.push_back(where);
        radius.push_back(size);
    }
    [[nodiscard]] SourceView view() const { return {.gm = gm, .position = position.view(), .radius = radius}; }
};

// The field at one point, through the batch interface.
struct Sample {
    double potential = 0.0;
    Vec3 gradient = Vec3::Zero();
    Mat3 tidal = Mat3::Zero();
};

Sample sample(const KernelSet& kernels, const Sources& sources, const Vec3& point) {
    Vec3Array points;
    points.push_back(point);
    std::array<double, 1> potential{};
    Vec3Array gradient(1);
    stf::SymTensorArray tidal(1);
    kernels.field_potential(sources.view(), points.view(), potential);
    kernels.field_gradient(sources.view(), points.view(), gradient.view());
    kernels.field_tidal(sources.view(), points.view(), tidal.view());
    return {.potential = potential[0], .gradient = gradient[0], .tidal = tidal[0]};
}

// Three bodies of different sizes, in dimensionless units, with nothing aligned.
Sources three_bodies() {
    Sources sources;
    sources.add(1.0, Vec3(0.1, -0.2, 0.05), 0.5);
    sources.add(0.3, Vec3(3.0, 1.0, -0.4), 0.2);
    sources.add(0.05, Vec3(-2.0, 2.5, 1.0)); // a point mass
    return sources;
}

// Points scattered through and around the bodies, some of them inside.
Vec3Array scattered_points(std::size_t count) {
    std::mt19937_64 engine(20261215);
    std::uniform_real_distribution<double> coordinate(-4.0, 4.0);
    std::uniform_real_distribution<double> nearby(-0.6, 0.6);
    Vec3Array points;
    for (std::size_t i = 0; i < count; ++i) {
        if (i % 3 == 0) {
            points.push_back(Vec3(0.1 + nearby(engine), -0.2 + nearby(engine), 0.05 + nearby(engine)));
        } else {
            points.push_back(Vec3(coordinate(engine), coordinate(engine), coordinate(engine)));
        }
    }
    return points;
}

bool same_bits(std::span<const double> a, std::span<const double> b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size_bytes()) == 0;
}

} // namespace

TEST_CASE("the field of a point mass is GM/r, with gradient GM/r^2 towards it", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    Sources sources;
    sources.add(8.0, Vec3(1.0, 2.0, 3.0));
    const Sample field = sample(kernels, sources, Vec3(1.0, 2.0, 5.0)); // 2 above the mass

    CHECK(field.potential == 4.0);
    CHECK(field.gradient == Vec3(0.0, 0.0, -2.0));
    // Stretched along the line to the mass, squeezed across it: GM/r^3 * diag(1, 1, -2).
    Mat3 expected = Mat3::Zero();
    expected.diagonal() = Vec3(1.0, 1.0, -2.0);
    CHECK(field.tidal == expected);
}

TEST_CASE("fields of several sources add", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const Sources all = three_bodies();
    const Vec3 point(1.5, -1.0, 0.7);
    Sample sum;
    for (std::size_t a = 0; a < all.gm.size(); ++a) {
        Sources one;
        one.add(all.gm[a], all.position[a], all.radius[a]);
        const Sample part = sample(kernels, one, point);
        sum.potential += part.potential;
        sum.gradient += part.gradient;
        sum.tidal += part.tidal;
    }
    const Sample together = sample(kernels, all, point);
    CHECK_THAT(together.potential, WithinRel(sum.potential, 1e-15));
    CHECK((together.gradient - sum.gradient).norm() < 1e-15);
    CHECK((together.tidal - sum.tidal).norm() < 1e-15);
}

TEST_CASE("the gradient and tidal tensor are the derivatives of the potential", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);
    const Sources sources = three_bodies();

    // One point in empty space, one inside the first body.
    const Vec3 point = GENERATE(Vec3(1.5, -1.0, 0.7), Vec3(0.3, -0.1, 0.2));
    CAPTURE(point.transpose());
    const Sample field = sample(kernels, sources, point);

    const double h = 1.0e-4;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        const Sample ahead = sample(kernels, sources, point + step);
        const Sample behind = sample(kernels, sources, point - step);
        // Central differences: error of order h^2.
        CHECK_THAT(field.gradient[axis], WithinAbs((ahead.potential - behind.potential) / (2.0 * h), 1e-7));
        const Vec3 column = -(ahead.gradient - behind.gradient) / (2.0 * h);
        CHECK((field.tidal.col(axis) - column).norm() < 1e-7);
    }
    CHECK(field.tidal == field.tidal.transpose());
}

TEST_CASE("the potential satisfies Laplace's equation outside matter and Poisson's inside", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);
    const Sources sources = three_bodies();

    // Outside: the tidal tensor is trace-free.
    const Sample outside = sample(kernels, sources, Vec3(1.5, -1.0, 0.7));
    CHECK(std::abs(outside.tidal.trace()) < 1e-15);

    // Inside the first body (GM = 1, R = 0.5): trace = 3 GM / R^3 = 4 pi G rho.
    const Sample inside = sample(kernels, sources, Vec3(0.3, -0.1, 0.2));
    CHECK_THAT(inside.tidal.trace(), WithinRel(3.0 * 1.0 / (0.5 * 0.5 * 0.5), 1e-14));
}

TEST_CASE("the interior of a body joins its exterior smoothly", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const double gm = 3.0;
    const double radius = 2.0;
    Sources sources;
    sources.add(gm, Vec3::Zero(), radius);

    SECTION("at the centre the potential is 3/2 of its surface value and nothing pulls") {
        const Sample centre = sample(kernels, sources, Vec3::Zero());
        CHECK(centre.potential == 1.5 * gm / radius);
        CHECK(centre.gradient == Vec3::Zero());
        CHECK(std::isfinite(centre.tidal.norm()));
    }

    SECTION("potential and gradient are continuous across the surface") {
        const Vec3 direction = Vec3(1.0, -2.0, 0.5).normalized();
        const Sample below = sample(kernels, sources, direction * radius * (1.0 - 1e-9));
        const Sample above = sample(kernels, sources, direction * radius * (1.0 + 1e-9));
        CHECK_THAT(below.potential, WithinRel(above.potential, 1e-8));
        CHECK((below.gradient - above.gradient).norm() < 1e-8 * above.gradient.norm());
        CHECK_THAT(above.potential, WithinRel(gm / radius, 1e-8));
        CHECK_THAT(above.gradient.norm(), WithinRel(gm / (radius * radius), 1e-8));
    }

    SECTION("gravity grows linearly from the centre to the surface") {
        const Sample half = sample(kernels, sources, Vec3(0.0, 1.0, 0.0));
        CHECK_THAT(half.gradient.y(), WithinRel(-0.5 * gm / (radius * radius), 1e-15));
    }

    SECTION("outside, a body with a radius is the same as a point mass") {
        Sources point_mass;
        point_mass.add(gm, Vec3::Zero());
        const Vec3 point(3.0, 1.0, -2.0);
        const Sample a = sample(kernels, sources, point);
        const Sample b = sample(kernels, point_mass, point);
        CHECK(a.potential == b.potential);
        CHECK(a.gradient == b.gradient);
        CHECK(a.tidal == b.tidal);
    }
}

TEST_CASE("at a point mass itself the potential is infinite", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);
    Sources sources;
    sources.add(1.0, Vec3(1.0, 1.0, 1.0));
    CHECK(sample(kernels, sources, Vec3(1.0, 1.0, 1.0)).potential == std::numeric_limits<double>::infinity());
}

TEST_CASE("no sources give no field; no points are no work", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const Sample empty_space = sample(kernels, Sources{}, Vec3(1.0, 2.0, 3.0));
    CHECK(empty_space.potential == 0.0);
    CHECK(empty_space.gradient == Vec3::Zero());
    CHECK(empty_space.tidal == Mat3::Zero());

    const Sources sources = three_bodies();
    const Vec3Array no_points;
    kernels.field_potential(sources.view(), no_points.view(), {});
    kernels.field_gradient(sources.view(), no_points.view(), {});
    kernels.field_tidal(sources.view(), no_points.view(), {});
    SUCCEED();
}

// Points are independent of each other, so vectorising across them must not change a single bit.
TEST_CASE("every kernel set gives bit-identical fields", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    const KernelSet& reference = stf::kernels::reference();
    CAPTURE(kernels.name);

    // Sizes around the block length of the vectorised implementation and odd remainders.
    const std::size_t count = GENERATE(1U, 2U, 7U, 255U, 256U, 257U, 1000U);
    CAPTURE(count);
    const Sources sources = three_bodies();
    const Vec3Array points = scattered_points(count);

    std::vector<double> potential(count, -1.0);
    std::vector<double> expected_potential(count, -2.0);
    kernels.field_potential(sources.view(), points.view(), potential);
    reference.field_potential(sources.view(), points.view(), expected_potential);
    CHECK(same_bits(potential, expected_potential));

    Vec3Array gradient(count);
    Vec3Array expected_gradient(count);
    gradient.fill(-1.0);
    kernels.field_gradient(sources.view(), points.view(), gradient.view());
    reference.field_gradient(sources.view(), points.view(), expected_gradient.view());
    CHECK(same_bits(gradient.x, expected_gradient.x));
    CHECK(same_bits(gradient.y, expected_gradient.y));
    CHECK(same_bits(gradient.z, expected_gradient.z));

    stf::SymTensorArray tidal(count);
    stf::SymTensorArray expected_tidal(count);
    kernels.field_tidal(sources.view(), points.view(), tidal.view());
    reference.field_tidal(sources.view(), points.view(), expected_tidal.view());
    CHECK(same_bits(tidal.xx, expected_tidal.xx));
    CHECK(same_bits(tidal.xy, expected_tidal.xy));
    CHECK(same_bits(tidal.xz, expected_tidal.xz));
    CHECK(same_bits(tidal.yy, expected_tidal.yy));
    CHECK(same_bits(tidal.yz, expected_tidal.yz));
    CHECK(same_bits(tidal.zz, expected_tidal.zz));

    // The points were chosen to exercise both branches.
    std::size_t inside = 0;
    for (std::size_t i = 0; i < count; ++i) {
        inside += (points[i] - sources.position[0]).norm() < sources.radius[0] ? 1U : 0U;
    }
    if (count >= 255) {
        CHECK(inside > count / 20);
        CHECK(inside < count / 2);
    }
}

// The field kernels and the N-body kernel describe the same gravity.
TEST_CASE("the field at a point is what a test particle there feels", "[kernels][field]") {
    const KernelSet& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    Sources sources = three_bodies();
    sources.radius.clear(); // the N-body kernel knows point masses only
    const Vec3 point(1.5, -1.0, 0.7);
    const Sample field = sample(kernels, sources, point);

    // The same bodies plus a massless particle at the point.
    std::vector<double> gm = sources.gm;
    Vec3Array position = sources.position;
    gm.push_back(0.0);
    position.push_back(point);
    Vec3Array velocity(gm.size());
    Vec3Array acceleration(gm.size());
    std::vector<double> potential(gm.size());
    kernels.newtonian_gravity({.gm = gm, .position = position.view(), .velocity = velocity.view()}, acceleration.view(),
                              potential);

    CHECK_THAT(potential.back(), WithinRel(field.potential, 4e-16));
    CHECK((acceleration[gm.size() - 1] - field.gradient).norm() < 4e-16 * field.gradient.norm());
}
