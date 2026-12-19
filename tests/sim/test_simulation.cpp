// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::GravityModel;
using stf::Simulation;
using stf::Vec3;

namespace {

stf::Scenario earth_moon() {
    return *stf::make_scenario("earth-moon");
}

stf::Scenario sun_earth_moon() {
    return *stf::make_scenario("sun-earth-moon");
}

bool same_state(const stf::State& a, const stf::State& b) {
    return a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z &&
           a.velocity.x == b.velocity.x && a.velocity.y == b.velocity.y && a.velocity.z == b.velocity.z;
}

double largest_difference(const stf::State& a, const stf::State& b) {
    double largest = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        largest = std::max(largest, (a.position[i] - b.position[i]).norm());
    }
    return largest;
}

} // namespace

TEST_CASE("a simulation starts at the scenario's initial conditions", "[sim][simulation]") {
    const stf::Scenario scenario = earth_moon();
    const Simulation simulation(scenario);

    CHECK(simulation.body_count() == 2);
    CHECK(simulation.bodies()[1].key == "moon");
    CHECK(same_state(simulation.state(), scenario.state));
    CHECK(same_state(simulation.previous_state(), scenario.state));
    CHECK(simulation.time() == 0.0);
    CHECK(simulation.julian_date() == scenario.epoch_jd_tdb);
    CHECK(simulation.steps_taken() == 0);
    CHECK(simulation.step_size() == scenario.suggested_step);
    CHECK(simulation.model() == GravityModel::relativistic);
    CHECK(simulation.ppn() == stf::PpnParameters{});

    // The history holds the starting point; nothing has drifted yet.
    CHECK(simulation.history().size() == 1);
    CHECK(simulation.history().time(0) == 0.0);
    const stf::Diagnostics diagnostics = simulation.diagnostics();
    CHECK(diagnostics.energy_error == 0.0);
    CHECK(diagnostics.barycenter_drift == 0.0);
}

TEST_CASE("options override the scenario's defaults", "[sim][simulation]") {
    const Simulation simulation(
        earth_moon(),
        {.model = GravityModel::newtonian, .ppn = {}, .step = 600.0, .history_capacity = 16, .history_stride = 5});
    CHECK(simulation.model() == GravityModel::newtonian);
    CHECK(simulation.step_size() == 600.0);
    CHECK(simulation.history().capacity() == 16);
    CHECK(simulation.history_stride() == 5);
}

TEST_CASE("each step advances time by the step size", "[sim][simulation]") {
    Simulation simulation(earth_moon());
    const double h = simulation.step_size();

    const stf::StepResult result = simulation.step();
    CHECK(result.converged);
    CHECK(result.iterations > 0);
    CHECK(simulation.last_step().iterations == result.iterations);
    CHECK(simulation.time() == h);
    CHECK(simulation.previous_time() == 0.0);
    CHECK(simulation.steps_taken() == 1);
    CHECK(same_state(simulation.previous_state(), simulation.scenario().state));
    CHECK_FALSE(same_state(simulation.state(), simulation.scenario().state));

    for (int i = 0; i < 23; ++i) {
        simulation.step();
    }
    CHECK(simulation.time() == 24.0 * h);
    CHECK_THAT(simulation.julian_date(), WithinAbs(simulation.scenario().epoch_jd_tdb + 1.0, 1e-9)); // h = 1 hour
}

TEST_CASE("the same steps give the same result, bit for bit", "[sim][simulation]") {
    Simulation first(sun_earth_moon());
    Simulation second(sun_earth_moon());
    for (int i = 0; i < 200; ++i) {
        first.step();
    }
    // The second run is interrupted by things that must not matter.
    for (int i = 0; i < 200; ++i) {
        second.step();
        if (i % 7 == 0) {
            (void)second.diagnostics();
            stf::State scratch;
            second.interpolate(second.time() - 100.0, scratch);
        }
    }
    CHECK(same_state(first.state(), second.state()));
    CHECK(first.time() == second.time());
}

