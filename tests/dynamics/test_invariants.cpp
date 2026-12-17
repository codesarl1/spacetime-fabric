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
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "support.hpp"

import stf.core;
import stf.dynamics;
import stf.kernels;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Invariants;
using stf::Vec3;
using stf::test::hierarchical_triple;
using stf::test::System;

namespace {

// How far the conserved quantities stray from their initial values during a run.
struct Drift {
    double energy = 0.0;           // relative to the Newtonian energy
    double momentum = 0.0;         // relative to sum of |momenta|
    double angular_momentum = 0.0; // relative
    double barycenter = 0.0;       // departure from uniform motion, relative to system size
};

double momentum_scale(const System& system) {
    double scale = 0.0;
    for (std::size_t i = 0; i < system.gm.size(); ++i) {
        scale += system.gm[i] * system.state.velocity[i].norm();
    }
    return scale;
}

// Integrates `system` under `force` and measures the drift of the invariants defined by
// (ppn, inverse_c2), which need not be the ones the force model conserves.
Drift measure_drift(System system, stf::ForceModel& force, double dt, int steps, stf::PpnParameters ppn,
                    double inverse_c2, double system_size) {
    stf::GaussLegendre integrator(4);
    const Invariants initial = stf::invariants(system.gm, system.state, ppn, inverse_c2);
    const double energy_scale = std::abs(stf::invariants(system.gm, system.state, {}, 0.0).energy);
    const double p_scale = momentum_scale(system);

    Drift drift;
    for (int i = 1; i <= steps; ++i) {
        const stf::StepResult result = integrator.step(force, system.gm, system.state, dt);
        REQUIRE(result.converged);
        const Invariants now = stf::invariants(system.gm, system.state, ppn, inverse_c2);
        const Vec3 expected_barycenter = initial.barycenter() + initial.barycenter_velocity() * (dt * i);
        drift.energy = std::max(drift.energy, std::abs(now.energy - initial.energy) / energy_scale);
        drift.momentum = std::max(drift.momentum, (now.momentum - initial.momentum).norm() / p_scale);
        drift.angular_momentum =
            std::max(drift.angular_momentum,
                     (now.angular_momentum - initial.angular_momentum).norm() / initial.angular_momentum.norm());
        drift.barycenter = std::max(drift.barycenter, (now.barycenter() - expected_barycenter).norm() / system_size);
    }
    return drift;
}

} // namespace

TEST_CASE("Newtonian invariants of two bodies match a hand calculation", "[dynamics][invariants]") {
    System system;
    system.gm = {3.0, 1.0};
    system.state.add(Vec3(1.0, 0.0, 0.0), Vec3(0.0, 2.0, 0.0));
    system.state.add(Vec3(-3.0, 0.0, 0.0), Vec3(0.0, -6.0, 0.0));

    const Invariants result = stf::invariants(system.gm, system.state, {}, 0.0);
    // Kinetic 3*4/2 + 1*36/2 = 24, potential -3*1/4.
    CHECK_THAT(result.energy, WithinRel(23.25, 1e-15));
    CHECK(result.momentum == Vec3::Zero());
    CHECK(result.angular_momentum.isApprox(Vec3(0.0, 0.0, 24.0), 1e-15));
    CHECK(result.mass_moment == Vec3::Zero());
    CHECK(result.mass == 4.0);
    CHECK(result.barycenter() == Vec3::Zero());
}

