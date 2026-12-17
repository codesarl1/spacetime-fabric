// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Scalar reference implementation of the kernels: plain loops, written to be read next to the
// equations. Every other kernel set is tested against this one.
module;

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <span>

module stf.kernels;

import stf.core;

namespace stf::kernels::detail {

const char* instructions_scalar() noexcept {
    return "as the compiler chooses"; // plain loops: nothing is asked for
}

void newtonian_gravity_scalar(const BodyView& bodies, Vec3ArrayView acceleration, std::span<double> potential) {
    const std::size_t n = bodies.size();
    const auto& [x, y, z] = bodies.position;

    for (std::size_t i = 0; i < n; ++i) {
        double ax = 0.0;
        double ay = 0.0;
        double az = 0.0;
        double u = 0.0;
        for (std::size_t j = 0; j < n; ++j) {
            if (j == i) {
                continue;
            }
            const double dx = x[j] - x[i];
            const double dy = y[j] - y[i];
            const double dz = z[j] - z[i];
            const double r2 = dx * dx + dy * dy + dz * dz;
            const double inverse_r = 1.0 / std::sqrt(r2);
            const double gm_over_r = bodies.gm[j] * inverse_r;
            const double gm_over_r3 = gm_over_r * inverse_r * inverse_r;
            ax += gm_over_r3 * dx;
            ay += gm_over_r3 * dy;
            az += gm_over_r3 * dz;
            u += gm_over_r;
        }
        acceleration.x[i] = ax;
        acceleration.y[i] = ay;
        acceleration.z[i] = az;
        potential[i] = u;
    }
}

// Park et al. (2021) eq. 27, without its leading "1" (the Newtonian term). In the notation
// below, for body i acted on by body j:
//
//   d      = r_j - r_i,   r = |d|
//   pair   = GM_j d / r^3                      (the Newtonian pull of j on i)
//
//   correction_i = (1/c^2) sum_{j != i} [
//         pair * ( -2(beta+gamma) U_i - (2 beta - 1) U_j
//                  + gamma v_i^2 + (1+gamma) v_j^2 - 2(1+gamma) v_i.v_j
//                  - (3/2) ((-d).v_j / r)^2 + (1/2) d.a_j )
//       + GM_j / r^3 * ( (-d) . ((2+2 gamma) v_i - (1+2 gamma) v_j) ) * (v_i - v_j)
//       + (3+4 gamma)/2 * GM_j a_j / r ]
//
// with U_k = sum_{m != k} GM_m / r_km and a_j the Newtonian acceleration of body j.
void post_newtonian_correction_scalar(const BodyView& bodies, ConstVec3ArrayView newtonian,
                                      std::span<const double> potential, PpnParameters ppn, double inverse_c2,
                                      Vec3ArrayView correction) {
    const std::size_t n = bodies.size();
    const auto& [x, y, z] = bodies.position;
    const auto& [vx, vy, vz] = bodies.velocity;
    const double beta = ppn.beta;
    const double gamma = ppn.gamma;

    for (std::size_t i = 0; i < n; ++i) {
        const double vi2 = vx[i] * vx[i] + vy[i] * vy[i] + vz[i] * vz[i];
        double cx = 0.0;
        double cy = 0.0;
        double cz = 0.0;
        for (std::size_t j = 0; j < n; ++j) {
            if (j == i) {
                continue;
            }
            const double dx = x[j] - x[i];
            const double dy = y[j] - y[i];
            const double dz = z[j] - z[i];
            const double r2 = dx * dx + dy * dy + dz * dz;
            const double inverse_r = 1.0 / std::sqrt(r2);
            const double gm_over_r = bodies.gm[j] * inverse_r;
            const double gm_over_r3 = gm_over_r * inverse_r * inverse_r;

            const double vj2 = vx[j] * vx[j] + vy[j] * vy[j] + vz[j] * vz[j];
            const double vi_dot_vj = vx[i] * vx[j] + vy[i] * vy[j] + vz[i] * vz[j];
            const double d_dot_vj = dx * vx[j] + dy * vy[j] + dz * vz[j];
            const double d_dot_vi = dx * vx[i] + dy * vy[i] + dz * vz[i];
            const double d_dot_aj = dx * newtonian.x[j] + dy * newtonian.y[j] + dz * newtonian.z[j];
            const double radial_vj = d_dot_vj * inverse_r; // sign is irrelevant: it is squared

            const double bracket = -2.0 * (beta + gamma) * potential[i] - (2.0 * beta - 1.0) * potential[j] +
                                   gamma * vi2 + (1.0 + gamma) * vj2 - 2.0 * (1.0 + gamma) * vi_dot_vj -
                                   1.5 * radial_vj * radial_vj + 0.5 * d_dot_aj;

            // (r_i - r_j) . ((2+2 gamma) v_i - (1+2 gamma) v_j), with r_i - r_j = -d
            const double velocity_factor = -((2.0 + 2.0 * gamma) * d_dot_vi - (1.0 + 2.0 * gamma) * d_dot_vj);

            const double pair_scale = gm_over_r3 * bracket;
            const double velocity_scale = gm_over_r3 * velocity_factor;
            const double acceleration_scale = 0.5 * (3.0 + 4.0 * gamma) * gm_over_r;

            cx += pair_scale * dx + velocity_scale * (vx[i] - vx[j]) + acceleration_scale * newtonian.x[j];
            cy += pair_scale * dy + velocity_scale * (vy[i] - vy[j]) + acceleration_scale * newtonian.y[j];
            cz += pair_scale * dz + velocity_scale * (vz[i] - vz[j]) + acceleration_scale * newtonian.z[j];
        }
        correction.x[i] = cx * inverse_c2;
        correction.y[i] = cy * inverse_c2;
        correction.z[i] = cz * inverse_c2;
    }
}

// ---------------------------------------------------------------------------------------------
// The field at arbitrary points. For each point the contributions of the sources are added in
// source order; implementations that vectorise across points must do the same, and then agree
// with these loops bit for bit.
// ---------------------------------------------------------------------------------------------

void field_potential_scalar(const SourceView& sources, ConstVec3ArrayView points, std::span<double> potential) {
    const std::size_t count = points.size();
    assert(potential.size() == count);
    std::fill(potential.begin(), potential.end(), 0.0);

    for (std::size_t a = 0; a < sources.size(); ++a) {
        const double gm = sources.gm[a];
        if (gm == 0.0) {
            continue; // no field, not even at its own position
        }
        const double ax = sources.position.x[a];
        const double ay = sources.position.y[a];
        const double az = sources.position.z[a];
        const Interior interior = interior_of(sources, a);

        for (std::size_t p = 0; p < count; ++p) {
            const double dx = points.x[p] - ax;
            const double dy = points.y[p] - ay;
            const double dz = points.z[p] - az;
            const double r2 = dx * dx + dy * dy + dz * dz;
            if (r2 < interior.radius2) {
                potential[p] += interior.gm_over_2r3 * (interior.three_radius2 - r2);
            } else {
                potential[p] += gm * (1.0 / std::sqrt(r2));
            }
        }
    }
}

void field_gradient_scalar(const SourceView& sources, ConstVec3ArrayView points, Vec3ArrayView gradient) {
    const std::size_t count = points.size();
    assert(gradient.size() == count);
    std::fill(gradient.x.begin(), gradient.x.end(), 0.0);
    std::fill(gradient.y.begin(), gradient.y.end(), 0.0);
    std::fill(gradient.z.begin(), gradient.z.end(), 0.0);

    for (std::size_t a = 0; a < sources.size(); ++a) {
        const double gm = sources.gm[a];
        if (gm == 0.0) {
            continue; // no field, not even at its own position
        }
        const double ax = sources.position.x[a];
        const double ay = sources.position.y[a];
        const double az = sources.position.z[a];
        const Interior interior = interior_of(sources, a);

        for (std::size_t p = 0; p < count; ++p) {
            const double dx = points.x[p] - ax;
            const double dy = points.y[p] - ay;
            const double dz = points.z[p] - az;
            const double r2 = dx * dx + dy * dy + dz * dz;
            double scale = interior.gm_over_r3;
            if (!(r2 < interior.radius2)) {
                const double inverse_r = 1.0 / std::sqrt(r2);
                scale = gm * inverse_r * inverse_r * inverse_r;
            }
            gradient.x[p] -= scale * dx;
            gradient.y[p] -= scale * dy;
            gradient.z[p] -= scale * dz;
        }
    }
}

void field_tidal_scalar(const SourceView& sources, ConstVec3ArrayView points, SymTensorArrayView tidal) {
    const std::size_t count = points.size();
    assert(tidal.size() == count);
    for (const std::span<double> component : {tidal.xx, tidal.xy, tidal.xz, tidal.yy, tidal.yz, tidal.zz}) {
        std::fill(component.begin(), component.end(), 0.0);
    }

    for (std::size_t a = 0; a < sources.size(); ++a) {
        const double gm = sources.gm[a];
        if (gm == 0.0) {
            continue; // no field, not even at its own position
        }
        const double ax = sources.position.x[a];
        const double ay = sources.position.y[a];
        const double az = sources.position.z[a];
        const Interior interior = interior_of(sources, a);

        for (std::size_t p = 0; p < count; ++p) {
            const double dx = points.x[p] - ax;
            const double dy = points.y[p] - ay;
            const double dz = points.z[p] - az;
            const double r2 = dx * dx + dy * dy + dz * dz;
            // E_ij = isotropic * delta_ij - shear * d_i d_j
            double isotropic = interior.gm_over_r3;
            double shear = 0.0;
            if (!(r2 < interior.radius2)) {
                const double inverse_r = 1.0 / std::sqrt(r2);
                isotropic = gm * inverse_r * inverse_r * inverse_r;
                shear = 3.0 * isotropic * inverse_r * inverse_r;
            }
            tidal.xx[p] += isotropic - shear * dx * dx;
            tidal.yy[p] += isotropic - shear * dy * dy;
            tidal.zz[p] += isotropic - shear * dz * dz;
            tidal.xy[p] -= shear * dx * dy;
            tidal.xz[p] -= shear * dx * dz;
            tidal.yz[p] -= shear * dy * dz;
        }
    }
}

} // namespace stf::kernels::detail
