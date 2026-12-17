// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

export module stf.sim:pacer;

import :simulation;

export namespace stf {

/// Ties simulated time to real time.
///
/// Each frame the application tells the pacer how much real time has passed; the pacer moves
/// the time to be displayed forward by that much times the time warp, and has the simulation
/// take as many whole steps as are needed to reach it. The simulation is therefore always at
/// or just beyond the displayed time, which is drawn by interpolating between its last two
/// steps (Simulation::interpolate).
///
/// If the computer cannot keep up, the pacer does not let work pile up and does not lengthen
/// the physics step: it takes as many steps as it is allowed per update (a number of steps
/// and, optionally, an amount of real time), lets the displayed time fall back to where the
/// simulation got to, and reports that it is behind. The simulation then simply runs slower
/// than asked.
class Pacer {
public:
    /// Simulated seconds per real second. Negative values run time backwards. Default: one day
    /// per second.
    [[nodiscard]] double time_warp() const noexcept { return time_warp_; }
    void set_time_warp(double simulated_seconds_per_second) noexcept { time_warp_ = simulated_seconds_per_second; }

    [[nodiscard]] bool paused() const noexcept { return paused_; }
    void set_paused(bool paused) noexcept { paused_ = paused; }

    /// Asks for exactly this many steps at the next update, whether paused or not; negative
    /// numbers step backwards. For stepping through a run by hand.
    void request_steps(int steps) noexcept { requested_steps_ += steps; }

    /// The most steps one update may take: what keeps a frame from taking too long.
    [[nodiscard]] int max_steps_per_update() const noexcept { return max_steps_; }
    void set_max_steps_per_update(int steps) noexcept { max_steps_ = steps > 1 ? steps : 1; }

    /// The most real time [s] one update may spend computing steps; zero (the default) for no
    /// such limit. An interactive application sets it to a fraction of a frame, so that the
    /// picture keeps moving smoothly however slow the machine or large the system. At least
    /// one step is always taken.
    ///
    /// With a time limit, how far each update gets depends on the speed of the machine. The
    /// trajectory does not: the steps are the same, only the moment they are computed differs.
    [[nodiscard]] double step_budget() const noexcept { return step_budget_; }
    void set_step_budget(double real_seconds) noexcept { step_budget_ = real_seconds > 0.0 ? real_seconds : 0.0; }

    struct Result {
        int steps = 0;         ///< steps taken by this update
        bool behind = false;   ///< the time warp asked for more steps than the limits allow
        bool converged = true; ///< false if a step failed; the pacer then pauses
    };

    /// Advances `simulation` for a frame that took `real_seconds`.
    Result update(Simulation& simulation, double real_seconds);

    /// The simulated time [s since the scenario's epoch] that should be on screen now.
    [[nodiscard]] double display_time() const noexcept { return display_time_; }

    /// Sets the displayed time to the simulation's time. Call after Simulation::reset().
    void synchronise(const Simulation& simulation) noexcept;

private:
    double time_warp_ = 86'400.0;
    bool paused_ = false;
    int requested_steps_ = 0;
    int max_steps_ = 2000;
    double step_budget_ = 0.0;
    double display_time_ = 0.0;
};

} // namespace stf
