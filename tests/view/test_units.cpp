// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <string_view>

import stf.core;
import stf.view;

using stf::view::describe;
using stf::view::Measure;
using stf::view::unit_for;

namespace {

std::string_view unit_name(Measure measure, double largest) {
    return unit_for(measure, largest).name;
}

} // namespace

TEST_CASE("times are in the largest unit there is one of, from nanoseconds to centuries", "[view][units]") {
    using stf::constants::day;
    using stf::constants::julian_year;
    CHECK(unit_name(Measure::time, 2.0e-9) == "ns");
    CHECK(unit_name(Measure::time, 5.0e-6) == "\u00b5s");
    CHECK(unit_name(Measure::time, 0.25) == "ms");
    CHECK(unit_name(Measure::time, 59.0) == "s");
    CHECK(unit_name(Measure::time, 90.0) == "min");
    CHECK(unit_name(Measure::time, 0.5 * day) == "hours");
    CHECK(unit_name(Measure::time, 1.5 * day) == "days");
    CHECK(unit_name(Measure::time, 364.0 * day) == "days");
    CHECK(unit_name(Measure::time, 1.1 * julian_year) == "years");
    CHECK(unit_name(Measure::time, 250.0 * julian_year) == "centuries");
    CHECK(unit_for(Measure::time, 250.0 * julian_year).size == 100.0 * julian_year);
    CHECK(unit_name(Measure::time, -3.0 * day) == "days"); // by size
    CHECK(unit_name(Measure::time, 0.0) == "s");
    CHECK(unit_name(Measure::time, std::numeric_limits<double>::quiet_NaN()) == "s");
    CHECK(unit_name(Measure::time, 1.0e-12) == "ns"); // below the smallest: the smallest
}

