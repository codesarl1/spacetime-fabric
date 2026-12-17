// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The engine of Spacetime Fabric from C++, as modules: how slow the clocks of the Sun, the
// Earth and the Moon run, and how much slower a clock on the ground runs than one far from
// everything.
//
// Needs the installed package: see examples/CMakeLists.txt.
#include <Eigen/Core>

#include <cstddef>
#include <print>
#include <span>
#include <vector>

import stf.engine;

int main() {
    auto scenario = stf::make_scenario("sun-earth-moon");
    if (!scenario) {
        std::println(stderr, "error: {}", scenario.error());
        return 1;
    }
    stf::Simulation simulation(std::move(*scenario));
    while (simulation.time() < 30.0 * stf::constants::day) {
        if (!simulation.step().converged) {
            std::println(stderr, "error: a step did not converge");
            return 1;
        }
    }
    std::println("{}, {} later ({} steps)", simulation.scenario().name, stf::format_duration(simulation.time()),
                 simulation.steps_taken());

    // Each body's own clock, against the time of the coordinates: slow for how fast the body
    // moves and for the gravity of the others. (Its own gravity is left out: that part is
    // the same for everything on it, and is how clocks on it are set.)
    const std::span<const stf::BodyInfo> bodies = simulation.bodies();
    for (std::size_t body = 0; body < bodies.size(); ++body) {
        std::println("  the clock of the {:<5} runs slow by {:.4e} and has lost {:.3f} ms", bodies[body].name,
                     simulation.clock_rates()[body], 1.0e3 * simulation.clock_lags()[body]);
    }

    // The field at a place: on the ground, on the side of the Earth away from the Sun.
    std::vector<double> radii;
    for (const stf::BodyInfo& body : bodies) {
        radii.push_back(body.radius);
    }
    const stf::FieldSources sources = {.gm = simulation.gm(),
                                       .position = simulation.state().position.view(),
                                       .velocity = simulation.state().velocity.view(),
                                       .radius = radii};
    const stf::Vec3 earth = simulation.state().position[1];
    const stf::Vec3 away = (earth - simulation.state().position[0]).normalized();
    const stf::LocalField field = stf::local_field(sources, earth + bodies[1].radius * away);
    std::println("  on the ground at midnight, gravity alone slows a clock by {:.4e}",
                 field.potential / stf::constants::c2);

    const stf::Diagnostics diagnostics = simulation.diagnostics();
    std::println("  the energy changed by {:.1e} of its size", diagnostics.energy_error);
    return 0;
}