TEST_CASE("reset returns to the start exactly", "[sim][simulation]") {
    Simulation simulation(sun_earth_moon());
    Simulation untouched(sun_earth_moon());
    for (int i = 0; i < 50; ++i) {
        simulation.step();
    }
    simulation.set_step_size(1800.0);
    simulation.reset();

    CHECK(same_state(simulation.state(), simulation.scenario().state));
    CHECK(simulation.time() == 0.0);
    CHECK(simulation.steps_taken() == 0);
    CHECK(simulation.history().size() == 1);
    CHECK(simulation.clock_lags()[1] == 0.0);
    CHECK(simulation.step_size() == 1800.0); // settings are kept

    // And the run after a reset is the run of a fresh simulation.
    simulation.set_step_size(untouched.step_size());
    for (int i = 0; i < 50; ++i) {
        simulation.step();
        untouched.step();
    }
    CHECK(same_state(simulation.state(), untouched.state()));
}

TEST_CASE("time can run backwards", "[sim][simulation]") {
    Simulation simulation(earth_moon());
    const stf::State start = simulation.state();
    const int steps = 300; // 12.5 days: half an orbit

    for (int i = 0; i < steps; ++i) {
        simulation.step(1);
    }
    CHECK(largest_difference(simulation.state(), start) > 1.0e8);
    for (int i = 0; i < steps; ++i) {
        simulation.step(-1);
    }
    CHECK(simulation.time() == 0.0);
    CHECK(simulation.steps_taken() == 2 * steps);
    // The integrator is time-symmetric: the way back retraces the way out, to rounding.
    INFO("after going out and back the bodies are " << largest_difference(simulation.state(), start) << " m off");
    CHECK(largest_difference(simulation.state(), start) < 1.0e-4);

    // Into the past of the starting point.
    simulation.step(-1);
    CHECK(simulation.time() == -simulation.step_size());
    CHECK(simulation.julian_date() < simulation.scenario().epoch_jd_tdb);
}

TEST_CASE("a step that cannot be trusted is not taken", "[sim][simulation]") {
    Simulation simulation(earth_moon(), {.step_resolution = 0.0}); // steps of the size set, whatever it is
    simulation.step();
    const stf::State before = simulation.state();
    const double time_before = simulation.time();

    simulation.set_step_size(80.0 * stf::constants::day); // three orbits of the Moon in one step
    const stf::StepResult result = simulation.step();
    CHECK_FALSE(result.converged);
    CHECK(same_state(simulation.state(), before));
    CHECK(simulation.time() == time_before);
    CHECK(simulation.steps_taken() == 1);

    // With a sensible step it carries on.
    simulation.set_step_size(3600.0);
    CHECK(simulation.step().converged);
    CHECK(simulation.time() == time_before + 3600.0);
}

TEST_CASE("a step that would end with numbers that are not finite is not taken", "[sim][simulation]") {
    // Two spacecraft at the same place (the pull between them is 0/0), or a body so far out
    // that the numbers overflow: the state is left as it was, not filled with NaN.
    stf::Scenario scenario = earth_moon();
    const bool same_place = GENERATE(true, false);
    CAPTURE(same_place);
    if (same_place) {
        for (int i = 0; i < 2; ++i) {
            stf::BodyInfo craft;
            craft.key = "craft";
            craft.kind = stf::BodyKind::spacecraft;
            stf::add_body(scenario, craft, {.position = Vec3(4.0e7, 0.0, 0.0), .velocity = Vec3(0.0, 3.0e3, 0.0)});
        }
    } else {
        // In one hour of steps the Moon would go past the largest number there is.
        scenario.state.position.set(1, Vec3(1.7e308, 0.0, 0.0));
        scenario.state.velocity.set(1, Vec3(1.0e308 / 3600.0, 0.0, 0.0));
    }
    Simulation simulation(std::move(scenario), {.step = 3600.0});
    const stf::State before = simulation.state();
    CHECK_FALSE(simulation.step().converged);
    CHECK(same_state(simulation.state(), before));
    CHECK(simulation.time() == 0.0);
    CHECK(simulation.steps_taken() == 0);
}

TEST_CASE("a simulation needs a step of some seconds", "[sim][simulation]") {
    stf::Scenario scenario = earth_moon();
    scenario.suggested_step = 0.0; // and none is set either
    CHECK_THROWS_AS(Simulation(scenario), std::invalid_argument);
    CHECK_THROWS_AS(Simulation(scenario, {.step = std::numeric_limits<double>::infinity()}), std::invalid_argument);
    CHECK_NOTHROW(Simulation(scenario, {.step = 60.0}));
}

