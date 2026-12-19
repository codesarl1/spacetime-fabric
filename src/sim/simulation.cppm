// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

export module stf.sim:simulation;

import stf.core;
import stf.dynamics;
import stf.scenario;
import :history;

export namespace stf {

/// Which law of gravity moves the bodies.
enum class GravityModel {
    newtonian,    ///< Newton's inverse-square law
    relativistic, ///< general relativity at first post-Newtonian order (the default)
};

struct SimulationOptions {
    GravityModel model = GravityModel::relativistic;
    PpnParameters ppn{};
    /// What the motion takes into account beyond point masses: every effect this build has,
    /// unless told otherwise. An effect is used only where the bodies call for it (the Earth's
    /// shape where the Earth is, say).
    Effects effects = Effects::all_built();
    /// Integration step [s]; zero means the step the scenario suggests.
    double step = 0.0;
    /// How short a step has to be against the quickest change of any pair of bodies: at most
    /// one part in this many of it (see Simulation::next_step_size). Zero: steps are never
    /// shortened.
    double step_resolution = 32.0;
    /// Number of samples the history keeps, and the number of steps between samples.
    std::size_t history_capacity = 8192;
    int history_stride = 2;
};

/// Two bodies that have met: where a simulation of point masses ends.
struct Impact {
    std::size_t first = 0; ///< the two bodies, the lower index first
    std::size_t second = 0;
    double time = 0.0;     ///< the last instant before they touch [s since the scenario's epoch]
    double distance = 0.0; ///< between their centres then [m]: the sum of their radii, very nearly
};

/// A scenario being simulated.
///
/// The physics advances in steps with the order-8 Gauss-Legendre integrator. A step has the
/// size that is set, except while two bodies are close to each other or pass each other
/// quickly: then it is halved, as often as it takes, to stay short against the time in which
/// that pair's motion changes (see next_step_size()). The step is never shortened or
/// lengthened to keep up with the display: accuracy does not depend on the frame rate.
/// Anything shown between two steps is interpolated (see interpolate()), which affects the
/// picture only.
///
/// Bodies are points; their radii are for drawing, and for one thing more: no step is taken
/// that would put one body inside another. The simulation stops where they touch (see
/// impact()), since what a collision does is not modelled.
///
/// The result of a run depends only on the scenario, the options and the sequence of steps
/// taken; it is the same, bit for bit, every time.
class Simulation {
public:
    explicit Simulation(Scenario scenario, SimulationOptions options = {});

    // --- What is being simulated ------------------------------------------------------------

    /// The scenario as it was given: the initial conditions.
    [[nodiscard]] const Scenario& scenario() const noexcept { return scenario_; }
    [[nodiscard]] std::span<const BodyInfo> bodies() const noexcept { return scenario_.bodies; }
    [[nodiscard]] std::span<const double> gm() const noexcept { return scenario_.gm; }
    [[nodiscard]] std::size_t body_count() const noexcept { return scenario_.gm.size(); }

    // --- Where it is now --------------------------------------------------------------------

    [[nodiscard]] const State& state() const noexcept { return state_; }
    /// Coordinate time [s] since the scenario's epoch. Negative after stepping backwards.
    [[nodiscard]] double time() const noexcept { return time_.value(); }
    /// The same as a Julian date (TDB).
    [[nodiscard]] double julian_date() const noexcept;
    /// Steps taken since the start or the last reset, in either direction.
    [[nodiscard]] std::int64_t steps_taken() const noexcept { return steps_taken_; }

    /// The state and time before the latest step. Equal to the current ones before any step.
    [[nodiscard]] const State& previous_state() const noexcept { return previous_state_; }
    [[nodiscard]] double previous_time() const noexcept { return previous_time_; }

    // --- Settings ---------------------------------------------------------------------------

    [[nodiscard]] double step_size() const noexcept { return step_; }
    /// Sets the integration step [s] (positive). Takes effect with the next step.
    void set_step_size(double seconds);

    /// The length of the step that would be taken now [s]: step_size(), halved until it is at
    /// most one part in SimulationOptions::step_resolution of the shortest time in which any
    /// pair of bodies changes its motion. For a pair that is the smaller of its free-fall
    /// time sqrt(r^3 / G(m1 + m2)), which is its orbital period over 2 pi if it is on a
    /// circle, and of the time r/v in which it covers its own separation. A scenario's
    /// suggested step is an eightieth of the first, or less, to begin with, so this shortens
    /// steps only where two bodies come much closer than they started. With a thirty-second
    /// part, the order-8 integrator follows a close passage to rounding error.
    ///
    /// A step is halved forty times at most. One that is still too long then, a million
    /// million times longer than the system allows, is not taken at all: see step().
    [[nodiscard]] double next_step_size() const;
    /// The length of the latest step taken [s]; step_size() before any.
    [[nodiscard]] double last_step_size() const noexcept { return last_step_size_; }

    [[nodiscard]] GravityModel model() const noexcept { return model_; }
    [[nodiscard]] PpnParameters ppn() const noexcept { return ppn_; }
    /// Changes the law of gravity or its parameters from now on. The diagnostics restart from
    /// the present state, since each law conserves its own energy.
    void set_model(GravityModel model);
    void set_ppn(PpnParameters ppn);

