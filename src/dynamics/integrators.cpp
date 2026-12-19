// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

module stf.dynamics;

import stf.core;

namespace stf {

namespace {

// The integrators work on the state as one array of 6N numbers: x, y, z, vx, vy, vz.

void flatten(const State& state, std::vector<double>& y) {
    const std::size_t n = state.size();
    y.resize(6 * n);
    std::ranges::copy(state.position.x, y.begin());
    std::ranges::copy(state.position.y, y.begin() + static_cast<std::ptrdiff_t>(n));
    std::ranges::copy(state.position.z, y.begin() + static_cast<std::ptrdiff_t>(2 * n));
    std::ranges::copy(state.velocity.x, y.begin() + static_cast<std::ptrdiff_t>(3 * n));
    std::ranges::copy(state.velocity.y, y.begin() + static_cast<std::ptrdiff_t>(4 * n));
    std::ranges::copy(state.velocity.z, y.begin() + static_cast<std::ptrdiff_t>(5 * n));
}

void unflatten(std::span<const double> y, State& state) {
    const std::size_t n = y.size() / 6;
    state.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        state.position.x[i] = y[i];
        state.position.y[i] = y[n + i];
        state.position.z[i] = y[2 * n + i];
        state.velocity.x[i] = y[3 * n + i];
        state.velocity.y[i] = y[4 * n + i];
        state.velocity.z[i] = y[5 * n + i];
    }
}

// stage = y + factor * increment
void set_stage(std::span<const double> y, std::span<const double> increment, double factor, State& stage) {
    const std::size_t n = y.size() / 6;
    stage.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        stage.position.x[i] = y[i] + factor * increment[i];
        stage.position.y[i] = y[n + i] + factor * increment[n + i];
        stage.position.z[i] = y[2 * n + i] + factor * increment[2 * n + i];
        stage.velocity.x[i] = y[3 * n + i] + factor * increment[3 * n + i];
        stage.velocity.y[i] = y[4 * n + i] + factor * increment[4 * n + i];
        stage.velocity.z[i] = y[5 * n + i] + factor * increment[5 * n + i];
    }
}

// The right-hand side of the equations of motion: d(position)/dt = velocity,
// d(velocity)/dt = acceleration.
void derivative(ForceModel& force, std::span<const double> gm, const State& stage, double time, Vec3Array& acceleration,
                std::vector<double>& out) {
    const std::size_t n = stage.size();
    force.set_time(time);
    force.accelerations(gm, stage, acceleration);
    out.resize(6 * n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = stage.velocity.x[i];
        out[n + i] = stage.velocity.y[i];
        out[2 * n + i] = stage.velocity.z[i];
        out[3 * n + i] = acceleration.x[i];
        out[4 * n + i] = acceleration.y[i];
        out[5 * n + i] = acceleration.z[i];
    }
}

double largest_magnitude(std::span<const double> values) {
    double largest = 0.0;
    for (const double value : values) {
        largest = std::max(largest, std::abs(value));
    }
    return largest > 0.0 ? largest : 1.0;
}

} // namespace

StepResult RungeKutta4::step(ForceModel& force, std::span<const double> gm, State& state, double dt, double time) {
    flatten(state, y_);
    const std::size_t m = y_.size();

    derivative(force, gm, state, time, acceleration_, k1_);
    set_stage(y_, k1_, 0.5 * dt, stage_);
    derivative(force, gm, stage_, time + 0.5 * dt, acceleration_, k2_);
    set_stage(y_, k2_, 0.5 * dt, stage_);
    derivative(force, gm, stage_, time + 0.5 * dt, acceleration_, k3_);
    set_stage(y_, k3_, dt, stage_);
    derivative(force, gm, stage_, time + dt, acceleration_, k4_);

    for (std::size_t k = 0; k < m; ++k) {
        y_[k] += dt / 6.0 * (k1_[k] + 2.0 * k2_[k] + 2.0 * k3_[k] + k4_[k]);
    }
    unflatten(y_, state);
    return {};
}

