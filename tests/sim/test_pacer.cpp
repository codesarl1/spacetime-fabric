// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <cmath>
#include <cstddef>

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;

using Catch::Matchers::WithinAbs;
using stf::Pacer;
using stf::Simulation;

namespace {

Simulation earth_moon() {
    return Simulation(*stf::make_scenario("earth-moon")); // one-hour steps
}

constexpr double hour = 3600.0;

} // namespace

TEST_CASE("the pacer turns real time into simulation steps", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    CHECK(pacer.time_warp() == 86'400.0); // a day per second
    CHECK_FALSE(pacer.paused());

    // One real second at a day per second: 24 one-hour steps.
    const Pacer::Result result = pacer.update(simulation, 1.0);
    CHECK(result.steps == 24);
    CHECK_FALSE(result.behind);
    CHECK(result.converged);
    CHECK(simulation.time() == 24.0 * hour);
    CHECK(pacer.display_time() == 24.0 * hour);
}

TEST_CASE("fractions of a step carry over from frame to frame", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    pacer.set_time_warp(hour); // one step per real second

    // 60 frames per second: a step is due every 60 frames.
    int steps = 0;
    for (int frame = 0; frame < 600; ++frame) {
        steps += pacer.update(simulation, 1.0 / 60.0).steps;
        // The simulation is at or just ahead of what is displayed, never more than a step.
        CHECK(simulation.time() >= pacer.display_time());
        CHECK(simulation.time() - pacer.display_time() < hour);
        CHECK(pacer.display_time() >= simulation.previous_time());
    }
    // Ten real seconds: ten steps, or eleven because the simulation leads the display.
    CHECK(steps >= 10);
    CHECK(steps <= 11);
    CHECK_THAT(pacer.display_time(), WithinAbs(10.0 * hour, 1e-6));
}

TEST_CASE("how the frames are divided does not change the physics", "[sim][pacer]") {
    Simulation smooth = earth_moon();
    Simulation jerky = earth_moon();
    Pacer smooth_pacer;
    Pacer jerky_pacer;

    for (int frame = 0; frame < 240; ++frame) {
        smooth_pacer.update(smooth, 1.0 / 120.0);
    }
    // The same two seconds in uneven frames.
    for (const double frame : {0.5, 0.013, 0.2, 0.787, 0.001, 0.499}) {
        jerky_pacer.update(jerky, frame);
    }
    // Both have covered two days; the leading step may differ, so compare at equal step counts.
    while (smooth.steps_taken() < jerky.steps_taken()) {
        smooth.step();
    }
    while (jerky.steps_taken() < smooth.steps_taken()) {
        jerky.step();
    }
    CHECK(smooth.steps_taken() >= 48);
    CHECK(smooth.state().position.x == jerky.state().position.x);
    CHECK(smooth.state().velocity.z == jerky.state().velocity.z);
}

TEST_CASE("a paused simulation does not move", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    pacer.set_paused(true);
    CHECK(pacer.paused());

    CHECK(pacer.update(simulation, 5.0).steps == 0);
    CHECK(simulation.time() == 0.0);
    CHECK(pacer.display_time() == 0.0);

    SECTION("single steps are taken exactly, forwards and backwards") {
        pacer.request_steps(1);
        CHECK(pacer.update(simulation, 0.016).steps == 1);
        CHECK(simulation.time() == hour);
        CHECK(pacer.display_time() == hour);
        CHECK(pacer.update(simulation, 0.016).steps == 0); // only once

        pacer.request_steps(3);
        pacer.request_steps(2);
        CHECK(pacer.update(simulation, 0.016).steps == 5);
        CHECK(simulation.time() == 6.0 * hour);

        pacer.request_steps(-2);
        CHECK(pacer.update(simulation, 0.016).steps == 2);
        CHECK(simulation.time() == 4.0 * hour);
        CHECK(pacer.display_time() == 4.0 * hour);
    }
    SECTION("resuming continues from where it stopped") {
        pacer.set_paused(false);
        pacer.update(simulation, 0.5);
        CHECK(simulation.time() == 12.0 * hour);
    }
}

TEST_CASE("zero time warp or zero elapsed time does nothing", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    CHECK(pacer.update(simulation, 0.0).steps == 0);
    CHECK(pacer.update(simulation, -1.0).steps == 0);
    pacer.set_time_warp(0.0);
    CHECK(pacer.update(simulation, 1.0).steps == 0);
    CHECK(simulation.time() == 0.0);
}

TEST_CASE("when the computer cannot keep up the pacer falls behind instead of piling up work", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    pacer.set_max_steps_per_update(10);
    CHECK(pacer.max_steps_per_update() == 10);
    pacer.set_time_warp(100.0 * 86'400.0); // a hundred days per second: 2400 steps per second

    const Pacer::Result result = pacer.update(simulation, 1.0);
    CHECK(result.steps == 10);
    CHECK(result.behind);
    // The step size was not touched, and the display did not run ahead of the physics.
    CHECK(simulation.step_size() == hour);
    CHECK(simulation.time() == 10.0 * hour);
    CHECK(pacer.display_time() == simulation.time());

    // No backlog: the next small frame asks for little.
    pacer.set_time_warp(hour);
    CHECK(pacer.update(simulation, 0.5).steps == 1);
    CHECK_FALSE(pacer.update(simulation, 0.1).behind);

    pacer.set_max_steps_per_update(0);
    CHECK(pacer.max_steps_per_update() == 1);
}

TEST_CASE("a limit on computing time also makes the pacer fall behind", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    CHECK(pacer.step_budget() == 0.0);      // no limit unless asked for
    pacer.set_time_warp(1000.0 * 86'400.0); // 24 000 steps per second asked for

    // A budget no step fits in: one step is taken all the same, so that time always advances.
    pacer.set_step_budget(1.0e-9);
    const Pacer::Result starved = pacer.update(simulation, 0.05);
    CHECK(starved.steps == 1);
    CHECK(starved.behind);
    CHECK(pacer.display_time() == simulation.time());

    // A generous budget changes nothing.
    pacer.set_step_budget(60.0);
    pacer.set_time_warp(86'400.0);
    const Pacer::Result unhurried = pacer.update(simulation, 1.0);
    CHECK(unhurried.steps == 24);
    CHECK_FALSE(unhurried.behind);

    // Requested steps are exact whatever the budget.
    pacer.set_step_budget(1.0e-9);
    pacer.request_steps(7);
    CHECK(pacer.update(simulation, 0.016).steps == 7);

    pacer.set_step_budget(-1.0);
    CHECK(pacer.step_budget() == 0.0);
}

// The limit decides when steps are computed, never what they compute.
TEST_CASE("a starved pacer follows the same trajectory", "[sim][pacer]") {
    Simulation starved = earth_moon();
    Simulation direct = earth_moon();
    Pacer pacer;
    pacer.set_step_budget(1.0e-9);
    pacer.set_time_warp(1.0e9);
    for (int frame = 0; frame < 50; ++frame) {
        pacer.update(starved, 0.016);
    }
    REQUIRE(starved.steps_taken() == 50); // one step a frame
    for (int i = 0; i < 50; ++i) {
        direct.step();
    }
    CHECK(starved.state().position.x == direct.state().position.x);
    CHECK(starved.state().velocity.y == direct.state().velocity.y);
}

TEST_CASE("a negative time warp runs the simulation backwards", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    pacer.update(simulation, 1.0); // forward a day
    REQUIRE(simulation.time() == 24.0 * hour);

    pacer.set_time_warp(-86'400.0);
    const Pacer::Result result = pacer.update(simulation, 0.5);
    CHECK(result.steps == 12);
    CHECK(simulation.time() == 12.0 * hour);
    CHECK(pacer.display_time() == 12.0 * hour);

    // Small backward frames: the display stays between the simulation's last two steps.
    for (int frame = 0; frame < 100; ++frame) {
        pacer.update(simulation, 0.001);
        CHECK(simulation.time() <= pacer.display_time());
        CHECK(pacer.display_time() <= simulation.previous_time());
    }

    // Past the starting point.
    pacer.update(simulation, 1.0);
    CHECK(simulation.time() < 0.0);
}

TEST_CASE("a failed step pauses the pacer", "[sim][pacer]") {
    Simulation simulation(*stf::make_scenario("earth-moon"), {.step_resolution = 0.0}); // steps as long as set
    Pacer pacer;
    simulation.set_step_size(80.0 * stf::constants::day); // far too long
    pacer.set_time_warp(1.0e9);

    const Pacer::Result result = pacer.update(simulation, 1.0);
    CHECK_FALSE(result.converged);
    CHECK(result.steps == 0);
    CHECK(pacer.paused());
    CHECK(simulation.time() == 0.0);
    CHECK(pacer.display_time() == 0.0);

    // The same for a step asked for by hand.
    pacer.request_steps(1);
    CHECK_FALSE(pacer.update(simulation, 0.016).converged);
    CHECK(simulation.time() == 0.0);
}

TEST_CASE("two bodies meeting pause the pacer", "[sim][pacer]") {
    stf::Scenario scenario = *stf::make_scenario("earth-moon");
    stf::scale_relative_velocity(scenario, 1, 0, 0.0); // the Moon falls straight in, in five days
    Simulation simulation(scenario);
    Pacer pacer;
    pacer.set_time_warp(10.0 * stf::constants::day);
    pacer.set_max_steps_per_update(1'000'000);
    pacer.set_step_budget(0.0);

    const Pacer::Result result = pacer.update(simulation, 1.0);
    CHECK_FALSE(result.converged);
    CHECK(result.steps > 100);
    CHECK(pacer.paused());
    REQUIRE(simulation.impact().has_value());
    CHECK(simulation.time() == simulation.impact()->time);
    CHECK(simulation.time() > 5.0 * stf::constants::day);
    CHECK(simulation.time() < 5.5 * stf::constants::day);
    CHECK(pacer.display_time() == simulation.time()); // what is shown is where it stopped
}

TEST_CASE("after a reset the pacer is told to start again", "[sim][pacer]") {
    Simulation simulation = earth_moon();
    Pacer pacer;
    pacer.update(simulation, 1.0);
    pacer.request_steps(5);

    simulation.reset();
    pacer.synchronise(simulation);
    CHECK(pacer.display_time() == 0.0);
    CHECK(pacer.update(simulation, 1.0 / 86'400.0).steps == 1); // the pending steps were dropped
}
