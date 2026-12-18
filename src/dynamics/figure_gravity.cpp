// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The pull of the bodies' shapes (the effect "figures"; compiled only when it is chosen).

module;

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

module stf.dynamics;

import stf.core;

namespace stf {

namespace {

// Whether a point at `offset` from a body's centre is far enough out for its series: outside
// half the reference radius (see FigureGravity).
bool outside(const Figure& figure, const Vec3& offset) {
    return offset.squaredNorm() >= 0.25 * figure.radius * figure.radius;
}

} // namespace

// With s = sin(latitude) = r.p / r, the term of degree n of the potential is
// U_n = -GM J_n R^n P_n(s) / r^(n+1), and its gradient, from grad r = r/r and
// grad s = (p - s r/r) / r, is
//
//   GM J_n R^n / r^(n+2) [((n+1) P_n(s) + s P'_n(s)) r/r - P'_n(s) p].
//
// Along r/r and in the plane of r and the pole this is eq. 28 of Park et al. (2021) for the
// point mass (its eq. 29). The Legendre polynomials come from Bonnet's recursion,
// n P_n = (2n-1) s P_(n-1) - (n-1) P_(n-2), and their derivatives from
// P'_n = P'_(n-2) + (2n-1) P_(n-1), which holds at the poles too.
Vec3 zonal_acceleration(double gm, const Figure& figure, const Vec3& pole, const Vec3& offset) {
    const double r2 = offset.squaredNorm();
    const double r = std::sqrt(r2);
    const Vec3 direction = offset / r;
    const double s = direction.dot(pole);
    const double ratio = figure.radius / r;

    double p_before = 1.0; // P_(n-2)
    double p = s;          // P_(n-1)
    double d_before = 0.0; // P'_(n-2)
    double d = 1.0;        // P'_(n-1)
    double power = ratio;  // (R/r)^(n-1)
    double along = 0.0;
    double towards_pole = 0.0;
    for (std::size_t k = 0; k < figure.zonal.size(); ++k) {
        const auto n = static_cast<double>(k + 2);
        const double p_n = ((2.0 * n - 1.0) * s * p - (n - 1.0) * p_before) / n;
        const double d_n = d_before + (2.0 * n - 1.0) * p;
        power *= ratio;
        const double term = figure.zonal[k] * power;
        along += term * ((n + 1.0) * p_n + s * d_n);
        towards_pole += term * d_n;
        p_before = std::exchange(p, p_n);
        d_before = std::exchange(d, d_n);
    }
    return gm / r2 * (along * direction - towards_pole * pole);
}

double zonal_potential(double gm, const Figure& figure, const Vec3& pole, const Vec3& offset) {
    const double r = offset.norm();
    const double s = offset.dot(pole) / r;
    const double ratio = figure.radius / r;
    double p_before = 1.0;
    double p = s;
    double power = ratio;
    double sum = 0.0;
    for (std::size_t k = 0; k < figure.zonal.size(); ++k) {
        const auto n = static_cast<double>(k + 2);
        const double p_n = ((2.0 * n - 1.0) * s * p - (n - 1.0) * p_before) / n;
        power *= ratio;
        sum += figure.zonal[k] * power * p_n;
        p_before = std::exchange(p, p_n);
    }
    return -gm / r * sum;
}

FigureGravity::FigureGravity(std::vector<Figure> figures, double epoch_jd_tdb)
    : figures_(std::move(figures)), epoch_jd_tdb_(epoch_jd_tdb) {}

bool FigureGravity::any() const noexcept {
    for (const Figure& figure : figures_) {
        if (!figure.empty()) {
            return true;
        }
    }
    return false;
}

void FigureGravity::add(std::span<const double> gm, const State& state, double time, Vec3Array& acceleration) const {
    const double jd = epoch_jd_tdb_ + time / constants::day;
    const std::size_t n = std::min(figures_.size(), gm.size());
    for (std::size_t a = 0; a < n; ++a) {
        const Figure& figure = figures_[a];
        if (figure.empty() || !(gm[a] > 0.0)) {
            continue;
        }
        const Vec3 pole = pole_at(figure, jd);
        const Vec3 centre = state.position[a];
        Vec3 reaction = Vec3::Zero();
        for (std::size_t b = 0; b < gm.size(); ++b) {
            if (b == a) {
                continue;
            }
            const Vec3 offset = state.position[b] - centre;
            if (!outside(figure, offset)) {
                continue;
            }
            const Vec3 pull = zonal_acceleration(gm[a], figure, pole, offset);
            acceleration.set(b, acceleration[b] + pull);
            reaction -= (gm[b] / gm[a]) * pull;
        }
        acceleration.set(a, acceleration[a] + reaction);
    }
}

double FigureGravity::energy(std::span<const double> gm, const State& state, double time) const {
    const double jd = epoch_jd_tdb_ + time / constants::day;
    const std::size_t n = std::min(figures_.size(), gm.size());
    double energy = 0.0;
    for (std::size_t a = 0; a < n; ++a) {
        const Figure& figure = figures_[a];
        if (figure.empty() || !(gm[a] > 0.0)) {
            continue;
        }
        const Vec3 pole = pole_at(figure, jd);
        for (std::size_t b = 0; b < gm.size(); ++b) {
            const Vec3 offset = state.position[b] - state.position[a];
            if (b != a && gm[b] > 0.0 && outside(figure, offset)) {
                energy -= gm[b] * zonal_potential(gm[a], figure, pole, offset);
            }
        }
    }
    return energy;
}

} // namespace stf
