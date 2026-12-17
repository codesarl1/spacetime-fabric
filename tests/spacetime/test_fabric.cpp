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

#include <cmath>
#include <cstddef>

#include "support.hpp"

import stf.core;
import stf.spacetime;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::DepthTransform;
using stf::SheetMapping;
using stf::Vec3;
using stf::test::Bodies;

TEST_CASE("the linear sheet mapping is proportional to clock slowing", "[spacetime][fabric]") {
    const SheetMapping mapping{
        .transform = DepthTransform::linear, .floor = 1.0e-9, .reference = 2.0e-9, .depth_scale = 100.0};

    CHECK(mapping.depth(1.0e-9) == 0.0);
    CHECK_THAT(mapping.depth(3.0e-9), WithinRel(100.0, 1e-15));
    CHECK_THAT(mapping.depth(5.0e-9), WithinRel(200.0, 1e-15));
    // Shallower than the floor: drawn flat.
    CHECK(mapping.depth(0.5e-9) == 0.0);
    CHECK(mapping.depth(0.0) == 0.0);
}

TEST_CASE("the logarithmic sheet mapping compresses deep wells", "[spacetime][fabric]") {
    const SheetMapping mapping{
        .transform = DepthTransform::logarithmic, .floor = 0.0, .reference = 1.0e-9, .depth_scale = 100.0};

    CHECK(mapping.depth(0.0) == 0.0);
    // Shallow wells are drawn in proportion ...
    CHECK_THAT(mapping.depth(1.0e-12), WithinRel(100.0 * 1.0e-3, 1e-3));
    // ... deep ones by their logarithm: ten times deeper adds a fixed amount.
    const double step = mapping.depth(1.0e-5) - mapping.depth(1.0e-6);
    CHECK_THAT(mapping.depth(1.0e-6) - mapping.depth(1.0e-7), WithinRel(step, 1e-2));
    CHECK_THAT(step, WithinRel(100.0 * std::log(10.0), 1e-3));

    // Deeper is always lower.
    double previous = -1.0;
    for (double slowing = 1.0e-13; slowing < 1.0e-4; slowing *= 1.7) {
        const double depth = mapping.depth(slowing);
        CHECK(depth > previous);
        previous = depth;
    }
}

TEST_CASE("depth and clock slowing convert back and forth", "[spacetime][fabric]") {
    const DepthTransform transform = GENERATE(DepthTransform::linear, DepthTransform::logarithmic);
    const SheetMapping mapping{.transform = transform, .floor = 9.8e-9, .reference = 3.0e-11, .depth_scale = 2.5e7};

    for (const double slowing : {9.8e-9, 9.81e-9, 1.0e-8, 5.0e-8, 2.0e-6}) {
        CAPTURE(slowing);
        CHECK_THAT(mapping.slowing(mapping.depth(slowing)), WithinRel(slowing, 1e-12));
    }
    CHECK(mapping.slowing(0.0) == mapping.floor);
    CHECK(mapping.slowing(-1.0) == mapping.floor);
}

TEST_CASE("a fitted sheet mapping spans the requested depth", "[spacetime][fabric]") {
    const DepthTransform transform = GENERATE(DepthTransform::linear, DepthTransform::logarithmic);
    // The Earth-Moon system seen within the Sun's potential: a large common offset.
    const double shallowest = 9.870e-9;
    const double deepest = 1.057e-8;
    const double max_depth = 2.0e8;

    const SheetMapping mapping = stf::fit_sheet_mapping(transform, shallowest, deepest, max_depth);
    CHECK(mapping.transform == transform);
    CHECK(mapping.depth(shallowest) == 0.0);
    CHECK_THAT(mapping.depth(deepest), WithinRel(max_depth, 1e-12));
    const double middle = mapping.depth(0.5 * (shallowest + deepest));
    CHECK(middle > 0.0);
    CHECK(middle < max_depth);
    if (transform == DepthTransform::linear) {
        CHECK_THAT(middle, WithinRel(0.5 * max_depth, 1e-9));
    } else {
        CHECK(middle > 0.8 * max_depth); // compressed: half the slowing is most of the depth
    }
}

TEST_CASE("the dynamic range of a logarithmic mapping sets where compression starts", "[spacetime][fabric]") {
    const SheetMapping mapping = stf::fit_sheet_mapping(DepthTransform::logarithmic, 0.0, 1.0e-6, 1.0, 100.0);
    CHECK_THAT(mapping.reference, WithinRel(1.0e-8, 1e-15));
    // A well a hundredth as deep as the deepest is drawn at ln 2 / ln 101 of the full depth.
    CHECK_THAT(mapping.depth(1.0e-8), WithinRel(std::log(2.0) / std::log(101.0), 1e-12));
}

