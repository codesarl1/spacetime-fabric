// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands of stf.control against the engine and the session themselves: each does what
// the modules do, and what it gives back is what they say.
//
// What the tests of the commands share.
//
// It includes and imports what it needs.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support.hpp"

import stf.control;
import stf.engine;
import stf.gfx;
import stf.view;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::control::Failure;
using stf::testing::Driven;
using stf::testing::Json;
using stf::testing::Scratch;
using stf::testing::vector;

namespace stf::testing::commands {

inline const char* const two_rocks =
    "name = Two rocks\n"
    "[body]\nkey = a\nname = A\ngm = 1e13\nradius = 100e3\nposition = -500e3 0 0\nvelocity = 0 0 0\n"
    "[body]\nkey = b\nname = B\ngm = 1e13\nradius = 100e3\nposition = 500e3 0 0\nvelocity = 0 0 0\n";

inline bool same(const stf::State& a, const stf::State& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t body = 0; body < a.size(); ++body) {
        if (a.position[body] != b.position[body] || a.velocity[body] != b.velocity[body]) {
            return false;
        }
    }
    return true;
}

} // namespace stf::testing::commands
