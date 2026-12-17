// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

import stf.core;

using Catch::Matchers::WithinAbs;
using stf::CalendarDate;

TEST_CASE("well-known dates have their well-known Julian dates", "[core][time]") {
    // J2000.0, the epoch of the coordinate system and of the built-in scenarios.
    CHECK(stf::julian_date({2000, 1, 1, 12, 0, 0.0}) == stf::constants::jd_j2000);
    CHECK(stf::julian_date({2000, 1, 1, 0, 0, 0.0}) == 2'451'544.5);
    CHECK(stf::julian_date({1970, 1, 1, 0, 0, 0.0}) == 2'440'587.5);   // the Unix epoch
    CHECK(stf::julian_date({1858, 11, 17, 0, 0, 0.0}) == 2'400'000.5); // origin of the Modified Julian Date
    CHECK(stf::julian_date({2010, 1, 1, 0, 0, 0.0}) == 2'455'197.5);   // an epoch of the reference ephemeris
    CHECK(stf::julian_date({-4713, 11, 24, 12, 0, 0.0}) == 0.0);       // day zero, in the proleptic Gregorian calendar
    CHECK_THAT(stf::julian_date({1957, 10, 4, 19, 28, 34.0}), WithinAbs(2'436'116.31150, 1e-5)); // Sputnik 1
}

TEST_CASE("Julian dates convert back to calendar dates", "[core][time]") {
    CHECK(stf::calendar_date(2'451'545.0) == CalendarDate{2000, 1, 1, 12, 0, 0.0});
    CHECK(stf::calendar_date(2'451'544.5) == CalendarDate{2000, 1, 1, 0, 0, 0.0});
    CHECK(stf::calendar_date(2'455'197.5) == CalendarDate{2010, 1, 1, 0, 0, 0.0});
    CHECK(stf::calendar_date(2'451'545.25) == CalendarDate{2000, 1, 1, 18, 0, 0.0});
    CHECK(stf::calendar_date(0.0) == CalendarDate{-4713, 11, 24, 12, 0, 0.0});
}

TEST_CASE("leap years follow the Gregorian rule", "[core][time]") {
    // 2000 was a leap year (divisible by 400), 1900 was not, 2024 was.
    CHECK(stf::calendar_date(stf::julian_date({2000, 2, 28, 0, 0, 0.0}) + 1.0) == CalendarDate{2000, 2, 29, 0, 0, 0.0});
    CHECK(stf::calendar_date(stf::julian_date({1900, 2, 28, 0, 0, 0.0}) + 1.0) == CalendarDate{1900, 3, 1, 0, 0, 0.0});
    CHECK(stf::calendar_date(stf::julian_date({2024, 2, 28, 0, 0, 0.0}) + 1.0) == CalendarDate{2024, 2, 29, 0, 0, 0.0});
    CHECK(stf::calendar_date(stf::julian_date({2023, 2, 28, 0, 0, 0.0}) + 1.0) == CalendarDate{2023, 3, 1, 0, 0, 0.0});
    CHECK(stf::julian_date({2001, 1, 1, 0, 0, 0.0}) - stf::julian_date({2000, 1, 1, 0, 0, 0.0}) == 366.0);
    CHECK(stf::julian_date({2101, 1, 1, 0, 0, 0.0}) - stf::julian_date({2100, 1, 1, 0, 0, 0.0}) == 365.0);
}

TEST_CASE("every day of eight centuries survives the round trip", "[core][time]") {
    // From 1600 to 2400: each day number maps to a date that maps back to it, the dates are
    // valid, and consecutive days are consecutive dates.
    const double first = stf::julian_date({1600, 1, 1, 0, 0, 0.0});
    const double last = stf::julian_date({2400, 1, 1, 0, 0, 0.0});
    CHECK(last - first == 2.0 * 146'097.0); // two 400-year cycles of the calendar: 800 years with 194 leap days

    bool round_trips = true;
    bool valid = true;
    bool consecutive = true;
    CalendarDate previous = stf::calendar_date(first - 1.0);
    for (double jd = first; jd <= last; jd += 1.0) {
        const CalendarDate date = stf::calendar_date(jd);
        round_trips = round_trips && stf::julian_date(date) == jd;
        valid = valid && date.month >= 1 && date.month <= 12 && date.day >= 1 && date.day <= 31 && date.hour == 0;
        const bool next_day =
            date.year == previous.year && date.month == previous.month && date.day == previous.day + 1;
        const bool next_month = date.day == 1 && previous.day >= 28 &&
                                ((date.year == previous.year && date.month == previous.month + 1) ||
                                 (date.year == previous.year + 1 && date.month == 1 && previous.month == 12));
        consecutive = consecutive && (next_day || next_month);
        previous = date;
    }
    CHECK(round_trips);
    CHECK(valid);
    CHECK(consecutive);
}

TEST_CASE("the time of day is recovered to well under a millisecond", "[core][time]") {
    const CalendarDate date = stf::calendar_date(stf::julian_date({2026, 12, 15, 17, 43, 21.5}));
    CHECK(date.year == 2026);
    CHECK(date.month == 12);
    CHECK(date.day == 15);
    CHECK(date.hour == 17);
    CHECK(date.minute == 43);
    CHECK_THAT(date.second, WithinAbs(21.5, 1e-4)); // a double holds a Julian date to 40 microseconds
}

TEST_CASE("dates are written year first, rounded to the second", "[core][time]") {
    CHECK(stf::format_date(2'451'545.0) == "2000-01-01 12:00:00");
    CHECK(stf::format_date(2'455'197.5) == "2010-01-01 00:00:00");
    CHECK(stf::format_date(stf::julian_date({1999, 12, 31, 23, 59, 59.6})) == "2000-01-01 00:00:00");
    CHECK(stf::format_date(stf::julian_date({2026, 12, 15, 17, 43, 21.4})) == "2026-12-15 17:43:21");
    CHECK(stf::format_date(stf::julian_date({987, 6, 5, 4, 3, 2.0})) == "0987-06-05 04:03:02");
}

TEST_CASE("durations are written in units that fit them", "[core][time]") {
    CHECK(stf::format_duration(42.0) == "42 s");
    CHECK(stf::format_duration(0.25) == "0.25 s");
    CHECK(stf::format_duration(600.0) == "10 min");
    CHECK(stf::format_duration(3.5 * 3600.0) == "3.5 h");
    CHECK(stf::format_duration(86'400.0) == "24 h");
    CHECK(stf::format_duration(27.32 * 86'400.0) == "27.32 d");
    CHECK(stf::format_duration(11.862 * 365.25 * 86'400.0) == "11.86 yr");
    CHECK(stf::format_duration(-3.0 * 86'400.0) == "-3 d");
}