TEST_CASE("post-Newtonian invariants differ from the Newtonian ones by terms of order 1/c^2",
          "[dynamics][invariants]") {
    const System system = hierarchical_triple();
    const Invariants newtonian = stf::invariants(system.gm, system.state, {}, 0.0);
    const Invariants weak = stf::invariants(system.gm, system.state, {}, 1.0e-4);
    const Invariants weaker = stf::invariants(system.gm, system.state, {}, 0.5e-4);

    // Halving 1/c^2 halves every correction.
    CHECK_THAT((weaker.energy - newtonian.energy) / (weak.energy - newtonian.energy), WithinRel(0.5, 1e-9));
    CHECK_THAT((weaker.mass - newtonian.mass) / (weak.mass - newtonian.mass), WithinRel(0.5, 1e-9));
    CHECK_THAT((weaker.momentum - newtonian.momentum).norm() / (weak.momentum - newtonian.momentum).norm(),
               WithinRel(0.5, 1e-9));
    CHECK_THAT((weaker.angular_momentum - newtonian.angular_momentum).norm() /
                   (weak.angular_momentum - newtonian.angular_momentum).norm(),
               WithinRel(0.5, 1e-9));
}

TEST_CASE("Newtonian gravity conserves the Newtonian invariants to rounding level", "[dynamics][invariants]") {
    stf::NewtonianGravity force(&stf::kernels::reference());
    // About eleven orbits of the close pair, 275 steps each.
    const Drift drift = measure_drift(hierarchical_triple(), force, 0.02, 3000, {}, 0.0, 6.0);
    INFO("energy " << drift.energy << ", momentum " << drift.momentum << ", angular momentum " << drift.angular_momentum
                   << ", barycentre " << drift.barycenter);

    CHECK(drift.energy < 1e-13);
    CHECK(drift.momentum < 1e-13);
    CHECK(drift.angular_momentum < 1e-13);
    CHECK(drift.barycenter < 1e-13);
}

// The decisive test of the post-Newtonian invariants against the equations of motion, which
// come from a different source (the JPL ephemeris paper). Relativity is exaggerated by lowering
// c until (v/c)^2 is about 0.3 %. If every 1/c^2 term of an invariant is right, what remains
// is the neglected second order, so its drift falls 16-fold when c doubles. A wrong
// coefficient would leave a drift that falls only 4-fold.
TEST_CASE("the equations of motion conserve the post-Newtonian invariants up to second order",
          "[dynamics][invariants][relativity]") {
    const stf::PpnParameters ppn = GENERATE(stf::PpnParameters{1.0, 1.0}, stf::PpnParameters{1.4, 0.6});
    CAPTURE(ppn.beta, ppn.gamma);

    const double c = 20.0;
    const auto drift_at = [&](double speed_of_light) {
        stf::PostNewtonianGravity force(ppn, speed_of_light, &stf::kernels::reference());
        return measure_drift(hierarchical_triple(), force, 0.02, 1500, ppn, 1.0 / (speed_of_light * speed_of_light),
                             6.0);
    };
    const Drift slow_light = drift_at(c);
    const Drift fast_light = drift_at(2.0 * c);
    INFO("c = 20: energy " << slow_light.energy << ", momentum " << slow_light.momentum << ", angular momentum "
                           << slow_light.angular_momentum << ", barycentre " << slow_light.barycenter);
    INFO("ratios when c doubles: energy "
         << slow_light.energy / fast_light.energy << ", momentum " << slow_light.momentum / fast_light.momentum
         << ", angular momentum " << slow_light.angular_momentum / fast_light.angular_momentum << ", barycentre "
         << slow_light.barycenter / fast_light.barycenter);

    for (const double ratio :
         {slow_light.energy / fast_light.energy, slow_light.momentum / fast_light.momentum,
          slow_light.angular_momentum / fast_light.angular_momentum, slow_light.barycenter / fast_light.barycenter}) {
        CHECK(ratio > 11.0);
        CHECK(ratio < 23.0);
    }

    // For contrast: the Newtonian energy is not conserved by relativistic motion, and its
    // variation is of first order (it falls only 4-fold).
    const auto newtonian_energy_drift = [&](double speed_of_light) {
        stf::PostNewtonianGravity force(ppn, speed_of_light, &stf::kernels::reference());
        return measure_drift(hierarchical_triple(), force, 0.02, 1500, {}, 0.0, 6.0).energy;
    };
    const double first_order_ratio = newtonian_energy_drift(c) / newtonian_energy_drift(2.0 * c);
    INFO("Newtonian energy ratio when c doubles: " << first_order_ratio);
    CHECK(first_order_ratio > 3.0);
    CHECK(first_order_ratio < 5.0);
    CHECK(slow_light.energy < 0.05 * newtonian_energy_drift(c));
}

