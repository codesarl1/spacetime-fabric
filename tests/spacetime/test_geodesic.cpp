// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The claim at the centre of the project: the bodies move on the geodesics of the spacetime
// that is drawn.
//
// The equations of motion in stf.kernels were taken from the JPL ephemeris paper; the metric
// in stf.spacetime from the IAU resolutions. Here the acceleration of a free particle is
// derived from the metric alone and compared with what the equations of motion give for a
// particle of negligible mass among the same moving bodies.
//
// A free particle makes its proper time stationary. With the metric of stf.spacetime, the
// Lagrangian L = -c^2 d(tau)/dt is, to order 1/c^2,
//
//   L = v^2/2 + W + (1/c^2) [ v^4/8 + (gamma + 1/2) w v^2 + (1/2 - beta) w^2 - 2 (1 + gamma) w_i v^i ]
//
// (W the full scalar potential, w its Newtonian part, w_i the vector potential), and its
// Euler-Lagrange equation gives the acceleration
//
//   a = grad W + (1/c^2) [ gamma v^2 grad w - 2 (beta + gamma) w grad w - (v . grad w) v
//                          - (2 gamma + 1) (dw/dt + v . grad w) v
//                          + 2 (1 + gamma) (d w_i/dt + (v . grad) w_i - grad (w_j v^j)) ]
//
// The derivatives of the potentials are taken numerically from stf.spacetime.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <cmath>
#include <cstddef>
#include <vector>

#include "support.hpp"

import stf.core;
import stf.kernels;
import stf.spacetime;

using stf::LocalField;
using stf::Mat3;
using stf::Vec3;
using stf::Vec3Array;
using stf::test::Bodies;
using stf::test::three_moving_bodies;

namespace {

// Acceleration of a free particle at `point` with velocity `v`, from the metric.
Vec3 geodesic_acceleration(const Bodies& bodies, const Vec3& point, const Vec3& v, stf::PpnParameters ppn,
                           double inverse_c2) {
    const double h = 1.0e-4;
    const auto field = [&](double t, const Vec3& x) { return stf::local_field(bodies.at(t).sources(), x, ppn); };

    const LocalField here = field(0.0, point);
    const double w = here.potential;
    const Vec3 grad_w = here.gradient;

    // Time derivatives of the potentials at the fixed point.
    const LocalField later = field(h, point);
    const LocalField earlier = field(-h, point);
    const double dw_dt = (later.potential - earlier.potential) / (2.0 * h);
    const Vec3 dvector_dt = (later.vector_potential - earlier.vector_potential) / (2.0 * h);

    // Space derivatives: gradient of the post-Newtonian part of the scalar potential, and the
    // Jacobian J(i, j) = d w_i / d x_j of the vector potential.
    Vec3 grad_correction;
    Mat3 jacobian;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 step = h * Vec3::Unit(axis);
        const LocalField ahead = field(0.0, point + step);
        const LocalField behind = field(0.0, point - step);
        grad_correction[axis] = (ahead.potential_correction - behind.potential_correction) / (2.0 * h);
        jacobian.col(axis) = (ahead.vector_potential - behind.vector_potential) / (2.0 * h);
    }

    const double beta = ppn.beta;
    const double gamma = ppn.gamma;
    const Vec3 post_newtonian = grad_correction + gamma * v.squaredNorm() * grad_w - 2.0 * (beta + gamma) * w * grad_w -
                                v.dot(grad_w) * v - (2.0 * gamma + 1.0) * (dw_dt + v.dot(grad_w)) * v +
                                2.0 * (1.0 + gamma) * (dvector_dt + jacobian * v - jacobian.transpose() * v);
    return grad_w + inverse_c2 * post_newtonian;
}

// Acceleration of a particle of zero mass at the same place, from the equations of motion.
struct EquationsOfMotion {
    Vec3 newtonian;
    Vec3 correction;
};

EquationsOfMotion equations_of_motion(const Bodies& bodies, const Vec3& point, const Vec3& v, stf::PpnParameters ppn,
                                      double inverse_c2) {
    std::vector<double> gm = bodies.gm;
    Vec3Array position = bodies.position;
    Vec3Array velocity = bodies.velocity;
    gm.push_back(0.0);
    position.push_back(point);
    velocity.push_back(v);

    const std::size_t n = gm.size();
    const stf::kernels::BodyView view = {.gm = gm, .position = position.view(), .velocity = velocity.view()};
    Vec3Array newtonian(n);
    Vec3Array correction(n);
    std::vector<double> potential(n);
    const stf::kernels::KernelSet& kernels = stf::kernels::reference();
    kernels.newtonian_gravity(view, newtonian.view(), potential);
    kernels.post_newtonian_correction(view, newtonian.view(), potential, ppn, inverse_c2, correction.view());
    return {newtonian[n - 1], correction[n - 1]};
}

} // namespace

TEST_CASE("free particles follow the geodesics of the metric", "[spacetime][geodesic][relativity]") {
    const Bodies bodies = three_moving_bodies();
    // General relativity, and two other theories to check each PPN coefficient.
    const stf::PpnParameters ppn =
        GENERATE(stf::PpnParameters{1.0, 1.0}, stf::PpnParameters{1.4, 0.6}, stf::PpnParameters{0.7, 1.3});

    struct Particle {
        Vec3 position, velocity;
    };
    const Particle particle =
        GENERATE(Particle{Vec3(1.5, -1.0, 0.7), Vec3(0.3, 0.4, -0.2)},
                 Particle{Vec3(-0.6, 0.9, 0.3), Vec3(-0.5, 0.1, 0.6)}, Particle{Vec3(2.2, 2.0, -1.5), Vec3::Zero()});
    CAPTURE(ppn.beta, ppn.gamma, particle.position.transpose(), particle.velocity.transpose());

    const double inverse_c2 = 1.0e-3;
    const Vec3 from_metric = geodesic_acceleration(bodies, particle.position, particle.velocity, ppn, inverse_c2);
    const EquationsOfMotion motion = equations_of_motion(bodies, particle.position, particle.velocity, ppn, inverse_c2);

    const Vec3 relativistic_part = from_metric - motion.newtonian;
    INFO("relativistic part from the metric:   " << relativistic_part.transpose());
    INFO("relativistic part from the equations: " << motion.correction.transpose());

    // The Newtonian parts are the same number; the relativistic parts must agree to the
    // accuracy of the numerical derivatives.
    CHECK(motion.correction.norm() > 1e-6);
    CHECK((relativistic_part - motion.correction).norm() < 1e-5 * motion.correction.norm());
}

TEST_CASE("the test of geodesic motion can tell a wrong coefficient", "[spacetime][geodesic]") {
    // The same comparison with mismatched PPN parameters must fail clearly, otherwise the
    // agreement above would mean nothing.
    const Bodies bodies = three_moving_bodies();
    const Vec3 point(1.5, -1.0, 0.7);
    const Vec3 velocity(0.3, 0.4, -0.2);
    const double inverse_c2 = 1.0e-3;

    const EquationsOfMotion motion = equations_of_motion(bodies, point, velocity, {}, inverse_c2);
    for (const stf::PpnParameters wrong : {stf::PpnParameters{1.05, 1.0}, stf::PpnParameters{1.0, 1.05}}) {
        const Vec3 from_metric = geodesic_acceleration(bodies, point, velocity, wrong, inverse_c2);
        const Vec3 relativistic_part = from_metric - motion.newtonian;
        CHECK((relativistic_part - motion.correction).norm() > 1e-2 * motion.correction.norm());
    }
}
