// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

module stf.sim;

import stf.core;
import stf.dynamics;
import stf.scenario;

namespace stf {

namespace {

// How often a step may be halved to stay short against a close pair: to a millionth of a
// millionth of the step that is set.
constexpr int most_halvings = 40;
// How often a step that would end with two bodies overlapping is halved before the bodies
// count as having met: they are then within a few thousandths of a step's travel of touching.
constexpr int halvings_to_touch = 12;

// Whether every position and velocity is a finite number.
bool finite(const State& state) {
    for (std::size_t i = 0; i < state.size(); ++i) {
        if (!state.position[i].allFinite() || !state.velocity[i].allFinite()) {
            return false;
        }
    }
    return true;
}

// The effects of a set that this build has: one it lacks cannot be on.
Effects usable(Effects effects) {
    for (const EffectInfo& info : effect_catalogue()) {
        if (!info.built) {
            effects.set(info.effect, false);
        }
    }
    return effects;
}

} // namespace

Simulation::Simulation(Scenario scenario, SimulationOptions options)
    : scenario_(std::move(scenario)), state_(scenario_.state), previous_state_(scenario_.state),
      step_(options.step > 0.0 ? options.step : scenario_.suggested_step),
      step_resolution_(std::max(options.step_resolution, 0.0)), model_(options.model), ppn_(options.ppn),
      relativistic_(options.ppn), gravity_(relativistic_), effects_(usable(options.effects)), integrator_(4),
      clock_rate_(scenario_.gm.size()), clock_rate_scratch_(scenario_.gm.size()), clock_lag_(scenario_.gm.size()),
      history_(scenario_.gm.size(), options.history_capacity), history_stride_(std::max(options.history_stride, 1)) {
    if (!(step_ > 0.0) || !std::isfinite(step_)) {
        throw std::invalid_argument(std::format("the step is a number of seconds above zero, not {}", step_));
    }
    make_perturbations();
    reset();
}

double Simulation::julian_date() const noexcept {
    return scenario_.epoch_jd_tdb + time() / constants::day;
}

void Simulation::set_step_size(double seconds) {
    assert(seconds > 0.0);
    if (seconds > 0.0) {
        step_ = seconds;
    }
}

void Simulation::set_model(GravityModel model) {
    if (model != model_) {
        model_ = model;
        // The clocks run at the rates of the new law from now on: the next step's average
        // starts from them, not from the old law's.
        clock_rate_offsets(scenario_.gm, state_, clock_rate_, inverse_c2());
        restart_diagnostics();
    }
}

void Simulation::set_ppn(PpnParameters ppn) {
    if (ppn != ppn_) {
        ppn_ = ppn;
        relativistic_.set_ppn(ppn);
        restart_diagnostics();
    }
}

void Simulation::set_effects(Effects effects) {
    effects = usable(effects);
    if (effects != effects_) {
        effects_ = effects;
        make_perturbations();
        restart_diagnostics();
    }
}

bool Simulation::acting(Effect effect) const noexcept {
    return std::ranges::any_of(perturbations_, [&](const Acting& acting) { return acting.effect == effect; });
}

void Simulation::make_perturbations() {
    std::vector<Figure> figures;
    figures.reserve(scenario_.bodies.size());
    for (const BodyInfo& body : scenario_.bodies) {
        figures.push_back(body.figure);
    }
    const EffectInputs inputs{.figures = figures, .epoch_jd_tdb = scenario_.epoch_jd_tdb};
    perturbations_.clear();
    std::vector<const Perturbation*> in_use;
    for (const EffectInfo& info : effect_catalogue()) {
        if (!effects_.has(info.effect)) {
            continue;
        }
        if (auto perturbation = make_perturbation(info.effect, inputs)) {
            in_use.push_back(perturbation.get());
            perturbations_.push_back({.effect = info.effect, .perturbation = std::move(perturbation)});
        }
    }
    gravity_.set_perturbations(std::move(in_use));
}

ForceModel& Simulation::force() noexcept {
    if (model_ == GravityModel::newtonian) {
        gravity_.set_law(newtonian_);
    } else {
        gravity_.set_law(relativistic_);
    }
    return gravity_;
}

double Simulation::inverse_c2() const noexcept {
    return model_ == GravityModel::newtonian ? 0.0 : 1.0 / constants::c2;
}

Invariants Simulation::invariants() const {
    Invariants result = stf::invariants(scenario_.gm, state_, ppn_, inverse_c2());
    for (const Acting& acting : perturbations_) {
        result.energy += acting.perturbation->energy(scenario_.gm, state_, time());
    }
    return result;
}

void Simulation::restart_diagnostics() {
    reference_ = invariants();
    reference_time_ = time();
    momentum_scale_ = 0.0;
    for (std::size_t i = 0; i < body_count(); ++i) {
        momentum_scale_ += scenario_.gm[i] * state_.velocity[i].norm();
    }
    if (!(momentum_scale_ > 0.0)) {
        momentum_scale_ = 1.0; // everything at rest, or massless: report absolute values
    }
}

Diagnostics Simulation::diagnostics() const {
    const Invariants now = invariants();
    Diagnostics result;

    const double energy_scale = std::abs(reference_.energy);
    result.energy_error = (now.energy - reference_.energy) / (energy_scale > 0.0 ? energy_scale : 1.0);
    result.momentum_error = (now.momentum - reference_.momentum).norm() / momentum_scale_;
    const double angular_scale = reference_.angular_momentum.norm();
    result.angular_momentum_error =
        (now.angular_momentum - reference_.angular_momentum).norm() / (angular_scale > 0.0 ? angular_scale : 1.0);
    // The same in joules and so on: the invariants are G times them (masses are known as GM).
    result.energy_change = (now.energy - reference_.energy) / constants::G;
    result.momentum_change = (now.momentum - reference_.momentum).norm() / constants::G;
    result.angular_momentum_change = (now.angular_momentum - reference_.angular_momentum).norm() / constants::G;
    if (reference_.mass > 0.0) {
        const Vec3 expected = reference_.barycenter() + reference_.barycenter_velocity() * (time() - reference_time_);
        result.barycenter_drift = (now.barycenter() - expected).norm();
    }
    return result;
}

void Simulation::record() {
    // Keep the history a single path in time. When the run has turned round, the samples
    // beyond the present are removed before the present is added, so that going back over
    // recorded ground rewinds the trail instead of drawing over it.
    const double now = time();
    while (history_.size() >= 2) {
        const double newest = history_.time(history_.size() - 1);
        const double before = history_.time(history_.size() - 2);
        if ((newest - before) * (now - newest) > 0.0) {
            break;
        }
        history_.pop_newest();
    }
    if (history_.size() == 1 && history_.time(0) == now) {
        history_.pop_newest();
    }
    history_.push(now, state_, diagnostics());
}

double Simulation::next_step_size() const {
    return next_step().length;
}

Simulation::NextStep Simulation::next_step() const {
    if (!(step_resolution_ > 0.0)) {
        return {.length = step_, .short_enough = true};
    }
    // The square of the quickest time in which any pair's motion changes.
    double quickest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < body_count(); ++i) {
        for (std::size_t j = i + 1; j < body_count(); ++j) {
            const double mu = scenario_.gm[i] + scenario_.gm[j];
            if (!(mu > 0.0)) {
                continue; // two bodies without mass do nothing to each other
            }
            const double distance2 = (state_.position[j] - state_.position[i]).squaredNorm();
            const double speed2 = (state_.velocity[j] - state_.velocity[i]).squaredNorm();
            quickest = std::min(quickest, distance2 * std::sqrt(distance2) / mu); // free fall
            if (speed2 > 0.0) {
                quickest = std::min(quickest, distance2 / speed2); // crossing its own separation
            }
        }
    }
    double length = step_;
    const double resolution2 = step_resolution_ * step_resolution_;
    const auto too_long = [&] { return length * length * resolution2 > quickest; };
    for (int halvings = 0; halvings < most_halvings && too_long(); ++halvings) {
        length *= 0.5;
    }
    return {.length = length, .short_enough = !too_long()};
}

