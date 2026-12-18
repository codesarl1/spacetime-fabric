// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::gfx::OrbitCamera;
using stf::view::describe_length;
using stf::view::describe_length_in_au;
using stf::view::round_length_below;

TEST_CASE("round lengths are 1, 2 or 5 times a power of ten, and not longer than asked", "[view][scale]") {
    CHECK(round_length_below(1.0) == 1.0);
    CHECK(round_length_below(1.99) == 1.0);
    CHECK(round_length_below(2.0) == 2.0);
    CHECK(round_length_below(4.99) == 2.0);
    CHECK(round_length_below(5.0) == 5.0);
    CHECK(round_length_below(9.99) == 5.0);
    CHECK_THAT(round_length_below(3.7e8), WithinRel(2.0e8, 1e-12));
    CHECK_THAT(round_length_below(7.0e-3), WithinRel(5.0e-3, 1e-12));
    // Powers of ten themselves, where a logarithm may come out a hair either way.
    for (int exponent = -6; exponent <= 16; ++exponent) {
        const double power = std::pow(10.0, exponent);
        CAPTURE(exponent);
        CHECK_THAT(round_length_below(power), WithinRel(power, 1e-12));
        CHECK_THAT(round_length_below(std::nextafter(power, 0.0)), WithinRel(0.5 * power, 1e-12));
        CHECK_THAT(round_length_below(std::nextafter(power, 1.0e300)), WithinRel(power, 1e-12));
    }
    // Across the whole range: never longer than asked, never less than 40 % of it.
    for (double length = 3.3e-4; length < 1.0e16; length *= 1.37) {
        const double round = round_length_below(length);
        CAPTURE(length);
        CHECK(round <= length);
        CHECK(round > 0.4 * length);
        const double mantissa = round / std::pow(10.0, std::floor(std::log10(round) + 1e-9));
        CHECK((std::abs(mantissa - 1.0) < 1e-9 || std::abs(mantissa - 2.0) < 1e-9 || std::abs(mantissa - 5.0) < 1e-9));
    }
    CHECK(round_length_below(0.0) == 0.0);
    CHECK(round_length_below(-3.0) == 0.0);
    CHECK(round_length_below(std::nan("")) == 0.0);
}

TEST_CASE("the scale bar is a round length that fits the room given", "[view][scale]") {
    OrbitCamera camera;
    camera.distance = 2.0e9;
    camera.vertical_fov = 0.7;
    const double per_pixel = camera.metres_per_pixel(camera.distance, 800.0);
    for (const bool orthographic : {false, true}) {
        camera.orthographic = orthographic;
        const stf::view::ScaleBar bar = stf::view::fit_scale_bar(camera, 800.0, 160.0);
        CHECK(bar.length == round_length_below(160.0 * per_pixel));
        CHECK_THAT(bar.pixels, WithinRel(bar.length / per_pixel, 1e-12));
        CHECK(bar.pixels <= 160.0);
        CHECK(bar.pixels > 0.4 * 160.0);
        // What is that long, across the view at the focus, is that long in the picture.
        const auto from = *stf::gfx::project_to_screen(camera, camera.focus, 1200.0, 800.0);
        const auto to = *stf::gfx::project_to_screen(camera, camera.focus + bar.length * camera.right(), 1200.0, 800.0);
        CHECK_THAT(to.x - from.x, WithinRel(bar.pixels, 1e-9));
    }
    // Zooming in by ten makes it a tenth as long and as many pixels.
    const stf::view::ScaleBar far = stf::view::fit_scale_bar(camera, 800.0, 160.0);
    camera.distance = 2.0e8;
    const stf::view::ScaleBar near = stf::view::fit_scale_bar(camera, 800.0, 160.0);
    CHECK_THAT(near.length, WithinRel(0.1 * far.length, 1e-9));
    CHECK_THAT(near.pixels, WithinRel(far.pixels, 1e-9));
}