TEST_CASE("a featureless field gives a flat sheet, not an error", "[spacetime][fabric]") {
    const DepthTransform transform = GENERATE(DepthTransform::linear, DepthTransform::logarithmic);
    const SheetMapping mapping = stf::fit_sheet_mapping(transform, 1.0e-8, 1.0e-8, 100.0);
    CHECK(mapping.depth(1.0e-8) == 0.0);
    CHECK(std::isfinite(mapping.depth(2.0e-8)));
    CHECK(mapping.reference > 0.0);
}

TEST_CASE("the lattice is drawn in towards a mass", "[spacetime][fabric][lattice]") {
    using namespace stf::constants;
    Bodies sun;
    sun.add(de440::gm_sun, Vec3::Zero());

    // For a point mass the displacement has the same size everywhere: 3 GM / (2 c^2), which
    // for the Sun is 2.2 km (three quarters of its Schwarzschild radius).
    const Vec3 near = stf::lattice_displacement(sun.sources(), Vec3(1.0e9, 0.0, 0.0), 1.0);
    const Vec3 far = stf::lattice_displacement(sun.sources(), Vec3(0.0, -3.0e11, 4.0e11), 1.0);
    CHECK_THAT(near.x(), WithinRel(-1.5 * de440::gm_sun / c2, 1e-15));
    CHECK_THAT(near.norm(), WithinAbs(2215.0, 1.0));
    CHECK_THAT(far.norm(), WithinRel(near.norm(), 1e-15));
    CHECK((far.normalized() - Vec3(0.0, 0.6, -0.8)).norm() < 1e-15); // towards the Sun

    // The exaggeration factor scales it; without curvature of space (gamma = 0) there is none.
    CHECK_THAT(stf::lattice_displacement(sun.sources(), Vec3(1.0e9, 0.0, 0.0), 1.0e6).x(),
               WithinRel(1.0e6 * near.x(), 1e-15));
    CHECK(stf::lattice_displacement(sun.sources(), Vec3(1.0e9, 0.0, 0.0), 1.0, {.beta = 1.0, .gamma = 0.0}) ==
          Vec3::Zero());
    // At the mass itself nothing is displaced.
    CHECK(stf::lattice_displacement(sun.sources(), Vec3::Zero(), 1.0) == Vec3::Zero());
}

TEST_CASE("inside a body the lattice displacement falls smoothly to zero", "[spacetime][fabric][lattice]") {
    Bodies body;
    body.add(2.0, Vec3(1.0, 1.0, 1.0), Vec3::Zero(), 0.5);
    const double inverse_c2 = 1.0e-2;
    const Vec3 direction = Vec3(1.0, -2.0, 0.5).normalized();
    const auto at = [&](double r) {
        return stf::lattice_displacement(body.sources(), Vec3(1.0, 1.0, 1.0) + r * direction, 1.0, {}, inverse_c2);
    };

    CHECK(at(0.0) == Vec3::Zero());
    CHECK(at(1e-6).norm() < 1e-6);
    // Continuous across the surface.
    CHECK((at(0.5 * (1.0 - 1e-9)) - at(0.5 * (1.0 + 1e-9))).norm() < 1e-9);
    // Monotonic: nodes never cross.
    double previous = 0.0;
    for (double r = 0.05; r < 3.0; r += 0.05) {
        const double size = at(r).norm();
        CHECK(size > previous);
        CHECK(at(r).dot(direction) < 0.0);
        previous = size;
    }
}

// The defining property: the lattice is compressed by the amount by which space has more
// volume than flat space, div u = -exaggeration * 3 gamma w / c^2.
TEST_CASE("the lattice displacement compresses the grid by the excess volume of space",
          "[spacetime][fabric][lattice]") {
    Bodies bodies;
    bodies.add(1.0, Vec3(0.1, -0.2, 0.05), Vec3::Zero(), 0.5);
    bodies.add(0.3, Vec3(3.0, 1.0, -0.4), Vec3::Zero(), 0.2);
    bodies.add(0.05, Vec3(-2.0, 2.5, 1.0)); // a point mass

    const stf::PpnParameters ppn = GENERATE(stf::PpnParameters{1.0, 1.0}, stf::PpnParameters{1.0, 0.6});
    // In empty space, inside the first body, and inside the second.
    const Vec3 point = GENERATE(Vec3(1.5, -1.0, 0.7), Vec3(0.3, -0.1, 0.2), Vec3(3.05, 1.0, -0.3));
    CAPTURE(ppn.gamma, point.transpose());

    const double inverse_c2 = 1.0e-2;
    const double exaggeration = 7.0;
    const double h = 1.0e-4;
    double divergence = 0.0;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        divergence += (stf::lattice_displacement(bodies.sources(), point + step, exaggeration, ppn, inverse_c2)[axis] -
                       stf::lattice_displacement(bodies.sources(), point - step, exaggeration, ppn, inverse_c2)[axis]) /
                      (2.0 * h);
    }
    const double w = stf::local_field(bodies.sources(), point).potential;
    CHECK_THAT(divergence, WithinRel(-exaggeration * 3.0 * ppn.gamma * w * inverse_c2, 1e-6));
}
