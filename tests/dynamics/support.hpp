// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Helpers shared by the dynamics tests.
#pragma once

#include <Eigen/Core>

#include <cstddef>
#include <span>
#include <vector>

import stf.core;
import stf.dynamics;

namespace stf::test {

/// Gravitational parameters and state of a small system.
struct System {
    std::vector<double> gm;
    State state;
};

/// Two bodies on the Keplerian orbit given by `elements` (body 2 relative to body 1), placed
/// so that the Newtonian centre of mass is at rest at the origin.
inline System two_body(double gm1, double gm2, const OrbitalElements& elements) {
    const double mu = gm1 + gm2;
    const RelativeState relative = state_from_elements(mu, elements);
    System system;
    system.gm = {gm1, gm2};
    system.state.add(-(gm2 / mu) * relative.position, -(gm2 / mu) * relative.velocity);
    system.state.add((gm1 / mu) * relative.position, (gm1 / mu) * relative.velocity);
    return system;
}

/// State of body 2 relative to body 1.
inline RelativeState relative(const State& state) {
    return {.position = state.position[1] - state.position[0], .velocity = state.velocity[1] - state.velocity[0]};
}

/// Advances the system by `steps` steps of `dt`.
inline void advance(Integrator& integrator, ForceModel& force, System& system, double dt, int steps) {
    for (int i = 0; i < steps; ++i) {
        integrator.step(force, system.gm, system.state, dt);
    }
}

/// Three bodies in dimensionless units (GM and distances of order one): a close pair with a
/// lighter third body further out, on eccentric, mutually inclined orbits, and with the whole
/// system drifting. No term of the equations vanishes by symmetry.
inline System hierarchical_triple() {
    const double gm1 = 1.0;
    const double gm2 = 0.3;
    const double gm3 = 0.05;
    const double inner_mu = gm1 + gm2;
    const double total_mu = inner_mu + gm3;

    const RelativeState inner = state_from_elements(inner_mu, {.semi_major_axis = 1.0,
                                                               .eccentricity = 0.3,
                                                               .inclination = 0.4,
                                                               .longitude_of_ascending_node = 0.3,
                                                               .argument_of_periapsis = 1.1,
                                                               .true_anomaly = 0.5});
    const RelativeState outer = state_from_elements(total_mu, {.semi_major_axis = 6.0,
                                                               .eccentricity = 0.2,
                                                               .inclination = 0.9,
                                                               .longitude_of_ascending_node = 2.0,
                                                               .argument_of_periapsis = 0.2,
                                                               .true_anomaly = 3.0});

    const Vec3 drift(0.03, -0.02, 0.01);
    const Vec3 pair_position = -(gm3 / total_mu) * outer.position;
    const Vec3 pair_velocity = -(gm3 / total_mu) * outer.velocity + drift;

    System system;
    system.gm = {gm1, gm2, gm3};
    system.state.add(pair_position - (gm2 / inner_mu) * inner.position,
                     pair_velocity - (gm2 / inner_mu) * inner.velocity);
    system.state.add(pair_position + (gm1 / inner_mu) * inner.position,
                     pair_velocity + (gm1 / inner_mu) * inner.velocity);
    system.state.add((inner_mu / total_mu) * outer.position, (inner_mu / total_mu) * outer.velocity + drift);
    return system;
}

/// Mercury's orbit around the Sun: the classic test bed, eccentric enough to be demanding.
inline OrbitalElements mercury_orbit() {
    return {.semi_major_axis = 0.38709927 * constants::au,
            .eccentricity = 0.20563593,
            .inclination = 0.1222599,
            .longitude_of_ascending_node = 0.8435309,
            .argument_of_periapsis = 0.5083233,
            .true_anomaly = 0.0};
}

} // namespace stf::test
