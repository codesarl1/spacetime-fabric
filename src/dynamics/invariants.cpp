// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

module stf.dynamics;

import stf.core;

namespace stf {

// With mu_a = GM_a, n_ab = (r_a - r_b)/r_ab and U_a = sum_{b != a} mu_b / r_ab, the PPN
// Lagrangian of N point masses (times G) is
//
//   L = sum_a mu_a v_a^2 / 2 + sum_a mu_a v_a^4 / (8 c^2)
//     + (1/2) sum_a sum_{b != a} (mu_a mu_b / r_ab) [ 1 + ( (2 gamma + 1) v_a^2
//           - (4 gamma + 3)/2 v_a.v_b - (1/2) (v_a.n_ab)(v_b.n_ab) ) / c^2 ]
//     - (2 beta - 1)/(2 c^2) sum_a mu_a U_a^2
//
// Energy is sum_a v_a.dL/dv_a - L, momentum is sum_a dL/dv_a, and angular momentum is
// sum_a r_a x dL/dv_a.
Invariants invariants(std::span<const double> gm, const State& state, PpnParameters ppn, double inverse_c2) {
    const std::size_t n = state.size();
    const double beta = ppn.beta;
    const double gamma = ppn.gamma;

    Invariants result;
    CompensatedSum energy;
    CompensatedSum mass;

    for (std::size_t a = 0; a < n; ++a) {
        const double mu_a = gm[a];
        const Vec3 r_a = state.position[a];
        const Vec3 v_a = state.velocity[a];
        const double v2 = v_a.squaredNorm();

        double potential = 0.0;         // U_a
        double velocity_coupling = 0.0; // sum_b (mu_b/r_ab) [ ... ] of the Lagrangian
        Vec3 momentum_coupling = Vec3::Zero();
        for (std::size_t b = 0; b < n; ++b) {
            if (b == a) {
                continue;
            }
            const Vec3 separation = r_a - state.position[b];
            const double distance = separation.norm();
            const Vec3 n_ab = separation / distance;
            const Vec3 v_b = state.velocity[b];
            const double mu_b_over_r = gm[b] / distance;

            potential += mu_b_over_r;
            velocity_coupling += mu_b_over_r * ((2.0 * gamma + 1.0) * v2 - 0.5 * (4.0 * gamma + 3.0) * v_a.dot(v_b) -
                                                0.5 * v_a.dot(n_ab) * v_b.dot(n_ab));
            momentum_coupling += mu_b_over_r * ((2.0 * gamma + 1.0) * v_a - 0.5 * (4.0 * gamma + 3.0) * v_b -
                                                0.5 * n_ab * n_ab.dot(v_b));
        }

        // Energy: Newtonian kinetic and potential parts, then the 1/c^2 terms.
        energy += 0.5 * mu_a * v2;
        energy += -0.5 * mu_a * potential;
        energy += inverse_c2 * (0.375 * mu_a * v2 * v2 + 0.5 * mu_a * velocity_coupling +
                                0.5 * (2.0 * beta - 1.0) * mu_a * potential * potential);

        // Canonical momentum of body a.
        const Vec3 p_a = mu_a * v_a * (1.0 + 0.5 * inverse_c2 * v2) + inverse_c2 * mu_a * momentum_coupling;
        result.momentum += p_a;
        result.angular_momentum += r_a.cross(p_a);

        // Mass-energy of body a: rest mass plus its kinetic energy and half its share of the
        // potential energy, over c^2.
        const double mu_star = mu_a * (1.0 + 0.5 * inverse_c2 * (v2 - potential));
        result.mass_moment += mu_star * r_a;
        mass += mu_star;
    }

    result.energy = energy.value();
    result.mass = mass.value();
    return result;
}

void move_to_barycenter(std::span<const double> gm, State& state, PpnParameters ppn, double inverse_c2) {
    const std::size_t n = state.size();
    // One pass is exact in the Newtonian case. In the post-Newtonian case the barycentre
    // depends on the velocities, so each pass leaves an offset smaller by a factor of order
    // (v/c)^2; repeat until the offset stops shrinking, which is rounding level.
    double previous_offset = std::numeric_limits<double>::infinity();
    for (int pass = 0; pass < 50; ++pass) {
        const Invariants current = invariants(gm, state, ppn, inverse_c2);
        const Vec3 position_offset = current.barycenter();
        const Vec3 velocity_offset = current.barycenter_velocity();
        const double offset = position_offset.squaredNorm() + velocity_offset.squaredNorm();
        // Bodies without mass have no barycentre (0 / 0): they are left where they are.
        if (!std::isfinite(offset) || offset == 0.0 || offset >= previous_offset) {
            break;
        }
        previous_offset = offset;
        for (std::size_t i = 0; i < n; ++i) {
            state.position.set(i, state.position[i] - position_offset);
            state.velocity.set(i, state.velocity[i] - velocity_offset);
        }
    }
}

} // namespace stf
