// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The kernels as the SIMD-library implementations receive them: plain pointers and numbers.
//
// The kernel sets written with Highway and xsimd live in ordinary source files, not in the
// module: Highway compiles its file once per instruction set by including it again and again,
// which a module unit cannot do. This header is what those files and the module share.
#pragma once

#include <cstddef>

namespace stf::kernels::raw {

/// N point masses. `vx`, `vy`, `vz` may be null where velocities are not read.
struct Bodies {
    std::size_t count = 0;
    const double* gm = nullptr;
    const double* x = nullptr;
    const double* y = nullptr;
    const double* z = nullptr;
    const double* vx = nullptr;
    const double* vy = nullptr;
    const double* vz = nullptr;
};

struct ConstVectors {
    const double* x = nullptr;
    const double* y = nullptr;
    const double* z = nullptr;
};

struct Vectors {
    double* x = nullptr;
    double* y = nullptr;
    double* z = nullptr;
};

struct Tensors {
    double* xx = nullptr;
    double* xy = nullptr;
    double* xz = nullptr;
    double* yy = nullptr;
    double* yz = nullptr;
    double* zz = nullptr;
};

/// One source of the field, with the constants of its interior worked out by the module
/// (`interior_of`), so that every implementation uses the same numbers. Sources with GM = 0
/// are not passed on at all.
struct Source {
    double gm = 0.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double radius2 = 0.0;       ///< R^2; zero for a point mass
    double three_radius2 = 0.0; ///< 3 R^2
    double gm_over_2r3 = 0.0;   ///< GM / (2 R^3)
    double gm_over_r3 = 0.0;    ///< GM / R^3
};

struct Points {
    std::size_t count = 0;
    const double* x = nullptr;
    const double* y = nullptr;
    const double* z = nullptr;
};

/// One implementation of every kernel. See kernels.cppm for what each computes.
struct Table {
    void (*newtonian_gravity)(const Bodies& bodies, Vectors acceleration, double* potential);
    void (*post_newtonian_correction)(const Bodies& bodies, ConstVectors newtonian, const double* potential,
                                      double beta, double gamma, double inverse_c2, Vectors correction);
    void (*field_potential)(const Source* sources, std::size_t source_count, const Points& points, double* potential);
    void (*field_gradient)(const Source* sources, std::size_t source_count, const Points& points, Vectors gradient);
    void (*field_tidal)(const Source* sources, std::size_t source_count, const Points& points, Tensors tidal);
    const char* (*instructions)() noexcept; ///< the instruction set in use, as the library names it
    std::size_t lanes;                      ///< how many doubles one vector of that instruction set holds
};

/// The Highway implementation (highway_kernels.cpp): the instruction set is chosen when the
/// program runs, from what the processor has.
const Table& highway_table() noexcept;

/// The xsimd implementation (xsimd_kernels.cpp): the instruction set is the one the compiler
/// was told to use.
const Table& xsimd_table() noexcept;

} // namespace stf::kernels::raw