TEST_CASE("the law of gravity can be changed while running", "[sim][simulation]") {
    Simulation relativistic(sun_earth_moon());
    Simulation newtonian(sun_earth_moon(), {.model = GravityModel::newtonian});
    Simulation switched(sun_earth_moon());
    switched.set_model(GravityModel::newtonian);
    CHECK(switched.model() == GravityModel::newtonian);

    for (int i = 0; i < 240; ++i) { // ten days
        relativistic.step();
        newtonian.step();
        switched.step();
    }
    CHECK(same_state(switched.state(), newtonian.state()));
    // Relativity moves the Earth by tens of metres in ten days.
    const double difference = (relativistic.state().position[1] - newtonian.state().position[1]).norm();
    CHECK(difference > 10.0);
    CHECK(difference < 1000.0);

    // Each law conserves its own energy; after a change the diagnostics start afresh.
    CHECK(std::abs(relativistic.diagnostics().energy_error) < 1e-13);
    CHECK(std::abs(newtonian.diagnostics().energy_error) < 1e-13);
    relativistic.set_model(GravityModel::newtonian);
    CHECK(relativistic.diagnostics().energy_error == 0.0);
    relativistic.set_ppn({.beta = 1.0, .gamma = 0.5}); // no effect on Newton's law, but allowed
    CHECK(relativistic.ppn().gamma == 0.5);
}

TEST_CASE("the conserved quantities stay put", "[sim][simulation]") {
    Simulation simulation(sun_earth_moon(), {.effects = {}}); // point masses
    for (int i = 0; i < 24 * 30; ++i) {
        simulation.step();
    }
    const stf::Diagnostics diagnostics = simulation.diagnostics();
    INFO("energy " << diagnostics.energy_error << ", momentum " << diagnostics.momentum_error << ", angular momentum "
                   << diagnostics.angular_momentum_error << ", barycentre " << diagnostics.barycenter_drift << " m");
    CHECK(std::abs(diagnostics.energy_error) < 1e-13);
    CHECK(diagnostics.momentum_error < 1e-13);
    CHECK(diagnostics.angular_momentum_error < 1e-13);
    CHECK(diagnostics.barycenter_drift < 1e-3);
    CHECK(simulation.invariants().mass > 0.0);

    // The changes in joules, newton-seconds and joule-seconds are the relative ones times the
    // quantities (the invariants are G times them; momentum is measured against the sum of
    // the bodies' own). A pulsar and its companion in steps of half an hour, a fifteenth of
    // their orbit, so that the energy changes by more than its rounding.
    Simulation fresh(*stf::make_scenario("hulse-taylor"), {.step = 1800.0});
    const stf::Invariants start = fresh.invariants(); // what the changes are counted from
    for (int i = 0; i < 96; ++i) {
        fresh.step();
    }
    const stf::Diagnostics later = fresh.diagnostics();
    INFO("energy changed by " << later.energy_error);
    REQUIRE(std::abs(later.energy_error) > 1e-14);
    CHECK_THAT(later.energy_change,
               Catch::Matchers::WithinRel(later.energy_error * std::abs(start.energy) / stf::constants::G, 1e-12));
    CHECK_THAT(later.angular_momentum_change,
               Catch::Matchers::WithinRel(
                   later.angular_momentum_error * start.angular_momentum.norm() / stf::constants::G, 1e-12));
    CHECK(later.momentum_change >= 0.0);
    CHECK(later.angular_momentum_change >= 0.0);
}

