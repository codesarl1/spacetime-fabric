// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Helpers shared by the spacetime tests.
#pragma once

#include <Eigen/Core>

#include <cstddef>
#include <vector>

import stf.core;
import stf.kernels;
import stf.spacetime;

namespace stf::test {

/// Moving bodies that own their storage. Units are whatever the test chooses.
struct Bodies {
    std::vector<double> gm;
    Vec3Array position;
    Vec3Array velocity;
    std::vector<double> radius;

    void add(double mass, const Vec3& where, const Vec3& speed = Vec3::Zero(), double size = 0.0) {
        gm.push_back(mass);
        position.push_back(where);
        velocity.push_back(speed);
        radius.push_back(size);
    }

    [[nodiscard]] FieldSources sources() const {
        return {.gm = gm, .position = position.view(), .velocity = velocity.view(), .radius = radius};
    }

    /// Newtonian accelerations of the bodies due to each other.
    [[nodiscard]] Vec3Array accelerations() const {
        Vec3Array acceleration(gm.size());
        std::vector<double> potential(gm.size());
        kernels::reference().newtonian_gravity({.gm = gm, .position = position.view(), .velocity = velocity.view()},
                                               acceleration.view(), potential);
        return acceleration;
    }

    /// The bodies a short time later, moved along their Newtonian trajectories:
    /// x + v t + a t^2 / 2 and v + a t.
    [[nodiscard]] Bodies at(double t) const {
        const Vec3Array acceleration = accelerations();
        Bodies later = *this;
        for (std::size_t i = 0; i < gm.size(); ++i) {
            later.position.set(i, position[i] + velocity[i] * t + 0.5 * acceleration[i] * (t * t));
            later.velocity.set(i, velocity[i] + acceleration[i] * t);
        }
        return later;
    }
};

/// Three point masses in dimensionless units (GM, distances and speeds of order one), moving
/// in different directions, with nothing aligned.
inline Bodies three_moving_bodies() {
    Bodies bodies;
    bodies.add(1.0, Vec3(0.1, -0.2, 0.05), Vec3(0.02, 0.15, -0.05));
    bodies.add(0.3, Vec3(3.0, 1.0, -0.4), Vec3(-0.3, 0.5, 0.1));
    bodies.add(0.05, Vec3(-2.0, 2.5, 1.0), Vec3(0.4, 0.1, -0.6));
    return bodies;
}

} // namespace stf::test