GaussLegendre::GaussLegendre(int stages, int max_iterations)
    : tableau_(&gauss_legendre_tableau(stages)), max_iterations_(max_iterations),
      name_(std::format("Gauss-Legendre {} (order {})", stages, 2 * stages)), z_(static_cast<std::size_t>(stages)),
      f_(static_cast<std::size_t>(stages)) {
    if (max_iterations < 1) {
        throw std::invalid_argument("an implicit step needs at least one iteration");
    }
}

void GaussLegendre::reset() noexcept {
    std::ranges::fill(carried_error_, 0.0);
}

StepResult GaussLegendre::step(ForceModel& force, std::span<const double> gm, State& state, double dt, double time) {
    const ButcherTableau& tableau = *tableau_;
    const auto stages = static_cast<std::size_t>(tableau.stages);
    const std::size_t n = state.size();
    const std::size_t m = 6 * n;

    // The rounding errors carried from the previous step belong to the state that step
    // produced. If the caller has changed the state since, they no longer apply.
    std::vector<double>& previous = f_[0]; // free at this point; reused as scratch
    previous = y_;
    flatten(state, y_);
    if (carried_error_.size() != m || previous != y_) {
        carried_error_.assign(m, 0.0);
    }

    // Starting guess for the stage increments: an Euler step to each node, Z_i = c_i h f(y).
    derivative(force, gm, state, time, acceleration_, f_[0]);
    for (std::size_t i = 0; i < stages; ++i) {
        z_[i].resize(m);
        for (std::size_t k = 0; k < m; ++k) {
            z_[i][k] = tableau.c[i] * dt * f_[0][k];
        }
    }

    // Changes are measured relative to the size of the positions and of the velocities.
    const std::span<const double> y(y_);
    const double position_scale = largest_magnitude(y.first(3 * n));
    const double velocity_scale = largest_magnitude(y.last(3 * n));

    // Fixed-point iteration Z_i <- h sum_j a_ij f(y + Z_j), continued until it has converged
    // to rounding level: the change is zero, or it has stopped shrinking while tiny.
    constexpr double rounding_level = 1.0e-12;
    StepResult result{.iterations = 0, .converged = false};
    double previous_change = std::numeric_limits<double>::infinity();
    while (result.iterations < max_iterations_ && !result.converged) {
        for (std::size_t j = 0; j < stages; ++j) {
            set_stage(y_, z_[j], 1.0, stage_);
            derivative(force, gm, stage_, time + tableau.c[j] * dt, acceleration_, f_[j]);
        }

        double change = 0.0;
        bool finite = true;
        for (std::size_t i = 0; i < stages; ++i) {
            for (std::size_t k = 0; k < m; ++k) {
                double sum = 0.0;
                for (std::size_t j = 0; j < stages; ++j) {
                    sum += tableau.a[i * stages + j] * f_[j][k];
                }
                const double updated = dt * sum;
                const double scale = k < 3 * n ? position_scale : velocity_scale;
                finite = finite && std::isfinite(updated);
                change = std::max(change, std::abs(updated - z_[i][k]) / scale);
                z_[i][k] = updated;
            }
        }

        ++result.iterations;
        if (!finite) {
            break; // bodies at the same place, or numbers too large: no iteration will help
        }
        result.converged = change == 0.0 || (change >= previous_change && change < rounding_level);
        previous_change = change;
    }

    // y_{n+1} = y_n + h sum_j b_j f(Y_j), with compensated summation: the part of each
    // increment that is lost to rounding is kept and added to the next step's increment.
    for (std::size_t k = 0; k < m; ++k) {
        double sum = 0.0;
        for (std::size_t j = 0; j < stages; ++j) {
            sum += tableau.b[j] * f_[j][k];
        }
        const double increment = dt * sum + carried_error_[k];
        const double updated = y_[k] + increment;
        carried_error_[k] = increment - (updated - y_[k]);
        y_[k] = updated;
    }
    unflatten(y_, state);
    return result;
}

} // namespace stf