TEST_CASE("with the shapes of the bodies the orbits trade angular momentum with spins that are not modelled",
          "[sim][simulation][figures]") {
    Simulation simulation(sun_earth_moon());
    if (!simulation.acting(stf::Effect::figures)) {
        SKIP("this build has not the effect \"figures\"");
    }
    for (int i = 0; i < 24 * 30; ++i) {
        simulation.step();
    }
    const stf::Diagnostics diagnostics = simulation.diagnostics();
    INFO("energy " << diagnostics.energy_error << ", momentum " << diagnostics.momentum_error << ", angular momentum "
                   << diagnostics.angular_momentum_error << ", barycentre " << diagnostics.barycenter_drift << " m");
    // The pull of each shape and its reaction are equal and opposite: momentum is kept, and
    // the barycentre goes on as it went.
    CHECK(diagnostics.momentum_error < 1e-13);
    CHECK(diagnostics.barycenter_drift < 1e-3);
    // The pulls are not along the line between the bodies: they turn the orbits, and the
    // Earth's spin, which would take up what the orbits lose, is not modelled. And the Earth's
    // axis moves, so that the energy of the orbits is not quite kept either.
    CHECK(diagnostics.angular_momentum_error > 1e-13);
    CHECK(diagnostics.angular_momentum_error < 1e-10);
    CHECK(std::abs(diagnostics.energy_error) < 1e-12);

    // Switched off, they are kept again from then on.
    simulation.set_effects({});
    CHECK_FALSE(simulation.acting(stf::Effect::figures));
    for (int i = 0; i < 24 * 30; ++i) {
        simulation.step();
    }
    CHECK(simulation.diagnostics().angular_momentum_error < 1e-13);
}

TEST_CASE("the history samples the run at a fixed stride", "[sim][simulation]") {
    Simulation simulation(earth_moon(), {.history_capacity = 8, .history_stride = 3});
    const double h = simulation.step_size();
    for (int i = 0; i < 9; ++i) {
        simulation.step();
    }
    // The start, then steps 3, 6 and 9.
    const stf::History& history = simulation.history();
    REQUIRE(history.size() == 4);
    CHECK(history.time(0) == 0.0);
    CHECK(history.time(1) == 3.0 * h);
    CHECK(history.time(3) == 9.0 * h);
    CHECK(history.position(3, 1) == simulation.state().position[1]);

    SECTION("it keeps only the newest samples") {
        for (int i = 0; i < 60; ++i) {
            simulation.step();
        }
        REQUIRE(history.size() == 8);
        CHECK(history.time(7) == 69.0 * h);
        CHECK(history.time(0) == 48.0 * h);
    }
    SECTION("going backwards rewinds the trail") {
        for (int i = 0; i < 6; ++i) {
            simulation.step(-1);
        }
        // Back at step 3: the samples of steps 6 and 9 are gone.
        REQUIRE(history.size() == 2);
        CHECK(history.time(0) == 0.0);
        CHECK(history.time(1) == 3.0 * h);

        // On into the past: the trail now leads backwards from the start.
        for (int i = 0; i < 9; ++i) {
            simulation.step(-1);
        }
        REQUIRE(history.size() >= 2);
        CHECK(history.time(history.size() - 1) == -6.0 * h);
        for (std::size_t i = 1; i < history.size(); ++i) {
            CHECK(history.time(i) < history.time(i - 1)); // one direction only
        }
    }
    SECTION("reconfiguring starts a new record from the present") {
        simulation.configure_history(100, 1);
        CHECK(simulation.history().capacity() == 100);
        REQUIRE(simulation.history().size() == 1);
        CHECK(simulation.history().time(0) == simulation.time());
        simulation.step();
        CHECK(simulation.history().size() == 2);
    }
}

TEST_CASE("interpolation between steps is accurate to millimetres", "[sim][simulation]") {
    Simulation coarse(earth_moon()); // one-hour steps
    Simulation fine(earth_moon(), {.step = 900.0});
    for (int i = 0; i < 10; ++i) {
        coarse.step();
    }
    for (int i = 0; i < 40; ++i) {
        fine.step();
    }
    REQUIRE(coarse.time() == fine.time());

    stf::State shown;
    SECTION("at the ends of the interval it returns the computed states") {
        coarse.interpolate(coarse.time(), shown);
        CHECK(largest_difference(shown, coarse.state()) == 0.0);
        coarse.interpolate(coarse.previous_time(), shown);
        CHECK(largest_difference(shown, coarse.previous_state()) == 0.0);
    }
    SECTION("outside the interval it holds the nearest end") {
        coarse.interpolate(coarse.time() + 1.0e6, shown);
        CHECK(largest_difference(shown, coarse.state()) == 0.0);
        coarse.interpolate(-1.0e6, shown);
        CHECK(largest_difference(shown, coarse.previous_state()) == 0.0);
    }
    SECTION("in between it matches a simulation that computed those instants") {
        // Quarter, half and three quarters of the way through the coarse simulation's next step.
        coarse.step();
        for (int quarter = 1; quarter <= 3; ++quarter) {
            fine.step();
            coarse.interpolate(fine.time(), shown);
            const double error = largest_difference(shown, fine.state());
            INFO("interpolation error at " << quarter << "/4 of the step: " << error << " m");
            CHECK(error < 0.05); // on an orbit 384 000 km across
            const double velocity_error = (shown.velocity[1] - fine.state().velocity[1]).norm();
            CHECK(velocity_error < 1e-4); // the Moon moves at 1 km/s
        }
    }
    SECTION("before the first step there is nothing to interpolate") {
        const Simulation fresh(earth_moon());
        fresh.interpolate(123.0, shown);
        CHECK(same_state(shown, fresh.state()));
    }
}

