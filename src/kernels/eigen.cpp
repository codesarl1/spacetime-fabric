// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Eigen implementation of the kernels: for each body, the loop over the other bodies is written
// as Eigen array expressions, which Eigen compiles to the SIMD instructions enabled by the
// compiler flags (NEON on arm64, SSE2 or wider on x86-64).
//
// Each element is computed with the same operations in the same order as in the scalar
// reference, so the terms are bit-identical. In the N-body kernels the order in which they are
// summed differs (a few units in the last place); the field kernels, which vectorise across
// independent points, give bit-identical results.
module;

#include <Eigen/Core>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>

module stf.kernels;

import stf.core;

namespace {

using Array = Eigen::ArrayXd;
using ConstMap = Eigen::Map<const Array>;

ConstMap as_array(std::span<const double> values) {
    return {values.data(), static_cast<Eigen::Index>(values.size())};
}

// Scratch arrays, kept between calls so that the kernels do not allocate.
struct Workspace {
    Array dx, dy, dz, inverse_r, gm_over_r, gm_over_r3;
    Array vj2, bracket, velocity_factor, d_dot_vj;
};

Workspace& workspace() {
    thread_local Workspace instance;
    return instance;
}

// Fills dx, dy, dz, inverse_r, gm_over_r and gm_over_r3 for body i against all bodies. The entry
// for i itself gets gm_over_r = gm_over_r3 = 0, which removes the self-interaction from sums.
void pair_geometry(Workspace& w, const stf::kernels::BodyView& bodies, Eigen::Index i) {
    const ConstMap gm = as_array(bodies.gm);
    const ConstMap x = as_array(bodies.position.x);
    const ConstMap y = as_array(bodies.position.y);
    const ConstMap z = as_array(bodies.position.z);

    w.dx = x - x[i];
    w.dy = y - y[i];
    w.dz = z - z[i];
    w.inverse_r = w.dx * w.dx + w.dy * w.dy + w.dz * w.dz;
    w.inverse_r[i] = 1.0; // any non-zero value: avoids 0/0, and is multiplied by zero below
    w.inverse_r = 1.0 / w.inverse_r.sqrt();
    w.gm_over_r = gm * w.inverse_r;
    w.gm_over_r[i] = 0.0;
    w.gm_over_r3 = w.gm_over_r * w.inverse_r * w.inverse_r;
}

} // namespace

