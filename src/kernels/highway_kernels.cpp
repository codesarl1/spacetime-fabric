// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The kernels with Google Highway. Highway compiles this file once for every instruction set
// the processor might have (by including it again, below), and picks the best one when the
// program runs: one binary uses NEON or SVE on Arm, and SSE4, AVX2 or AVX-512 on x86.
//
// This is an ordinary source file, not a unit of the module stf.kernels, because a module unit
// cannot include itself. The module reaches it through the table of simd_abi.hpp.

// (No include guard: see hwy/foreach_target.h.)
#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "highway_kernels.cpp"
#include "hwy/foreach_target.h" // IWYU pragma: keep

#include "hwy/highway.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>

#include "simd_abi.hpp"

HWY_BEFORE_NAMESPACE();
namespace stf::kernels::raw {
namespace HWY_NAMESPACE {

namespace hn = hwy::HWY_NAMESPACE;

using D = hn::ScalableTag<double>;
using V = hn::Vec<D>;
using M = hn::Mask<D>;

HWY_INLINE std::size_t v_lanes() {
    return hn::Lanes(D());
}
HWY_INLINE V v_load(const double* from) {
    return hn::LoadU(D(), from);
}
HWY_INLINE void v_store(V value, double* to) {
    hn::StoreU(value, D(), to);
}
HWY_INLINE V v_set(double value) {
    return hn::Set(D(), value);
}
// Each of these is the IEEE 754 operation in every lane. (Highway's MulAdd, which fuses a
// multiplication and an addition and rounds once, is not used: results would differ.)
HWY_INLINE V v_add(V a, V b) {
    return hn::Add(a, b);
}
HWY_INLINE V v_sub(V a, V b) {
    return hn::Sub(a, b);
}
HWY_INLINE V v_mul(V a, V b) {
    return hn::Mul(a, b);
}
HWY_INLINE V v_div(V a, V b) {
    return hn::Div(a, b);
}
HWY_INLINE V v_sqrt(V a) {
    return hn::Sqrt(a);
}
HWY_INLINE V v_neg(V a) {
    return hn::Neg(a);
}
HWY_INLINE M v_less(V a, V b) {
    return hn::Lt(a, b);
}
HWY_INLINE M v_equal(V a, V b) {
    return hn::Eq(a, b);
}
HWY_INLINE V v_select(M mask, V yes, V no) {
    return hn::IfThenElse(mask, yes, no);
}
HWY_INLINE double v_sum(V a) {
    return hn::ReduceSum(D(), a);
}

#include "simd_kernels.inc"

// (Not noexcept: Highway's table of versions is declared for plain function types.)
const char* instructions() {
    return hwy::TargetName(HWY_TARGET);
}

std::size_t lanes() {
    return v_lanes();
}

} // namespace HWY_NAMESPACE
} // namespace stf::kernels::raw
HWY_AFTER_NAMESPACE();

// What follows is compiled once, after the last instruction set.
#if HWY_ONCE
namespace stf::kernels::raw {

namespace {

HWY_EXPORT(newtonian_gravity);
HWY_EXPORT(post_newtonian_correction);
HWY_EXPORT(field_potential);
HWY_EXPORT(field_gradient);
HWY_EXPORT(field_tidal);
HWY_EXPORT(instructions);
HWY_EXPORT(lanes);

// Each call goes to the version for the best instruction set this processor has.
void dispatch_newtonian_gravity(const Bodies& bodies, Vectors acceleration, double* potential) {
    HWY_DYNAMIC_DISPATCH(newtonian_gravity)(bodies, acceleration, potential);
}
void dispatch_post_newtonian_correction(const Bodies& bodies, ConstVectors newtonian, const double* potential,
                                        double beta, double gamma, double inverse_c2, Vectors correction) {
    HWY_DYNAMIC_DISPATCH(post_newtonian_correction)(bodies, newtonian, potential, beta, gamma, inverse_c2, correction);
}
void dispatch_field_potential(const Source* sources, std::size_t source_count, const Points& points,
                              double* potential) {
    HWY_DYNAMIC_DISPATCH(field_potential)(sources, source_count, points, potential);
}
void dispatch_field_gradient(const Source* sources, std::size_t source_count, const Points& points, Vectors gradient) {
    HWY_DYNAMIC_DISPATCH(field_gradient)(sources, source_count, points, gradient);
}
void dispatch_field_tidal(const Source* sources, std::size_t source_count, const Points& points, Tensors tidal) {
    HWY_DYNAMIC_DISPATCH(field_tidal)(sources, source_count, points, tidal);
}
const char* dispatch_instructions() noexcept {
    return HWY_DYNAMIC_DISPATCH(instructions)();
}

} // namespace

const Table& highway_table() noexcept {
    static const Table table{
        .newtonian_gravity = &dispatch_newtonian_gravity,
        .post_newtonian_correction = &dispatch_post_newtonian_correction,
        .field_potential = &dispatch_field_potential,
        .field_gradient = &dispatch_field_gradient,
        .field_tidal = &dispatch_field_tidal,
        .instructions = &dispatch_instructions,
        .lanes = HWY_DYNAMIC_DISPATCH(lanes)(),
    };
    return table;
}

} // namespace stf::kernels::raw
#endif // HWY_ONCE
