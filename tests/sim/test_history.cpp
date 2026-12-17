// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <Eigen/Core>

#include <cstddef>

import stf.core;
import stf.dynamics;
import stf.sim;

using stf::Diagnostics;
using stf::History;
using stf::Vec3;
using stf::Vec3Array;

namespace {

// Two bodies whose coordinates encode the sample number, so that mix-ups show.
stf::State state_number(int k) {
    stf::State state;
    state.add(Vec3(k, 10.0 * k, 100.0 * k), Vec3(-k, 0.25 * k, 7.0 * k));
    state.add(Vec3(k + 0.5, -k, 2.0 * k), Vec3(3.0 * k, k + 0.125, -5.0 * k));
    return state;
}

} // namespace

TEST_CASE("a new history is empty", "[sim][history]") {
    const History history(2, 8);
    CHECK(history.body_count() == 2);
    CHECK(history.capacity() == 8);
    CHECK(history.size() == 0);
    CHECK(history.empty());
}

TEST_CASE("samples come back in the order they were recorded", "[sim][history]") {
    History history(2, 8);
    for (int k = 0; k < 5; ++k) {
        history.push(10.0 * k, state_number(k), Diagnostics{.energy_error = 0.1 * k});
    }
    REQUIRE(history.size() == 5);
    for (std::size_t i = 0; i < 5; ++i) {
        const auto k = static_cast<double>(i);
        CHECK(history.time(i) == 10.0 * k);
        CHECK(history.position(i, 0) == Vec3(k, 10.0 * k, 100.0 * k));
        CHECK(history.position(i, 1) == Vec3(k + 0.5, -k, 2.0 * k));
        CHECK(history.velocity(i, 0) == Vec3(-k, 0.25 * k, 7.0 * k));
        CHECK(history.velocity(i, 1) == Vec3(3.0 * k, k + 0.125, -5.0 * k));
        CHECK(history.diagnostics(i).energy_error == 0.1 * k);
    }
}

TEST_CASE("a full history forgets its oldest samples", "[sim][history]") {
    History history(2, 4);
    for (int k = 0; k < 11; ++k) {
        history.push(k, state_number(k), {});
    }
    REQUIRE(history.size() == 4);
    // Samples 7, 8, 9, 10 remain.
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(history.time(i) == static_cast<double>(7 + i));
        CHECK(history.position(i, 0).x() == static_cast<double>(7 + i));
        CHECK(history.velocity(i, 1).z() == -5.0 * static_cast<double>(7 + i));
    }
}

TEST_CASE("the newest sample can be taken back", "[sim][history]") {
    History history(2, 4);
    for (int k = 0; k < 6; ++k) {
        history.push(k, state_number(k), {});
    }
    history.pop_newest(); // 5 goes; 2, 3, 4 remain
    REQUIRE(history.size() == 3);
    CHECK(history.time(0) == 2.0);
    CHECK(history.time(2) == 4.0);

    history.push(40.0, state_number(40), {});
    REQUIRE(history.size() == 4);
    CHECK(history.time(3) == 40.0);
    CHECK(history.time(0) == 2.0);

    history.clear();
    CHECK(history.empty());
    history.pop_newest(); // harmless on an empty history
    CHECK(history.empty());
}

TEST_CASE("trails are copied oldest first", "[sim][history]") {
    History history(2, 4);
    for (int k = 0; k < 6; ++k) {
        history.push(k, state_number(k), {}); // 2, 3, 4, 5 remain
    }

    SECTION("a whole trail") {
        Vec3Array trail(4);
        CHECK(history.copy_trail(1, trail.view()) == 4);
        CHECK(trail[0] == Vec3(2.5, -2.0, 4.0));
        CHECK(trail[3] == Vec3(5.5, -5.0, 10.0));
    }
    SECTION("relative to another body") {
        Vec3Array trail(4);
        CHECK(history.copy_trail(1, trail.view(), 0) == 4);
        // Body 1 minus body 0 at the same instant.
        CHECK(trail[0] == Vec3(0.5, -22.0, -196.0));
        CHECK(trail[3] == Vec3(0.5, -55.0, -490.0));
    }
    SECTION("into a shorter array: the newest part") {
        Vec3Array trail(2);
        CHECK(history.copy_trail(0, trail.view()) == 2);
        CHECK(trail[0].x() == 4.0);
        CHECK(trail[1].x() == 5.0);
    }
    SECTION("into a longer array: only what there is") {
        Vec3Array trail(10);
        trail.fill(-1.0);
        CHECK(history.copy_trail(0, trail.view()) == 4);
        CHECK(trail[3].x() == 5.0);
        CHECK(trail[4].x() == -1.0); // untouched
    }
}

TEST_CASE("a history always has room for one sample", "[sim][history]") {
    History history(2, 0);
    CHECK(history.capacity() == 1);
    history.push(1.0, state_number(1), {});
    history.push(2.0, state_number(2), {});
    CHECK(history.size() == 1);
    CHECK(history.time(0) == 2.0);
}