namespace stf::kernels::detail {

const char* instructions_eigen() noexcept {
    return Eigen::SimdInstructionSetsInUse(); // fixed when the program is built
}

void newtonian_gravity_eigen(const BodyView& bodies, Vec3ArrayView acceleration, std::span<double> potential) {
    Workspace& w = workspace();
    const auto n = static_cast<Eigen::Index>(bodies.size());
    for (Eigen::Index i = 0; i < n; ++i) {
        pair_geometry(w, bodies, i);
        const auto k = static_cast<std::size_t>(i);
        acceleration.x[k] = (w.gm_over_r3 * w.dx).sum();
        acceleration.y[k] = (w.gm_over_r3 * w.dy).sum();
        acceleration.z[k] = (w.gm_over_r3 * w.dz).sum();
        potential[k] = w.gm_over_r.sum();
    }
}

// See scalar.cpp for the equation; the expressions here follow it term by term.
void post_newtonian_correction_eigen(const BodyView& bodies, ConstVec3ArrayView newtonian,
                                     std::span<const double> potential, PpnParameters ppn, double inverse_c2,
                                     Vec3ArrayView correction) {
    Workspace& w = workspace();
    const auto n = static_cast<Eigen::Index>(bodies.size());
    const double beta = ppn.beta;
    const double gamma = ppn.gamma;

    const ConstMap vx = as_array(bodies.velocity.x);
    const ConstMap vy = as_array(bodies.velocity.y);
    const ConstMap vz = as_array(bodies.velocity.z);
    const ConstMap ax = as_array(newtonian.x);
    const ConstMap ay = as_array(newtonian.y);
    const ConstMap az = as_array(newtonian.z);
    const ConstMap u = as_array(potential);

    w.vj2 = vx * vx + vy * vy + vz * vz;

    for (Eigen::Index i = 0; i < n; ++i) {
        pair_geometry(w, bodies, i);
        const double vi2 = w.vj2[i];

        w.d_dot_vj = w.dx * vx + w.dy * vy + w.dz * vz;
        // The scalar code forms radial = d.v_j / r, then 1.5 * radial * radial.
        w.bracket = w.d_dot_vj * w.inverse_r;
        w.bracket = -2.0 * (beta + gamma) * u[i] - (2.0 * beta - 1.0) * u + gamma * vi2 + (1.0 + gamma) * w.vj2 -
                    2.0 * (1.0 + gamma) * (vx[i] * vx + vy[i] * vy + vz[i] * vz) - 1.5 * w.bracket * w.bracket +
                    0.5 * (w.dx * ax + w.dy * ay + w.dz * az);
        w.velocity_factor =
            -((2.0 + 2.0 * gamma) * (w.dx * vx[i] + w.dy * vy[i] + w.dz * vz[i]) - (1.0 + 2.0 * gamma) * w.d_dot_vj);

        // Reuse two scratch arrays for the three scale factors of the scalar code.
        w.bracket = w.gm_over_r3 * w.bracket;                 // pair_scale
        w.velocity_factor = w.gm_over_r3 * w.velocity_factor; // velocity_scale
        const double half_3_4_gamma = 0.5 * (3.0 + 4.0 * gamma);

        const auto k = static_cast<std::size_t>(i);
        correction.x[k] =
            (w.bracket * w.dx + w.velocity_factor * (vx[i] - vx) + half_3_4_gamma * w.gm_over_r * ax).sum() *
            inverse_c2;
        correction.y[k] =
            (w.bracket * w.dy + w.velocity_factor * (vy[i] - vy) + half_3_4_gamma * w.gm_over_r * ay).sum() *
            inverse_c2;
        correction.z[k] =
            (w.bracket * w.dz + w.velocity_factor * (vz[i] - vz) + half_3_4_gamma * w.gm_over_r * az).sum() *
            inverse_c2;
    }
}

// ---------------------------------------------------------------------------------------------
// The field at arbitrary points: vectorised across the points, in blocks that stay in the
// first-level cache. See scalar.cpp for the formulas.
// ---------------------------------------------------------------------------------------------

namespace {

using MutableMap = Eigen::Map<Array>;

constexpr std::size_t block_size = 256;

struct FieldWorkspace {
    Array dx, dy, dz, r2, inverse_r, scale, shear;
};

FieldWorkspace& field_workspace() {
    thread_local FieldWorkspace instance;
    return instance;
}

ConstMap block_of(std::span<const double> values, std::size_t start, std::size_t length) {
    return {values.data() + start, static_cast<Eigen::Index>(length)};
}

MutableMap block_of(std::span<double> values, std::size_t start, std::size_t length) {
    return {values.data() + start, static_cast<Eigen::Index>(length)};
}

// Fills dx, dy, dz and r2 for the block of points against source a.
void offsets_from_source(FieldWorkspace& w, const SourceView& sources, std::size_t a, ConstVec3ArrayView points,
                         std::size_t start, std::size_t length) {
    w.dx = block_of(points.x, start, length) - sources.position.x[a];
    w.dy = block_of(points.y, start, length) - sources.position.y[a];
    w.dz = block_of(points.z, start, length) - sources.position.z[a];
    w.r2 = w.dx * w.dx + w.dy * w.dy + w.dz * w.dz;
}

} // namespace

void field_potential_eigen(const SourceView& sources, ConstVec3ArrayView points, std::span<double> potential) {
    const std::size_t count = points.size();
    assert(potential.size() == count);
    FieldWorkspace& w = field_workspace();

    for (std::size_t start = 0; start < count; start += block_size) {
        const std::size_t length = std::min(block_size, count - start);
        MutableMap out = block_of(potential, start, length);
        out.setZero();
        for (std::size_t a = 0; a < sources.size(); ++a) {
            const double gm = sources.gm[a];
            if (gm == 0.0) {
                continue; // no field, not even at its own position
            }
            const Interior interior = interior_of(sources, a);
            offsets_from_source(w, sources, a, points, start, length);
            out += (w.r2 < interior.radius2)
                       .select(interior.gm_over_2r3 * (interior.three_radius2 - w.r2), gm * (1.0 / w.r2.sqrt()));
        }
    }
}

void field_gradient_eigen(const SourceView& sources, ConstVec3ArrayView points, Vec3ArrayView gradient) {
    const std::size_t count = points.size();
    assert(gradient.size() == count);
    FieldWorkspace& w = field_workspace();

    for (std::size_t start = 0; start < count; start += block_size) {
        const std::size_t length = std::min(block_size, count - start);
        MutableMap gx = block_of(gradient.x, start, length);
        MutableMap gy = block_of(gradient.y, start, length);
        MutableMap gz = block_of(gradient.z, start, length);
        gx.setZero();
        gy.setZero();
        gz.setZero();
        for (std::size_t a = 0; a < sources.size(); ++a) {
            const double gm = sources.gm[a];
            if (gm == 0.0) {
                continue; // no field, not even at its own position
            }
            const Interior interior = interior_of(sources, a);
            offsets_from_source(w, sources, a, points, start, length);
            w.inverse_r = 1.0 / w.r2.sqrt();
            w.scale =
                (w.r2 < interior.radius2).select(interior.gm_over_r3, gm * w.inverse_r * w.inverse_r * w.inverse_r);
            gx -= w.scale * w.dx;
            gy -= w.scale * w.dy;
            gz -= w.scale * w.dz;
        }
    }
}

void field_tidal_eigen(const SourceView& sources, ConstVec3ArrayView points, SymTensorArrayView tidal) {
    const std::size_t count = points.size();
    assert(tidal.size() == count);
    FieldWorkspace& w = field_workspace();

    for (std::size_t start = 0; start < count; start += block_size) {
        const std::size_t length = std::min(block_size, count - start);
        MutableMap xx = block_of(tidal.xx, start, length);
        MutableMap xy = block_of(tidal.xy, start, length);
        MutableMap xz = block_of(tidal.xz, start, length);
        MutableMap yy = block_of(tidal.yy, start, length);
        MutableMap yz = block_of(tidal.yz, start, length);
        MutableMap zz = block_of(tidal.zz, start, length);
        for (MutableMap* component : {&xx, &xy, &xz, &yy, &yz, &zz}) {
            component->setZero();
        }
        for (std::size_t a = 0; a < sources.size(); ++a) {
            const double gm = sources.gm[a];
            if (gm == 0.0) {
                continue; // no field, not even at its own position
            }
            const Interior interior = interior_of(sources, a);
            offsets_from_source(w, sources, a, points, start, length);
            w.inverse_r = 1.0 / w.r2.sqrt();
            // "scale" is the isotropic part here: E_ij = isotropic * delta_ij - shear * d_i d_j
            w.scale = gm * w.inverse_r * w.inverse_r * w.inverse_r;
            w.shear = 3.0 * w.scale * w.inverse_r * w.inverse_r;
            const auto inside = (w.r2 < interior.radius2).eval();
            w.scale = inside.select(interior.gm_over_r3, w.scale);
            w.shear = inside.select(0.0, w.shear);
            xx += w.scale - w.shear * w.dx * w.dx;
            yy += w.scale - w.shear * w.dy * w.dy;
            zz += w.scale - w.shear * w.dz * w.dz;
            xy -= w.shear * w.dx * w.dy;
            xz -= w.shear * w.dx * w.dz;
            yz -= w.shear * w.dy * w.dz;
        }
    }
}

} // namespace stf::kernels::detail