// The centre of the Earth, in the Sun's potential and moving at 30 km/s, loses 1.5e-8 of every
// second (the IAU constant L_C is the long-term mean, 1.48e-8; in January the Earth is closest
// to the Sun and the rate is a few percent above it).
TEST_CASE("each body's clock falls behind coordinate time", "[sim][simulation][clocks]") {
    Simulation simulation(sun_earth_moon());
    const std::size_t earth = 1;
    CHECK_THAT(simulation.clock_rates()[earth], WithinRel(stf::constants::L_C, 0.05));
    CHECK(simulation.clock_lags()[earth] == 0.0);

    const int steps = 24 * 10;
    for (int i = 0; i < steps; ++i) {
        simulation.step();
    }
    const double elapsed = simulation.time();
    const double lag = simulation.clock_lags()[earth];
    INFO("after " << elapsed / stf::constants::day << " days the Earth's clock is " << lag * 1e3 << " ms behind");
    CHECK_THAT(lag, WithinRel(stf::constants::L_C * elapsed, 0.05)); // about 13 ms in ten days

    // The Sun barely moves and sits in the shallow potential of the planets: its clock is
    // almost coordinate time. The Moon shares the Earth's rate to a percent.
    CHECK(simulation.clock_lags()[0] < 1e-3 * lag);
    CHECK_THAT(simulation.clock_lags()[2], WithinRel(lag, 0.02));

    // Newtonian gravity has no time dilation.
    Simulation newtonian(sun_earth_moon(), {.model = GravityModel::newtonian});
    newtonian.step();
    CHECK(newtonian.clock_rates()[earth] == 0.0);
    CHECK(newtonian.clock_lags()[earth] == 0.0);

    // Nor does it once chosen in the middle of a run: the clocks stop falling behind at once,
    // and keep what they had lost.
    simulation.set_model(GravityModel::newtonian);
    CHECK(simulation.clock_rates()[earth] == 0.0);
    simulation.step();
    CHECK(simulation.clock_lags()[earth] == lag);
    simulation.set_model(GravityModel::relativistic);
    CHECK_THAT(simulation.clock_rates()[earth], WithinRel(stf::constants::L_C, 0.05));
}

TEST_CASE("the scenarios of the solar system take their steps whole", "[sim][simulation][steps]") {
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        if (info.group != "Solar system") {
            continue; // stars that pass close to black holes are what the shortening is for
        }
        CAPTURE(info.key);
        Simulation shortening(*stf::make_scenario(info.key));
        Simulation fixed(*stf::make_scenario(info.key), {.step_resolution = 0.0});
        CHECK(shortening.last_step_size() == shortening.step_size());
        for (int i = 0; i < 1500; ++i) { // two months: the Moon through perigee twice
            REQUIRE(shortening.next_step_size() == shortening.step_size());
            REQUIRE(shortening.step().converged);
            REQUIRE(shortening.last_step_size() == shortening.step_size());
            REQUIRE(fixed.step().converged);
        }
        // So nothing has changed for them: the same numbers as with steps that are never shortened.
        CHECK(same_state(shortening.state(), fixed.state()));
        CHECK(shortening.time() == fixed.time());
    }
}

