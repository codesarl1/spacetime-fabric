// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.dynamics:integrators;

import stf.core;
import :forces;
import :state;
import :tableau;

export namespace stf {

/// What happened during one integration step.
struct StepResult {
    int iterations = 0;    ///< fixed-point iterations used (0 for explicit methods)
    bool converged = true; ///< false if an implicit step did not converge: the step is too long
};

/// Advances a state through time with a fixed step.
class Integrator {
public:
    virtual ~Integrator() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual int order() const noexcept = 0;

    /// Advances `state` by `dt` seconds; a negative `dt` integrates backwards. `time` is the
    /// instant of `state` [s since time zero]: the force is told the instant of each of its
    /// evaluations (ForceModel::set_time), for the laws that change with time.
    virtual StepResult step(ForceModel& force, std::span<const double> gm, State& state, double dt,
                            double time = 0.0) = 0;

    /// Forgets rounding errors carried from earlier steps. Call it after changing the state by
    /// any means other than step().
    virtual void reset() noexcept {}

protected:
    Integrator() = default;
    Integrator(const Integrator&) = default;
    Integrator& operator=(const Integrator&) = default;
};

/// The classical explicit Runge-Kutta method of order 4. A simple, well-known reference to
/// compare against; it is neither symplectic nor time-symmetric, so its energy error grows
/// steadily over long runs.
class RungeKutta4 final : public Integrator {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "Runge-Kutta 4"; }
    [[nodiscard]] int order() const noexcept override { return 4; }
    StepResult step(ForceModel& force, std::span<const double> gm, State& state, double dt, double time = 0.0) override;

private:
    State stage_;
    Vec3Array acceleration_;
    std::vector<double> y_, k1_, k2_, k3_, k4_;
};

/// Implicit Gauss-Legendre Runge-Kutta method with 2, 3 or 4 stages (order 4, 6 or 8).
///
/// The default, 4 stages, is the project's production integrator. It is time-symmetric, and
/// symplectic for forces that depend on the positions alone; it handles forces that depend on
/// velocity too, as the post-Newtonian ones do (for those it is not strictly symplectic in
/// positions and velocities, and shows no secular drift all the same).
/// The stage equations are solved by fixed-point iteration down to rounding level, and the
/// state is updated with compensated summation, following Hairer, Lubich & Wanner, "Geometric
/// Numerical Integration" (2nd ed.), section VIII.6, so that rounding errors behave like a
/// random walk instead of accumulating as a drift.
///
/// A step is a pure function of the state, the carried rounding errors and dt: results do not
/// depend on how earlier steps went. A step whose numbers stop being finite (bodies at the
/// same place, numbers too large) has not converged. Other stage counts than 2, 3 and 4, or
/// fewer than one iteration, throw std::invalid_argument.
class GaussLegendre final : public Integrator {
public:
    explicit GaussLegendre(int stages = 4, int max_iterations = 60);

    [[nodiscard]] std::string_view name() const noexcept override { return name_; }
    [[nodiscard]] int order() const noexcept override { return tableau_->order; }
    StepResult step(ForceModel& force, std::span<const double> gm, State& state, double dt, double time = 0.0) override;
    void reset() noexcept override;

private:
    const ButcherTableau* tableau_;
    int max_iterations_;
    std::string name_;

    State stage_;
    Vec3Array acceleration_;
    std::vector<double> y_;              // state as one array: x, y, z, vx, vy, vz
    std::vector<double> carried_error_;  // rounding error of y_, carried between steps
    std::vector<std::vector<double>> z_; // stage increments Z_i = Y_i - y
    std::vector<std::vector<double>> f_; // stage derivatives f(Y_i)
};

} // namespace stf
