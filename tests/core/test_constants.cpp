// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <string_view>

import stf.core;

using Catch::Matchers::WithinRel;
namespace c = stf::constants;
namespace de440 = stf::constants::de440;

TEST_CASE("defining constants have their exact values", "[core][constants]") {
    CHECK(c::c == 299'792'458.0);
    CHECK(c::au == 149'597'870'700.0);
    CHECK(c::day == 86'400.0);
    CHECK(c::julian_year == 31'557'600.0);
    CHECK(c::julian_century == 100.0 * c::julian_year);
    CHECK(c::jd_j2000 == 2'451'545.0);
}

TEST_CASE("DE440 gravitational parameters are mutually consistent", "[core][constants]") {
    // The Earth-Moon barycenter's GM is the sum of its two bodies.
    CHECK_THAT(de440::gm_earth + de440::gm_moon, WithinRel(de440::gm_earth_moon_barycenter, 1e-15));

    // DE440 header value EMRAT (Earth/Moon mass ratio).
    CHECK_THAT(de440::gm_earth / de440::gm_moon, WithinRel(81.3005682214972154, 1e-14));

    // Sun/Earth mass ratio, about 332946.05.
    CHECK_THAT(de440::gm_sun / de440::gm_earth, WithinRel(332'946.0487, 1e-9));
}

TEST_CASE("familiar derived quantities come out right", "[core][constants]") {
    // Gravitational radius of the Sun, GM/c^2, about 1.4766 km.
    CHECK_THAT(de440::gm_sun / c::c2, WithinRel(1476.625, 1e-6));

    // Kepler's third law with the Gaussian year reproduces the astronomical unit:
    // a^3 = GM T^2 / (4 pi^2), with T = 365.2568983 days for a massless particle at 1 au.
    const double two_pi = 6.283185307179586;
    const double period = 365.2568983 * c::day;
    const double a_cubed = de440::gm_sun * period * period / (two_pi * two_pi);
    CHECK_THAT(a_cubed, WithinRel(c::au * c::au * c::au, 1e-8));

    // Light time across one astronomical unit, about 499.005 s.
    CHECK_THAT(c::au / c::c, WithinRel(499.004783836, 1e-11));

    // The parsec: the distance at which an astronomical unit spans a second of arc (IAU 2015
    // Resolution B2): 3.0857e16 m, 3.2616 light-years.
    CHECK_THAT(c::parsec, WithinRel(3.085677581491367e16, 1e-15));
    CHECK_THAT(c::parsec / (c::c * 365.25 * c::day), WithinRel(3.26156, 1e-5));
}

TEST_CASE("the nominal units of the IAU are what stars are measured in", "[core][constants]") {
    // IAU 2015 Resolution B3: conversion factors, exact by definition; near the measured values.
    namespace nominal = stf::constants::nominal;
    CHECK(nominal::gm_sun == 1.3271244e20);
    CHECK(nominal::solar_radius == 6.957e8);
    CHECK(nominal::gm_earth == 3.986004e14);
    CHECK(nominal::earth_radius == 6.3781e6);
    CHECK(nominal::gm_jupiter == 1.2668653e17);
    CHECK(nominal::jupiter_radius == 7.1492e7);
    CHECK_THAT(nominal::gm_jupiter, WithinRel(de440::gm_jupiter_system, 3e-4)); // the planet without its moons
    CHECK_THAT(nominal::gm_sun, WithinRel(de440::gm_sun, 1e-8));
    CHECK_THAT(nominal::gm_earth, WithinRel(de440::gm_earth, 1e-6));
}

TEST_CASE("the version comes from the build system", "[core]") {
    const std::string_view version = stf::version();
    CHECK_FALSE(version.empty());
    CHECK(version.find('.') != std::string_view::npos);
}