TEST_CASE("a step too long for a close pair is halved until it is short enough", "[sim][simulation][steps]") {
    Simulation simulation(earth_moon());
    const stf::State& state = simulation.state();
    const double mu = simulation.gm()[0] + simulation.gm()[1];
    const double apart = (state.position[1] - state.position[0]).norm();
    const double speed = (state.velocity[1] - state.velocity[0]).norm();
    const double quickest = std::min(std::sqrt(apart * apart * apart / mu), apart / speed);

    simulation.set_step_size(80.0 * stf::constants::day); // three orbits of the Moon
    const double length = simulation.next_step_size();
    CHECK(length <= quickest / 32.0);
    CHECK(2.0 * length > quickest / 32.0); // halved no more often than it takes
    const double halvings = std::log2(80.0 * stf::constants::day / length);
    CHECK(halvings == std::round(halvings));
    CHECK(halvings >= 1.0);
    CHECK(simulation.step_size() == 80.0 * stf::constants::day); // what is set stays set

    REQUIRE(simulation.step().converged);
    CHECK(simulation.last_step_size() == length);
    CHECK(simulation.time() == length);
    REQUIRE(simulation.step(-1).converged);
    CHECK(simulation.time() == 0.0);

    // Asked not to, it does not; and the result is the other one.
    Simulation fixed(earth_moon(), {.step = 7200.0, .step_resolution = 0.0});
    CHECK(fixed.next_step_size() == 7200.0);
    // Bodies without mass do nothing to each other, however close: nothing to be short against.
    stf::Scenario dust = earth_moon();
    stf::set_gm(dust, 0, 0.0);
    stf::set_gm(dust, 1, 0.0);
    Simulation drifting(dust, {.step = 1.0e9});
    CHECK(drifting.next_step_size() == 1.0e9);
}

TEST_CASE("a step too long however often it is halved is not tried", "[sim][simulation][steps]") {
    Simulation simulation(earth_moon(), {.step = 3600.0});
    REQUIRE(simulation.step().converged);
    const stf::State before = simulation.state();
    const double mu = simulation.gm()[0] + simulation.gm()[1];
    const double apart = (before.position[1] - before.position[0]).norm();
    const double speed = (before.velocity[1] - before.velocity[0]).norm();
    const double quickest = std::min(std::sqrt(apart * apart * apart / mu), apart / speed);
    const double proper = 0.9 * quickest / 32.0;

    // Forty halvings make a step a million million times shorter. One that is twice too long
    // even then would be iterated on bodies that fly apart in straight lines over it, and
    // that iteration settles: on no solution of anything. It is not tried.
    simulation.set_step_size(2.0 * std::exp2(40.0) * proper);
    CHECK(simulation.next_step_size() == 2.0 * proper);
    for (const int direction : {1, -1}) {
        const stf::StepResult result = simulation.step(direction);
        CHECK_FALSE(result.converged);
        CHECK(result.iterations == 0);
        CHECK(same_state(simulation.state(), before));
        CHECK(simulation.time() == 3600.0);
        CHECK(simulation.steps_taken() == 1);
        CHECK_FALSE(simulation.impact().has_value());
    }
    // Far longer still: the same. (This one, taken, ended with twice the energy it began with.)
    simulation.set_step_size(1.0e24);
    CHECK_FALSE(simulation.step().converged);
    CHECK(same_state(simulation.state(), before));

    // One that forty halvings do bring down is taken, at the length they bring it to.
    simulation.set_step_size(std::exp2(40.0) * proper);
    REQUIRE(simulation.step().converged);
    CHECK(simulation.last_step_size() == proper);
    CHECK(simulation.time() == 3600.0 + proper);

    // Asked not to shorten steps, the simulation tries what it is given, and the integrator
    // says whether it could ("a step that cannot be trusted is not taken").
    Simulation fixed(earth_moon(), {.step = 3600.0, .step_resolution = 0.0});
    CHECK(fixed.step().converged);
}

