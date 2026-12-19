// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstddef>
#include <span>

export module stf.dynamics:tableau;

export namespace stf {

/// Coefficients of a Runge-Kutta method with s stages:
///
///   Y_i     = y_n + h sum_j a_ij f(Y_j)
///   y_{n+1} = y_n + h sum_i b_i f(Y_i)
struct ButcherTableau {
    int stages = 0;
    int order = 0;
    std::span<const double> c; ///< nodes, s values
    std::span<const double> b; ///< weights, s values
    std::span<const double> a; ///< stage matrix, s x s values, row by row

    [[nodiscard]] double a_at(int i, int j) const noexcept { return a[static_cast<std::size_t>(i * stages + j)]; }
};

/// The Gauss-Legendre collocation method with 2, 3 or 4 stages (order 4, 6 or 8).
///
/// These methods are implicit, time-symmetric and symplectic for forces that depend on the
/// positions alone: for orbital motion they show no secular drift of energy, and running a step
/// backwards undoes it. Any other stage count throws std::invalid_argument.
[[nodiscard]] const ButcherTableau& gauss_legendre_tableau(int stages);

} // namespace stf
