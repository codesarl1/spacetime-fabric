// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The kernels with xsimd. The instruction set is the one the compiler was told to use (NEON
// on arm64; SSE2 on x86-64 unless the build asks for more), fixed when the program is built.
//
// An ordinary source file, like the Highway one, so that both share simd_kernels.inc on equal
// terms. The module reaches it through the table of simd_abi.hpp.
#include <xsimd/xsimd.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>

#include "simd_abi.hpp"

namespace stf::kernels::raw {

namespace {

using V = xsimd::batch<double>;
using M = xsimd::batch_bool<double>;

inline std::size_t v_lanes() {
    return V::size;
}
inline V v_load(const double* from) {
    return V::load_unaligned(from);
}
inline void v_store(V value, double* to) {
    value.store_unaligned(to);
}
inline V v_set(double value) {
    return V(value);
}
// Each of these is the IEEE 754 operation in every lane. (xsimd's fma, which fuses a
// multiplication and an addition and rounds once, is not used: results would differ.)
inline V v_add(V a, V b) {
    return a + b;
}
inline V v_sub(V a, V b) {
    return a - b;
}
inline V v_mul(V a, V b) {
    return a * b;
}
inline V v_div(V a, V b) {
    return a / b;
}
inline V v_sqrt(V a) {
    return xsimd::sqrt(a);
}
inline V v_neg(V a) {
    return -a;
}
inline M v_less(V a, V b) {
    return a < b;
}
inline M v_equal(V a, V b) {
    return a == b;
}
inline V v_select(M mask, V yes, V no) {
    return xsimd::select(mask, yes, no);
}
inline double v_sum(V a) {
    return xsimd::reduce_add(a);
}

#include "simd_kernels.inc"

const char* instructions() noexcept {
    return xsimd::default_arch::name();
}

} // namespace

const Table& xsimd_table() noexcept {
    static const Table table{
        .newtonian_gravity = &newtonian_gravity,
        .post_newtonian_correction = &post_newtonian_correction,
        .field_potential = &field_potential,
        .field_gradient = &field_gradient,
        .field_tidal = &field_tidal,
        .instructions = &instructions,
        .lanes = V::size,
    };
    return table;
}

} // namespace stf::kernels::raw
