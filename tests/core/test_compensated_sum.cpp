// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>

import stf.core;

TEST_CASE("compensated sum recovers terms a naive sum loses entirely", "[core][numerics]") {
    // 1 + 1e100 + 1 - 1e100 is exactly 2, but each 1 is far below the rounding step of 1e100.
    const double terms[] = {1.0, 1e100, 1.0, -1e100};

    double naive = 0.0;
    stf::CompensatedSum sum;
    for (const double t : terms) {
        naive += t;
        sum += t;
    }

    CHECK(naive == 0.0);
    CHECK(sum.value() == 2.0);
}

TEST_CASE("compensated sum does not drift over millions of small increments", "[core][numerics]") {
    // The situation in the integrator: a large value (a position of ~1 au, in metres) receives
    // ten million small increments (500 m per step).
    const double start = 1.5e11;
    const double increment = 500.0 + 1.0 / 3.0; // not exactly representable relative to start
    const std::size_t steps = 10'000'000;

    double naive = start;
    stf::CompensatedSum sum(start);
    for (std::size_t i = 0; i < steps; ++i) {
        naive += increment;
        sum += increment;
    }

    // Reference computed with one multiplication and one addition: at most two roundings.
    const double reference = start + static_cast<double>(steps) * increment;
    const double ulp = std::nextafter(reference, INFINITY) - reference;

    const double naive_error = std::abs(naive - reference);
    const double compensated_error = std::abs(sum.value() - reference);

    CHECK(compensated_error <= 2.0 * ulp);
    CHECK(naive_error > 100.0 * ulp); // the naive sum is visibly wrong; that is the point
}

TEST_CASE("compensated sum is usable in constant expressions", "[core][numerics]") {
    constexpr double total = [] {
        stf::CompensatedSum sum(1.0);
        sum.add(1e-20);
        sum.add(1e-20);
        sum.add(-1.0);
        return sum.value();
    }();
    STATIC_CHECK(total == 2e-20);
}