TEST_CASE("lengths go from angstroms to light-years, the astronomers' units from half of one", "[view][units]") {
    using stf::constants::au;
    using stf::constants::c;
    using stf::constants::day;
    using stf::constants::light_year;
    CHECK(unit_name(Measure::length, 5.0e-11) == "\u00c5");
    CHECK(unit_name(Measure::length, 1.2e-9) == "nm");
    CHECK(unit_name(Measure::length, 3.0e-5) == "\u00b5m");
    CHECK(unit_name(Measure::length, 0.004) == "mm");
    CHECK(unit_name(Measure::length, 500.0) == "m");
    CHECK(unit_name(Measure::length, 1.4e8) == "km");              // less than half a light-second
    CHECK(unit_name(Measure::length, 0.5 * c) == "light-seconds"); // the Moon is 1.28 of them away
    CHECK(unit_name(Measure::length, 3.84e8) == "light-seconds");
    CHECK(unit_name(Measure::length, 2.0e9) == "million km");
    CHECK(unit_name(Measure::length, 0.49 * au) == "million km");
    CHECK(unit_name(Measure::length, 0.5 * au) == "au");
    CHECK(unit_name(Measure::length, 40.0 * au) == "au");
    CHECK(unit_name(Measure::length, 0.5 * c * day) == "light-days"); // 86.6 au
    CHECK(unit_name(Measure::length, 0.5 * light_year / 12.0) == "light-months");
    CHECK(unit_name(Measure::length, 0.49 * light_year) == "light-months");
    CHECK(unit_name(Measure::length, 0.5 * light_year) == "light-years");
    CHECK(unit_name(Measure::length, 26'000.0 * light_year) == "light-years");
    CHECK(unit_for(Measure::length, 0.5 * light_year).size == light_year);
    CHECK(unit_name(Measure::length, 0.0) == "m");
}

TEST_CASE("angles go from microarcseconds to degrees", "[view][units]") {
    CHECK(unit_name(Measure::angle, 6.0e-5) == "\u00b5as");
    CHECK(unit_name(Measure::angle, 0.02) == "mas");
    CHECK(unit_name(Measure::angle, 43.0) == "arcsec");
    CHECK(unit_name(Measure::angle, 120.0) == "arcmin");
    CHECK(unit_name(Measure::angle, 7200.0) == "degrees");
}

TEST_CASE("energies and momenta take the SI prefixes a thousand apart", "[view][units]") {
    CHECK(unit_name(Measure::energy, 4.5e6) == "MJ");
    CHECK(unit_name(Measure::energy, 1.2e13) == "TJ");
    CHECK(unit_name(Measure::energy, 999.0) == "J");
    CHECK(unit_name(Measure::energy, 0.02) == "mJ");
    CHECK(unit_name(Measure::energy, 3.0e-31) == "qJ"); // below the smallest prefix
    CHECK(unit_name(Measure::energy, 2.0e33) == "QJ");  // and above the largest
    CHECK(unit_for(Measure::energy, 1.2e13).size == 1.0e12);
    CHECK(unit_name(Measure::momentum, 2.0e10) == "GN\u00b7s");
    CHECK(unit_name(Measure::angular_momentum, 8.0e18) == "EJ\u00b7s");
    CHECK(unit_name(Measure::specific_energy, 3.0e7) == "MJ/kg");
    CHECK(unit_name(Measure::acceleration, 6.0e-3) == "mm/s\u00b2");
    // Speeds stop at kilometres a second, as they are written.
    CHECK(unit_name(Measure::speed, 3.0e4) == "km/s");
    CHECK(unit_name(Measure::speed, 2.9e8) == "km/s");
    CHECK(unit_name(Measure::speed, 0.002) == "mm/s");
    // A pure number has no unit.
    CHECK(unit_name(Measure::none, 1.0e-9).empty());
    CHECK(unit_for(Measure::none, 1.0e-9).size == 1.0);
}

TEST_CASE("a value in words is in the unit that suits it, without powers of ten", "[view][units]") {
    using stf::constants::c;
    CHECK(describe(Measure::energy, -4.213e12) == "-4.213 TJ");
    CHECK(describe(Measure::length, 1.28 * c) == "1.28 light-seconds");
    CHECK(describe(Measure::length, 1.2e-9) == "1.2 nm");
    CHECK(describe(Measure::time, 43'200.0) == "12 hours");
    CHECK(describe(Measure::angle, 6.0e-5) == "60 \u00b5as");
    CHECK(describe(Measure::momentum, 1.23456e10) == "12.35 GN\u00b7s"); // four digits
    // Past the largest unit: whole numbers, not powers of ten.
    CHECK(describe(Measure::energy, 2.0e33) == "2000 QJ");
    CHECK(describe(Measure::energy, 2.0e34) == "20000 QJ");
    // A pure number is as it is; powers of ten are for what no unit can spare them.
    CHECK(describe(Measure::none, 1.5e-9) == "1.5e-09");
    CHECK(describe(Measure::none, 0.0631) == "0.0631");
    CHECK(describe(Measure::length, std::numeric_limits<double>::infinity()) == "-");
    CHECK(describe(Measure::energy, 0.0) == "0 J");
    // In a unit already chosen.
    CHECK(describe(2.5e12, unit_for(Measure::energy, 1.0e15)) == "0.0025 PJ");
}

TEST_CASE("the unit is chosen for the value as it is written, and one of a unit is singular", "[view][units]") {
    using stf::view::describe;
    using stf::view::Measure;
    CHECK(describe(Measure::length, 0.99996) == "1 m"); // not "1000 mm"
    CHECK(describe(Measure::length, 9.9996e-4) == "1 mm");
    CHECK(describe(Measure::time, 3600.0) == "1 hour");
    CHECK(describe(Measure::time, 7200.0) == "2 hours");
    CHECK(describe(Measure::time, -86400.0) == "-1 day");
    CHECK(describe(Measure::time, 100.0 * 365.25 * 86400.0) == "1 century");
    CHECK(describe(Measure::angle, 3600.0) == "1 degree");
    CHECK(describe(Measure::length, stf::constants::light_year) == "1 light-year");
    CHECK(describe(Measure::length, 1.5 * stf::constants::light_year) == "1.5 light-years");
    CHECK(describe(Measure::angle, 2.0e-6) == "2 \u00b5as"); // a unit that only looks plural
}