std::optional<Impact> Simulation::met_during_step() const {
    for (std::size_t i = 0; i < body_count(); ++i) {
        for (std::size_t j = i + 1; j < body_count(); ++j) {
            const double touching = scenario_.bodies[i].radius + scenario_.bodies[j].radius;
            if (!(touching > 0.0)) {
                continue;
            }
            const double before = (previous_state_.position[j] - previous_state_.position[i]).norm();
            const double after = (state_.position[j] - state_.position[i]).norm();
            if (after < touching && before >= touching) {
                return Impact{.first = i, .second = j, .time = previous_time_, .distance = before};
            }
        }
    }
    return std::nullopt;
}

StepResult Simulation::step(int direction) {
    assert(direction == 1 || direction == -1);

    // Kept for interpolation, and to undo the step if it cannot be taken.
    previous_state_ = state_;
    previous_time_ = time();

    const NextStep next = next_step();
    if (!next.short_enough) {
        // Too long for these bodies however often it is halved: not tried.
        last_step_ = {.iterations = 0, .converged = false};
        return last_step_;
    }
    double length = next.length;
    double dt = 0.0;
    for (int halvings = 0;; ++halvings) {
        dt = direction < 0 ? -length : length;
        last_step_ = integrator_.step(force(), scenario_.gm, state_, dt, previous_time_);
        if (last_step_.converged && !finite(state_)) {
            last_step_.converged = false; // numbers too large to compute with
        }
        if (!last_step_.converged) {
            state_ = previous_state_;
            integrator_.reset();
            return last_step_;
        }
        const std::optional<Impact> met = met_during_step();
        if (!met) {
            break;
        }
        // It would end with one body inside another: a shorter one, up to where they touch.
        state_ = previous_state_;
        integrator_.reset();
        if (halvings == halvings_to_touch) {
            impact_ = met;
            last_step_.converged = false; // not taken
            return last_step_;
        }
        length *= 0.5;
    }
    impact_.reset();
    last_step_size_ = length;

    time_.add(dt);
    ++steps_taken_;

    // Each body's clock: integrate its rate over the step (trapezoidal rule).
    clock_rate_offsets(scenario_.gm, state_, clock_rate_scratch_, inverse_c2());
    for (std::size_t i = 0; i < body_count(); ++i) {
        clock_lag_[i] += 0.5 * (clock_rate_[i] + clock_rate_scratch_[i]) * dt;
    }
    clock_rate_.swap(clock_rate_scratch_);

    if (steps_taken_ % history_stride_ == 0) {
        record();
    }
    return last_step_;
}

