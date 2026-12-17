// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <cmath>
#include <cstddef>
#include <vector>

#include "support.hpp"

import stf.core;
import stf.kernels;
import stf.spacetime;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::LocalField;
using stf::Mat3;
using stf::Vec3;
using stf::Vec3Array;
using stf::test::Bodies;
using stf::test::three_moving_bodies;

TEST_CASE("the field of one moving mass", "[spacetime][field]") {
    Bodies bodies;
    bodies.add(8.0, Vec3(1.0, 2.0, 3.0), Vec3(0.5, -1.0, 2.0));
    const LocalField field = stf::local_field(bodies.sources(), Vec3(1.0, 2.0, 5.0)); // 2 above the mass

    CHECK(field.potential == 4.0);
    CHECK(field.gradient == Vec3(0.0, 0.0, -2.0));
    CHECK(field.tidal.diagonal() == Vec3(1.0, 1.0, -2.0));
    // Vector potential: GM v / r.
    CHECK(field.vector_potential == Vec3(2.0, -4.0, 8.0));
    // Post-Newtonian part: (GM/r) [2 v^2 - (n.v)^2 / 2], with v^2 = 5.25 and n.v = 2.
    CHECK_THAT(field.potential_correction, WithinRel(4.0 * (2.0 * 5.25 - 0.5 * 4.0), 1e-15));
}

TEST_CASE("bodies given without velocities are at rest", "[spacetime][field]") {
    Bodies bodies = three_moving_bodies();
    stf::FieldSources sources = bodies.sources();
    sources.velocity = {};
    const LocalField field = stf::local_field(sources, Vec3(1.5, -1.0, 0.7));

    CHECK(field.vector_potential == Vec3::Zero());
    CHECK(field.potential > 0.0);
    // What is left of the post-Newtonian part is the bodies' pull on each other.
    CHECK(field.potential_correction != 0.0);
}

TEST_CASE("empty space has no field", "[spacetime][field]") {
    const LocalField field = stf::local_field(stf::FieldSources{}, Vec3(1.0, 2.0, 3.0));
    CHECK(field.potential == 0.0);
    CHECK(field.gradient == Vec3::Zero());
    CHECK(field.tidal == Mat3::Zero());
    CHECK(field.vector_potential == Vec3::Zero());
    CHECK(field.potential_correction == 0.0);
}

TEST_CASE("a massless body produces no field, even where it is", "[spacetime][field]") {
    Bodies bodies = three_moving_bodies();
    const Vec3 probe(1.5, -1.0, 0.7);
    const LocalField without = stf::local_field(bodies.sources(), probe);

    bodies.add(0.0, probe, Vec3(1.0, 1.0, 1.0)); // a test particle exactly at the probe point
    const LocalField with = stf::local_field(bodies.sources(), probe);

    CHECK(with.potential == without.potential);
    CHECK(with.gradient == without.gradient);
    CHECK(with.tidal == without.tidal);
    CHECK(with.vector_potential == without.vector_potential);
    CHECK_THAT(with.potential_correction, WithinRel(without.potential_correction, 1e-15));
}

TEST_CASE("the field is finite everywhere inside a body with a radius", "[spacetime][field]") {
    Bodies bodies;
    bodies.add(2.0, Vec3(0.0, 0.0, 0.0), Vec3(0.3, 0.0, 0.1), 1.5);
    bodies.add(0.5, Vec3(4.0, 0.0, 0.0), Vec3(0.0, 0.4, 0.0), 0.5);

    for (const Vec3& point : {Vec3(0.0, 0.0, 0.0), Vec3(0.5, 0.5, 0.5), Vec3(1.5, 0.0, 0.0), Vec3(4.0, 0.0, 0.0)}) {
        CAPTURE(point.transpose());
        const LocalField field = stf::local_field(bodies.sources(), point);
        CHECK(std::isfinite(field.potential));
        CHECK(std::isfinite(field.gradient.norm()));
        CHECK(std::isfinite(field.tidal.norm()));
        CHECK(std::isfinite(field.vector_potential.norm()));
        CHECK(std::isfinite(field.potential_correction));
    }

    // The post-Newtonian part is continuous across the surface too.
    const Vec3 direction = Vec3(1.0, 2.0, -0.5).normalized();
    const LocalField below = stf::local_field(bodies.sources(), direction * 1.5 * (1.0 - 1e-9));
    const LocalField above = stf::local_field(bodies.sources(), direction * 1.5 * (1.0 + 1e-9));
    CHECK_THAT(below.potential_correction, WithinRel(above.potential_correction, 1e-7));
    CHECK((below.vector_potential - above.vector_potential).norm() < 1e-7);
}