TEST_CASE("with the real speed of light the post-Newtonian energy is conserved to rounding level",
          "[dynamics][invariants][relativity]") {
    using namespace stf::constants;
    // Sun, Earth and Moon, roughly; an eccentric Earth orbit makes the relativistic terms vary.
    System system;
    system.gm = {de440::gm_sun, de440::gm_earth, de440::gm_moon};
    const stf::RelativeState earth =
        stf::state_from_elements(de440::gm_sun + de440::gm_earth_moon_barycenter,
                                 {.semi_major_axis = au, .eccentricity = 0.3, .inclination = 0.0, .true_anomaly = 0.3});
    const stf::RelativeState moon = stf::state_from_elements(
        de440::gm_earth_moon_barycenter,
        {.semi_major_axis = 3.844e8, .eccentricity = 0.055, .inclination = 0.09, .true_anomaly = 1.0});
    system.state.add(Vec3::Zero(), Vec3::Zero());
    system.state.add(earth.position, earth.velocity);
    system.state.add(earth.position + moon.position, earth.velocity + moon.velocity);
    stf::move_to_barycenter(system.gm, system.state);

    const double hour = 3600.0;
    const int steps = 24 * 120; // 120 days: the Earth passes perihelion

    stf::PostNewtonianGravity force({}, c, &stf::kernels::reference());
    const Drift relativistic = measure_drift(system, force, hour, steps, {}, 1.0 / c2, au);
    const Drift newtonian_formula = measure_drift(system, force, hour, steps, {}, 0.0, au);
    INFO("post-Newtonian energy drift " << relativistic.energy << ", Newtonian formula " << newtonian_formula.energy);

    CHECK(relativistic.energy < 1e-14);
    CHECK(relativistic.momentum < 1e-14);
    CHECK(relativistic.angular_momentum < 1e-14);
    CHECK(relativistic.barycenter < 1e-14);
    // The Newtonian formula misses the relativistic terms: a visible variation of order 1e-9.
    CHECK(newtonian_formula.energy > 100.0 * relativistic.energy);
}

TEST_CASE("move_to_barycenter puts the barycentre at rest at the origin", "[dynamics][invariants]") {
    const double inverse_c2 = GENERATE(0.0, 1.0 / 400.0, 1.0 / stf::constants::c2);
    CAPTURE(inverse_c2);

    System system = hierarchical_triple();
    stf::move_to_barycenter(system.gm, system.state, {}, inverse_c2);
    const Invariants result = stf::invariants(system.gm, system.state, {}, inverse_c2);

    CHECK(result.barycenter().norm() < 1e-14 * 6.0);
    CHECK(result.momentum.norm() < 1e-14 * momentum_scale(system));

    // The shape of the system is untouched: relative positions are the same.
    const System original = hierarchical_triple();
    CHECK(((system.state.position[1] - system.state.position[0]) -
           (original.state.position[1] - original.state.position[0]))
              .norm() < 1e-14);
}

TEST_CASE("move_to_barycenter leaves bodies without mass where they are", "[dynamics][invariants]") {
    // They have no barycentre: its formula is 0 / 0.
    System system = hierarchical_triple();
    std::ranges::fill(system.gm, 0.0);
    const System original = hierarchical_triple();
    stf::move_to_barycenter(system.gm, system.state);
    for (std::size_t i = 0; i < system.state.size(); ++i) {
        CHECK(system.state.position[i] == original.state.position[i]);
        CHECK(system.state.velocity[i] == original.state.velocity[i]);
    }
}
