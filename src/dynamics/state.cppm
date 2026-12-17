// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>

export module stf.dynamics:state;

import stf.core;

export namespace stf {

/// Positions and velocities of N bodies in a common inertial frame. SI units.
///
/// For the relativistic force model these are barycentric coordinates and their derivatives
/// with respect to barycentric coordinate time, as in the JPL ephemerides.
struct State {
    Vec3Array position; ///< [m]
    Vec3Array velocity; ///< [m/s]

    State() = default;
    explicit State(std::size_t count) : position(count), velocity(count) {}

    [[nodiscard]] std::size_t size() const noexcept { return position.size(); }

    void resize(std::size_t count) {
        position.resize(count);
        velocity.resize(count);
    }

    void add(const Vec3& r, const Vec3& v) {
        position.push_back(r);
        velocity.push_back(v);
    }
};

} // namespace stf
