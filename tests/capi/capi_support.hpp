// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The engine's C interface (include/stf/stf.h) against the engine itself: each function gives
// what the modules give, to the last bit, and refuses what it cannot do with a reason.
//
// What the tests of the C interface share.
//
// It includes and imports what it needs.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "stf/stf.h"

import stf.engine;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;
using stf::Vec3;

namespace stf::testing::capi {

struct Destroy {
    void operator()(stf_simulation* simulation) const { stf_simulation_destroy(simulation); }
    void operator()(stf_shells* shells) const { stf_shells_destroy(shells); }
};
using SimulationPtr = std::unique_ptr<stf_simulation, Destroy>;
using ShellsPtr = std::unique_ptr<stf_shells, Destroy>;

inline SimulationPtr create(const char* key) {
    SimulationPtr simulation(stf_simulation_create(key));
    INFO(stf_last_error());
    REQUIRE(simulation != nullptr);
    return simulation;
}

inline std::string error() {
    return stf_last_error();
}

// The state as the interface gives it.
struct Flat {
    std::vector<double> position;
    std::vector<double> velocity;
};

inline Flat state_of(const stf_simulation* simulation) {
    const std::size_t count = stf_body_count(simulation);
    Flat flat{std::vector<double>(3 * count), std::vector<double>(3 * count)};
    REQUIRE(stf_state(simulation, flat.position.data(), flat.velocity.data(), count) == count);
    return flat;
}

// Whether it is the engine's state, bit for bit.
inline bool same(const Flat& flat, const stf::State& state) {
    if (flat.position.size() != 3 * state.size()) {
        return false;
    }
    for (std::size_t body = 0; body < state.size(); ++body) {
        const Vec3 r = state.position[body];
        const Vec3 v = state.velocity[body];
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (flat.position[3 * body + axis] != r[static_cast<Eigen::Index>(axis)] ||
                flat.velocity[3 * body + axis] != v[static_cast<Eigen::Index>(axis)]) {
                return false;
            }
        }
    }
    return true;
}

inline Vec3 at(const std::vector<double>& flat, std::size_t body) {
    return {flat[3 * body], flat[3 * body + 1], flat[3 * body + 2]};
}

inline constexpr double not_a_number = std::numeric_limits<double>::quiet_NaN();

} // namespace stf::testing::capi
