// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <chrono>
#include <cmath>

module stf.sim;

namespace stf {

void Pacer::synchronise(const Simulation& simulation) noexcept {
    display_time_ = simulation.time();
    requested_steps_ = 0;
}

Pacer::Result Pacer::update(Simulation& simulation, double real_seconds) {
    Result result;

    // Steps asked for by hand come first and are taken exactly.
    if (requested_steps_ != 0) {
        const int direction = requested_steps_ > 0 ? 1 : -1;
        while (requested_steps_ != 0 && result.steps < max_steps_) {
            if (!simulation.step(direction).converged) {
                result.converged = false;
                requested_steps_ = 0;
                paused_ = true;
                break;
            }
            requested_steps_ -= direction;
            ++result.steps;
        }
        display_time_ = simulation.time();
        return result;
    }

    if (paused_ || time_warp_ == 0.0 || !(real_seconds > 0.0)) {
        return result;
    }

    display_time_ += real_seconds * time_warp_;
    const int direction = time_warp_ > 0.0 ? 1 : -1;

    // Step until the simulation has reached the displayed time, or a limit.
    const auto started = std::chrono::steady_clock::now();
    const auto out_of_time = [&] {
        return step_budget_ > 0.0 && result.steps > 0 &&
               std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() >= step_budget_;
    };
    while (static_cast<double>(direction) * (display_time_ - simulation.time()) > 0.0) {
        if (result.steps >= max_steps_ || out_of_time()) {
            result.behind = true;
            display_time_ = simulation.time();
            break;
        }
        if (!simulation.step(direction).converged) {
            result.converged = false;
            paused_ = true;
            display_time_ = simulation.time();
            break;
        }
        ++result.steps;
    }
    return result;
}

} // namespace stf