TEST_CASE("batch evaluation gives the same values as evaluation at a point", "[spacetime][field]") {
    const Bodies bodies = three_moving_bodies();
    Vec3Array points;
    points.push_back(Vec3(1.5, -1.0, 0.7));
    points.push_back(Vec3(-3.0, 0.2, 2.0));
    points.push_back(Vec3(0.4, 0.4, -5.0));

    const std::size_t index = GENERATE_COPY(Catch::Generators::range(std::size_t{0}, stf::kernels::available().size()));
    const stf::kernels::KernelSet* kernels = &stf::kernels::available()[index];
    CAPTURE(kernels->name);

    std::vector<double> potential(points.size());
    Vec3Array gradient(points.size());
    stf::SymTensorArray tidal(points.size());
    stf::evaluate_potential(bodies.sources(), points.view(), potential, kernels);
    stf::evaluate_gradient(bodies.sources(), points.view(), gradient.view(), kernels);
    stf::evaluate_tidal(bodies.sources(), points.view(), tidal.view(), kernels);

    for (std::size_t i = 0; i < points.size(); ++i) {
        const LocalField field = stf::local_field(bodies.sources(), points[i]);
        CHECK(potential[i] == field.potential);
        CHECK(gradient[i] == field.gradient);
        CHECK(tidal[i] == field.tidal);
    }

    // Without an explicit choice the active kernel set is used.
    std::vector<double> by_default(points.size());
    stf::evaluate_potential(bodies.sources(), points.view(), by_default);
    CHECK(by_default == potential);
}

// The coordinates are harmonic. To the order of the metric this requires
//     d w / dt + div (vector potential) = 0,
// which ties the vector potential (its sign and size) to the scalar one.
TEST_CASE("the potentials satisfy the harmonic gauge condition", "[spacetime][field]") {
    const Bodies bodies = three_moving_bodies();
    const Vec3 point(1.5, -1.0, 0.7);
    const double h = 1.0e-4;

    const double dw_dt = (stf::local_field(bodies.at(h).sources(), point).potential -
                          stf::local_field(bodies.at(-h).sources(), point).potential) /
                         (2.0 * h);
    double divergence = 0.0;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        divergence += (stf::local_field(bodies.sources(), point + step).vector_potential[axis] -
                       stf::local_field(bodies.sources(), point - step).vector_potential[axis]) /
                      (2.0 * h);
    }
    INFO("dw/dt = " << dw_dt << ", div = " << divergence);
    CHECK(std::abs(dw_dt) > 0.01); // the test is not vacuous
    CHECK_THAT(dw_dt + divergence, WithinAbs(0.0, 1e-7));
}

// Outside matter the full scalar potential obeys the wave equation
//     laplacian(w) - (1/c^2) d^2 w / dt^2 = 0.
// Order by order: laplacian(Newtonian part) = 0, and
//     laplacian(post-Newtonian part) = d^2 (Newtonian part) / dt^2.
// This is what fixes the terms of the post-Newtonian part that depend on direction and on the
// bodies' accelerations.
TEST_CASE("the scalar potential satisfies the wave equation to post-Newtonian order", "[spacetime][field]") {
    const Bodies bodies = three_moving_bodies();
    const stf::PpnParameters ppn = GENERATE(stf::PpnParameters{1.0, 1.0}, stf::PpnParameters{1.4, 0.6});
    const Vec3 point = GENERATE(Vec3(1.5, -1.0, 0.7), Vec3(-0.6, 0.9, 0.3));
    CAPTURE(ppn.beta, ppn.gamma, point.transpose());
    const double h = 2.0e-3;

    const double here = stf::local_field(bodies.sources(), point, ppn).potential;
    const double d2w_dt2 = (stf::local_field(bodies.at(h).sources(), point, ppn).potential - 2.0 * here +
                            stf::local_field(bodies.at(-h).sources(), point, ppn).potential) /
                           (h * h);

    const double correction_here = stf::local_field(bodies.sources(), point, ppn).potential_correction;
    double laplacian = 0.0;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        laplacian +=
            (stf::local_field(bodies.sources(), point + step, ppn).potential_correction - 2.0 * correction_here +
             stf::local_field(bodies.sources(), point - step, ppn).potential_correction) /
            (h * h);
    }
    INFO("d2w/dt2 = " << d2w_dt2 << ", laplacian of the post-Newtonian part = " << laplacian);
    CHECK(std::abs(d2w_dt2) > 1e-3); // the test is not vacuous
    CHECK_THAT(laplacian, WithinRel(d2w_dt2, 2e-4));
}