void Simulation::reset() {
    state_ = scenario_.state;
    previous_state_ = scenario_.state;
    time_ = CompensatedSum{};
    previous_time_ = 0.0;
    steps_taken_ = 0;
    last_step_ = {};
    last_step_size_ = step_;
    impact_.reset();
    integrator_.reset();

    clock_rate_offsets(scenario_.gm, state_, clock_rate_, inverse_c2());
    std::fill(clock_lag_.begin(), clock_lag_.end(), 0.0);

    restart_diagnostics();
    history_.clear();
    history_.push(0.0, state_, Diagnostics{});
}

void Simulation::configure_history(std::size_t capacity, int stride) {
    history_ = History(body_count(), capacity);
    history_stride_ = std::max(stride, 1);
    history_.push(time(), state_, diagnostics());
}

void Simulation::interpolate(double at_time, State& out) const {
    const double t1 = time();
    const double t0 = previous_time_;
    const double span = t1 - t0;
    if (span == 0.0) {
        out = state_;
        return;
    }
    const double s = std::clamp((at_time - t0) / span, 0.0, 1.0);
    const double s2 = s * s;
    const double s3 = s2 * s;

    // Cubic Hermite basis for the position, and its derivative for the velocity.
    const double p0 = 2.0 * s3 - 3.0 * s2 + 1.0;
    const double m0 = (s3 - 2.0 * s2 + s) * span;
    const double p1 = -2.0 * s3 + 3.0 * s2;
    const double m1 = (s3 - s2) * span;
    const double dp0 = (6.0 * s2 - 6.0 * s) / span;
    const double dm0 = 3.0 * s2 - 4.0 * s + 1.0;
    const double dp1 = -dp0;
    const double dm1 = 3.0 * s2 - 2.0 * s;

    const std::size_t n = body_count();
    out.resize(n);
    const auto blend = [n](const std::vector<double>& a0, const std::vector<double>& b0, const std::vector<double>& a1,
                           const std::vector<double>& b1, double ca0, double cb0, double ca1, double cb1,
                           std::vector<double>& result) {
        for (std::size_t i = 0; i < n; ++i) {
            result[i] = ca0 * a0[i] + cb0 * b0[i] + ca1 * a1[i] + cb1 * b1[i];
        }
    };
    const State& a = previous_state_;
    const State& b = state_;
    blend(a.position.x, a.velocity.x, b.position.x, b.velocity.x, p0, m0, p1, m1, out.position.x);
    blend(a.position.y, a.velocity.y, b.position.y, b.velocity.y, p0, m0, p1, m1, out.position.y);
    blend(a.position.z, a.velocity.z, b.position.z, b.velocity.z, p0, m0, p1, m1, out.position.z);
    blend(a.position.x, a.velocity.x, b.position.x, b.velocity.x, dp0, dm0, dp1, dm1, out.velocity.x);
    blend(a.position.y, a.velocity.y, b.position.y, b.velocity.y, dp0, dm0, dp1, dm1, out.velocity.y);
    blend(a.position.z, a.velocity.z, b.position.z, b.velocity.z, dp0, dm0, dp1, dm1, out.velocity.z);
}

} // namespace stf