TEST_CASE("lengths are put in words in kilometres, astronomical units and light-years", "[view][scale]") {
    CHECK(describe_length(0.25) == "0.25 m");
    // Below a centimetre, in millimetres down to ångströms rather than in powers of ten.
    CHECK(describe_length(0.004) == "4 mm");
    CHECK(describe_length(1.2e-9) == "1.2 nm");
    CHECK(describe_length(-3.0e-10) == "-3 \u00c5");
    CHECK(describe_length(0.0) == "0 m");
    CHECK(describe_length(1.0) == "1 m");
    CHECK(describe_length(500.0) == "500 m");
    CHECK(describe_length(1000.0) == "1 km");
    CHECK(describe_length(999.96) == "1 km"); // rounded, then given its unit
    CHECK(describe_length(999.95e9) == "1 billion km");
    CHECK(describe_length(1500.0) == "1.5 km");
    CHECK(describe_length(2.0e7) == "20 000 km");
    CHECK(describe_length(3.844e8) == "384 400 km");
    CHECK(describe_length(9.99e8) == "999 000 km");
    CHECK(describe_length(1.0e9) == "1 million km");
    CHECK(describe_length(1.0e11) == "100 million km");
    CHECK(describe_length(stf::constants::au) == "149.6 million km");
    CHECK(describe_length(2.0e12) == "2 billion km");
    CHECK(describe_length(5.0e14) == "500 billion km");
    CHECK(describe_length(1.0e15) == "1 trillion km");
    CHECK(describe_length(stf::constants::light_year) == "9.461 trillion km");
    CHECK(describe_length(-2.0e7) == "-20 000 km");
    CHECK(describe_length(1.23456789e7) == "12 350 km"); // four digits count

    // Astronomical units from a hundredth of one; light-years as well from a thousandth.
    CHECK(describe_length_in_au(1.0e9).empty());
    CHECK(describe_length_in_au(0.0099 * stf::constants::au).empty());
    CHECK(describe_length_in_au(1.0e10) == "0.0668 au");
    CHECK(describe_length_in_au(1.0e11) == "0.668 au");
    CHECK(describe_length_in_au(stf::constants::au) == "1 au");
    CHECK(describe_length_in_au(1.0e13) == "66.8 au, 0.00106 ly");
    CHECK(describe_length_in_au(1.0e14) == "668 au, 0.0106 ly");
    CHECK(describe_length_in_au(1.0e15) == "6 680 au, 0.106 ly");
    CHECK(describe_length_in_au(stf::constants::light_year) == "63 200 au, 1 ly");
    // The light-year is what light covers in a Julian year: 9.4607e15 m, 63 241 au.
    CHECK_THAT(stf::constants::light_year, WithinRel(9.4607304725808e15, 1e-15));
    CHECK_THAT(stf::constants::light_year / stf::constants::au, WithinRel(63241.077, 1e-7));
}

TEST_CASE("the squares of the grid are sized in words, the large ones ten small ones to a side", "[view][scale]") {
    const stf::view::GridSizes near = stf::view::describe_grid(1.0e8);
    CHECK(near.small == "100 000 km");
    CHECK(near.large == "1 million km");
    // With astronomical units, and light-years, from where those are sensible sizes.
    const stf::view::GridSizes far = stf::view::describe_grid(1.0e10);
    CHECK(far.small == "10 million km  (0.0668 au)");
    CHECK(far.large == "100 million km  (0.668 au)");
    const stf::view::GridSizes among_stars = stf::view::describe_grid(1.0e14);
    CHECK(among_stars.small == "100 billion km  (668 au, 0.0106 ly)");
    CHECK(among_stars.large == "1 trillion km  (6 680 au, 0.106 ly)");
    const stf::view::GridSizes close = stf::view::describe_grid(100.0);
    CHECK(close.small == "100 m");
    CHECK(close.large == "1 km");
}