    /// The effects beyond point masses that are switched on (SimulationOptions::effects).
    [[nodiscard]] Effects effects() const noexcept { return effects_; }
    /// Switches effects on and off from now on; those this build lacks stay off. The
    /// diagnostics restart from the present state, as for a change of law.
    void set_effects(Effects effects);
    /// Whether an effect acts on these bodies now: it is on, and something in the scenario is
    /// for it to act through.
    [[nodiscard]] bool acting(Effect effect) const noexcept;

    // --- Running ----------------------------------------------------------------------------

    /// Advances by one step; `direction` is +1 (forwards) or -1 (backwards in time).
    ///
    /// If the integrator reports that it did not converge (the step is far too long for the
    /// system), or the step ends with numbers that are not finite (two bodies at the same
    /// place, numbers too large to compute with), the step is undone: state and time are left
    /// as they were, and the result says so. The simulation never continues from a state it
    /// cannot vouch for. Nor does it try a
    /// step that is too long even when shortened as far as next_step_size() goes: over one
    /// that long the iteration can settle on bodies that have flown apart, which is no
    /// solution of anything. The result says "not converged" then too.
    ///
    /// Nor does it take a step that would end with one body inside another, counting each as
    /// a ball of its radius. Shorter steps are taken instead, which bring the two to where
    /// they touch; once no step is short enough, none is taken, the result says "not
    /// converged" as above, and impact() says which bodies met. Bodies that overlap from the
    /// start are let be until they have come apart.
    StepResult step(int direction = 1);

    /// The bodies whose meeting kept the latest step from being taken, if that is why it was
    /// not. Cleared by the next step that is taken (backwards, say) and by reset().
    [[nodiscard]] const std::optional<Impact>& impact() const noexcept { return impact_; }

    /// Returns to the initial conditions and clears history and diagnostics. Settings are kept.
    void reset();

    /// The result of the latest step.
    [[nodiscard]] StepResult last_step() const noexcept { return last_step_; }

    // --- For display ------------------------------------------------------------------------

    /// The state at a time between the previous and the current step, by cubic interpolation
    /// through both (positions and velocities). Times outside that interval are clamped to it.
    ///
    /// This is for drawing smooth motion when one step spans many frames. Its error is far
    /// below a pixel (millimetres for the Moon at a one-hour step); it never feeds back into
    /// the physics.
    void interpolate(double time, State& out) const;

    // --- Diagnostics ------------------------------------------------------------------------

    /// How far the conserved quantities have moved since the start (or since the law of
    /// gravity was last changed).
    [[nodiscard]] Diagnostics diagnostics() const;
    /// The conserved quantities now, defined to match the current law of gravity.
    [[nodiscard]] Invariants invariants() const;

    /// For each body, how much slower than coordinate time a clock at its centre runs now
    /// (dimensionless), and how many seconds such a clock has lost since the start.
    [[nodiscard]] std::span<const double> clock_rates() const noexcept { return clock_rate_; }
    [[nodiscard]] std::span<const double> clock_lags() const noexcept { return clock_lag_; }

    [[nodiscard]] const History& history() const noexcept { return history_; }
    [[nodiscard]] int history_stride() const noexcept { return history_stride_; }
    /// SimulationOptions::step_resolution, as the simulation was made with.
    [[nodiscard]] double step_resolution() const noexcept { return step_resolution_; }
    /// Changes how much history is kept. Clears what has been recorded.
    void configure_history(std::size_t capacity, int stride);

private:
    [[nodiscard]] ForceModel& force() noexcept;
    void make_perturbations();
    [[nodiscard]] double inverse_c2() const noexcept;
    [[nodiscard]] std::optional<Impact> met_during_step() const;
    /// The step that would be taken now, and whether it is short enough for the bodies as
    /// they are (always, unless halving it as often as allowed did not get it there).
    struct NextStep {
        double length = 0.0;
        bool short_enough = true;
    };
    [[nodiscard]] NextStep next_step() const;
    void restart_diagnostics();
    void record();

    Scenario scenario_;
    State state_;
    State previous_state_;
    CompensatedSum time_;
    double previous_time_ = 0.0;
    std::int64_t steps_taken_ = 0;
    double step_ = 0.0;
    double step_resolution_ = 0.0;
    double last_step_size_ = 0.0;
    std::optional<Impact> impact_;

    GravityModel model_;
    PpnParameters ppn_;
    NewtonianGravity newtonian_;
    PostNewtonianGravity relativistic_;
    // The law with the effects that act added to it. Its law is set again on every use, since
    // a simulation that has been copied or moved has its laws elsewhere; the perturbations are
    // on the heap and stay where they are. A copy shares them: they do not change.
    PerturbedGravity gravity_;
    Effects effects_;
    struct Acting {
        Effect effect;
        std::shared_ptr<const Perturbation> perturbation;
    };
    std::vector<Acting> perturbations_;
    GaussLegendre integrator_;
    StepResult last_step_;

    // Reference for the diagnostics.
    Invariants reference_;
    double reference_time_ = 0.0;
    double momentum_scale_ = 1.0;

    std::vector<double> clock_rate_;
    std::vector<double> clock_rate_scratch_;
    std::vector<double> clock_lag_;

    History history_;
    int history_stride_;
};

} // namespace stf