TEST_CASE("the step is held against the time to fall together and against the time to cross",
          "[sim][simulation][steps]") {
    // At rest beside each other, two bodies have only the time they would take to fall together.
    stf::Scenario still = earth_moon();
    stf::scale_relative_velocity(still, 1, 0, 0.0);
    const double mu = still.gm[0] + still.gm[1];
    const double apart = stf::relative_state(still, 1, 0).position.norm();
    const double fall = std::sqrt(apart * apart * apart / mu);
    Simulation falling(still, {.step = 0.9 * fall});
    CHECK(falling.next_step_size() == 0.9 * fall / 32.0); // halved five times

    // Passing each other at a hundred times the Moon's speed, they have the time it takes
    // them to cross the distance between them, which is far shorter.
    stf::Scenario passing = earth_moon();
    stf::scale_relative_velocity(passing, 1, 0, 100.0);
    const double cross = apart / stf::relative_state(passing, 1, 0).velocity.norm();
    REQUIRE(cross < fall / 50.0);
    Simulation crossing(passing, {.step = 0.9 * cross});
    CHECK(crossing.next_step_size() == 0.9 * cross / 32.0);

    // A resolution that is no number of steps asks for none: the step is taken whole.
    Simulation unasked(still, {.step = 0.9 * fall, .step_resolution = -32.0});
    CHECK(unasked.next_step_size() == 0.9 * fall);
}

TEST_CASE("an orbit that comes close is followed to rounding error", "[sim][simulation][steps]") {
    // The Moon with three tenths of its speed: an orbit of eccentricity 0.91 that passes
    // 18 000 km from the Earth's centre, in a third of the time it takes a low satellite.
    stf::Scenario scenario = earth_moon();
    stf::scale_relative_velocity(scenario, 1, 0, 0.3);
    const stf::RelativeState start = stf::relative_state(scenario, 1, 0);
    const double mu = scenario.gm[0] + scenario.gm[1];
    const stf::OrbitalElements elements = stf::elements_from_state(mu, start);
    REQUIRE(elements.eccentricity > 0.9);
    REQUIRE(elements.semi_major_axis * (1.0 - elements.eccentricity) > 1.5e7);
    const double period = stf::orbital_period(mu, elements.semi_major_axis);

    // Three times around, with Newton's gravity, which has an exact solution to compare with.
    const auto run = [&](double resolution) {
        Simulation simulation(scenario,
                              {.model = stf::GravityModel::newtonian, .effects = {}, .step_resolution = resolution});
        while (simulation.time() < 3.0 * period) {
            REQUIRE(simulation.step().converged);
        }
        return simulation;
    };
    const Simulation shortening = run(32.0);
    const stf::RelativeState exact = stf::propagate_kepler(mu, start, shortening.time());
    const Vec3 arrived = shortening.state().position[1] - shortening.state().position[0];
    CHECK((arrived - exact.position).norm() < 1.0e-4); // metres, of 400 000 km
    CHECK(std::abs(shortening.diagnostics().energy_error) < 1.0e-13);
    CHECK(shortening.steps_taken() < 3000); // and that with few more steps than the 800 of the size set

    // With steps of that size throughout, the passage is not resolved: kilometres off.
    const Simulation fixed = run(0.0);
    const stf::RelativeState there = stf::propagate_kepler(mu, start, fixed.time());
    CHECK(((fixed.state().position[1] - fixed.state().position[0]) - there.position).norm() > 1.0e4);
    CHECK(std::abs(fixed.diagnostics().energy_error) > 1.0e-6);
}

