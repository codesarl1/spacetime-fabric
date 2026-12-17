// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The kernel sets written with SIMD libraries (Highway, xsimd), as the module offers them.
// The implementations are ordinary source files that work on plain pointers (simd_abi.hpp);
// this unit turns the module's views into those and back.
module;

#include <cstddef>
#include <span>
#include <vector>

#include "simd_abi.hpp"

module stf.kernels;

import stf.core;

namespace {

using namespace stf;
using namespace stf::kernels;

raw::Bodies raw_bodies(const BodyView& bodies) {
    return {.count = bodies.size(),
            .gm = bodies.gm.data(),
            .x = bodies.position.x.data(),
            .y = bodies.position.y.data(),
            .z = bodies.position.z.data(),
            .vx = bodies.velocity.x.data(),
            .vy = bodies.velocity.y.data(),
            .vz = bodies.velocity.z.data()};
}

raw::Vectors raw_vectors(Vec3ArrayView vectors) {
    return {.x = vectors.x.data(), .y = vectors.y.data(), .z = vectors.z.data()};
}

raw::ConstVectors raw_vectors(ConstVec3ArrayView vectors) {
    return {.x = vectors.x.data(), .y = vectors.y.data(), .z = vectors.z.data()};
}

raw::Points raw_points(ConstVec3ArrayView points) {
    return {.count = points.size(), .x = points.x.data(), .y = points.y.data(), .z = points.z.data()};
}

// The sources that have a field, each with the constants of its interior. Kept between calls
// so that the kernels do not allocate.
std::span<const raw::Source> raw_sources(const SourceView& sources) {
    thread_local std::vector<raw::Source> scratch;
    scratch.clear();
    for (std::size_t a = 0; a < sources.size(); ++a) {
        const double gm = sources.gm[a];
        if (gm == 0.0) {
            continue; // no field, not even at its own position
        }
        const detail::Interior interior = detail::interior_of(sources, a);
        scratch.push_back({.gm = gm,
                           .x = sources.position.x[a],
                           .y = sources.position.y[a],
                           .z = sources.position.z[a],
                           .radius2 = interior.radius2,
                           .three_radius2 = interior.three_radius2,
                           .gm_over_2r3 = interior.gm_over_2r3,
                           .gm_over_r3 = interior.gm_over_r3});
    }
    return scratch;
}

// With fewer bodies than fill two vectors, vectors do not pay: one lane of the only vector
// would be the body itself, and reaching the vector code costs as much as a pair or two
// (measured: docs/BENCHMARKS.md). Those few are left to the plain loops of the reference.
bool too_few_for_vectors(const raw::Table& table, std::size_t bodies) {
    return bodies < 2 * table.lanes;
}

void newtonian_gravity(const raw::Table& table, const BodyView& bodies, Vec3ArrayView acceleration,
                       std::span<double> potential) {
    if (too_few_for_vectors(table, bodies.size())) {
        detail::newtonian_gravity_scalar(bodies, acceleration, potential);
        return;
    }
    table.newtonian_gravity(raw_bodies(bodies), raw_vectors(acceleration), potential.data());
}

void post_newtonian_correction(const raw::Table& table, const BodyView& bodies, ConstVec3ArrayView newtonian,
                               std::span<const double> potential, PpnParameters ppn, double inverse_c2,
                               Vec3ArrayView correction) {
    if (too_few_for_vectors(table, bodies.size())) {
        detail::post_newtonian_correction_scalar(bodies, newtonian, potential, ppn, inverse_c2, correction);
        return;
    }
    table.post_newtonian_correction(raw_bodies(bodies), raw_vectors(newtonian), potential.data(), ppn.beta, ppn.gamma,
                                    inverse_c2, raw_vectors(correction));
}

void field_potential(const raw::Table& table, const SourceView& sources, ConstVec3ArrayView points,
                     std::span<double> potential) {
    const std::span<const raw::Source> with_field = raw_sources(sources);
    table.field_potential(with_field.data(), with_field.size(), raw_points(points), potential.data());
}

void field_gradient(const raw::Table& table, const SourceView& sources, ConstVec3ArrayView points,
                    Vec3ArrayView gradient) {
    const std::span<const raw::Source> with_field = raw_sources(sources);
    table.field_gradient(with_field.data(), with_field.size(), raw_points(points), raw_vectors(gradient));
}

void field_tidal(const raw::Table& table, const SourceView& sources, ConstVec3ArrayView points,
                 SymTensorArrayView tidal) {
    const std::span<const raw::Source> with_field = raw_sources(sources);
    table.field_tidal(with_field.data(), with_field.size(), raw_points(points),
                      {.xx = tidal.xx.data(),
                       .xy = tidal.xy.data(),
                       .xz = tidal.xz.data(),
                       .yy = tidal.yy.data(),
                       .yz = tidal.yz.data(),
                       .zz = tidal.zz.data()});
}

} // namespace

namespace stf::kernels::detail {

// The five kernels and the name of the instruction set, for one library's table.
#define STF_SIMD_KERNEL_SET(name)                                                                                      \
    void newtonian_gravity_##name(const BodyView& bodies, Vec3ArrayView acceleration, std::span<double> potential) {   \
        newtonian_gravity(raw::name##_table(), bodies, acceleration, potential);                                       \
    }                                                                                                                  \
    void post_newtonian_correction_##name(const BodyView& bodies, ConstVec3ArrayView newtonian,                        \
                                          std::span<const double> potential, PpnParameters ppn, double inverse_c2,     \
                                          Vec3ArrayView correction) {                                                  \
        post_newtonian_correction(raw::name##_table(), bodies, newtonian, potential, ppn, inverse_c2, correction);     \
    }                                                                                                                  \
    void field_potential_##name(const SourceView& sources, ConstVec3ArrayView points, std::span<double> potential) {   \
        field_potential(raw::name##_table(), sources, points, potential);                                              \
    }                                                                                                                  \
    void field_gradient_##name(const SourceView& sources, ConstVec3ArrayView points, Vec3ArrayView gradient) {         \
        field_gradient(raw::name##_table(), sources, points, gradient);                                                \
    }                                                                                                                  \
    void field_tidal_##name(const SourceView& sources, ConstVec3ArrayView points, SymTensorArrayView tidal) {          \
        field_tidal(raw::name##_table(), sources, points, tidal);                                                      \
    }                                                                                                                  \
    const char* instructions_##name() noexcept {                                                                       \
        return raw::name##_table().instructions();                                                                     \
    }

#if STF_HAVE_HIGHWAY
STF_SIMD_KERNEL_SET(highway)
#endif
#if STF_HAVE_XSIMD
STF_SIMD_KERNEL_SET(xsimd)
#endif

#undef STF_SIMD_KERNEL_SET

} // namespace stf::kernels::detail
