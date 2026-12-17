// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cassert>
#include <cstddef>
#include <span>

module stf.dynamics;

import stf.core;

namespace stf {

void clock_rate_offsets(std::span<const double> gm, const State& state, std::span<double> offsets, double inverse_c2) {
    const std::size_t n = state.size();
    assert(gm.size() == n && offsets.size() == n);

    for (std::size_t i = 0; i < n; ++i) {
        const Vec3 position = state.position[i];
        CompensatedSum potential;
        for (std::size_t j = 0; j < n; ++j) {
            if (j != i) {
                potential.add(gm[j] / (state.position[j] - position).norm());
            }
        }
        offsets[i] = (0.5 * state.velocity[i].squaredNorm() + potential.value()) * inverse_c2;
    }
}

} // namespace stf