TEST_CASE("bodies that meet stop the simulation where they touch", "[sim][simulation][impact]") {
    // The Moon stopped in its orbit: it falls straight to the Earth.
    stf::Scenario scenario = earth_moon();
    stf::scale_relative_velocity(scenario, 1, 0, 0.0);
    const double mu = scenario.gm[0] + scenario.gm[1];
    const double apart = stf::relative_state(scenario, 1, 0).position.norm();
    const double touching = scenario.bodies[0].radius + scenario.bodies[1].radius;
    // Two points falling together from rest take, to come from `apart` to `touching`
    // (a Kepler orbit flattened to a line):
    const double part = touching / apart;
    const double fall =
        std::sqrt(apart * apart * apart / (2.0 * mu)) * (std::acos(std::sqrt(part)) + std::sqrt(part * (1.0 - part)));
    REQUIRE(fall > 4.0 * stf::constants::day);
    REQUIRE(fall < 6.0 * stf::constants::day);

    Simulation simulation(scenario, {.model = stf::GravityModel::newtonian, .effects = {}}); // points
    CHECK_FALSE(simulation.impact().has_value());
    int steps = 0;
    while (simulation.step().converged) {
        REQUIRE(++steps < 100'000);
        REQUIRE_FALSE(simulation.impact().has_value());
    }
    REQUIRE(simulation.impact().has_value());
    const stf::Impact impact = *simulation.impact();
    CHECK(impact.first == 0);
    CHECK(impact.second == 1);
    CHECK(impact.time == simulation.time());
    CHECK_THAT(impact.time, WithinRel(fall, 1e-7));
    const double distance = (simulation.state().position[1] - simulation.state().position[0]).norm();
    CHECK(impact.distance == distance);
    CHECK(distance >= touching);
    CHECK(distance < touching * (1.0 + 1.0e-6)); // within metres of touching
    // Their speed there is what the energy of the fall says.
    const double speed = (simulation.state().velocity[1] - simulation.state().velocity[0]).norm();
    CHECK_THAT(speed, WithinRel(std::sqrt(2.0 * mu * (1.0 / distance - 1.0 / apart)), 1e-9));
    CHECK(speed > 9000.0);

    // Asked again, it stays there: the same state, the same instant.
    const stf::State there = simulation.state();
    const double then = simulation.time();
    const std::int64_t taken = simulation.steps_taken();
    CHECK_FALSE(simulation.step().converged);
    CHECK(same_state(simulation.state(), there));
    CHECK(simulation.time() == then);
    CHECK(simulation.steps_taken() == taken);
    CHECK(simulation.impact().has_value());

    // Back in time it can go, and then they are apart again.
    REQUIRE(simulation.step(-1).converged);
    CHECK_FALSE(simulation.impact().has_value());
    CHECK(simulation.time() < then);
    CHECK((simulation.state().position[1] - simulation.state().position[0]).norm() > touching);
    // Forwards again, they meet again.
    while (simulation.step().converged) {
        REQUIRE(++steps < 200'000);
    }
    REQUIRE(simulation.impact().has_value());
    CHECK_THAT(simulation.impact()->time, WithinRel(fall, 1e-7));

    // Starting over forgets it.
    simulation.reset();
    CHECK_FALSE(simulation.impact().has_value());
    CHECK(simulation.step().converged);

    // With general relativity it ends the same way, and (so weak is gravity here) within
    // milliseconds of the same instant.
    Simulation relativistic(scenario, {.effects = {}});
    while (relativistic.step().converged) {
        REQUIRE(++steps < 400'000);
    }
    REQUIRE(relativistic.impact().has_value());
    CHECK_THAT(relativistic.impact()->time, WithinRel(fall, 1e-7));
}

TEST_CASE("bodies that overlap from the start are let be until they have come apart", "[sim][simulation][impact]") {
    // The Moon's centre 7000 km from the Earth's, inside where the two would touch, leaving
    // at twice the speed of escape.
    stf::Scenario scenario = earth_moon();
    const Vec3 outwards = stf::relative_state(scenario, 1, 0).position.normalized();
    stf::set_relative_state(scenario, 1, 0, {.position = 7.0e6 * outwards, .velocity = 22.0e3 * outwards});
    const double touching = scenario.bodies[0].radius + scenario.bodies[1].radius;
    REQUIRE(touching > 7.0e6);

    Simulation simulation(scenario);
    double distance = 7.0e6;
    for (int i = 0; i < 400; ++i) {
        REQUIRE(simulation.step().converged);
        REQUIRE_FALSE(simulation.impact().has_value());
        const double now = (simulation.state().position[1] - simulation.state().position[0]).norm();
        REQUIRE(now > distance);
        distance = now;
    }
    CHECK(distance > touching);

    // Bodies with no size never touch.
    stf::Scenario points = earth_moon();
    points.bodies[0].radius = 0.0;
    points.bodies[1].radius = 0.0;
    stf::scale_relative_velocity(points, 1, 0, 0.1); // to pass 1900 km from the Earth's centre
    Simulation passing(points, {.model = stf::GravityModel::newtonian, .effects = {}});
    double closest = 1.0e30;
    while (passing.time() < 6.0 * stf::constants::day) {
        REQUIRE(passing.step().converged);
        closest = std::min(closest, (passing.state().position[1] - passing.state().position[0]).norm());
    }
    CHECK_FALSE(passing.impact().has_value());
    CHECK(closest < 2.5e6);
    CHECK(closest > 1.9e6);
    CHECK(std::abs(passing.diagnostics().energy_error) < 1.0e-12);
}
