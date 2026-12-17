// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cmath>
#include <cstdint>
#include <format>
#include <string>

module stf.core;

namespace stf {

namespace {

// Day number (the integer part of the Julian date at noon) of a Gregorian calendar date.
// Fliegel & Van Flandern (1968), Communications of the ACM 11, 657. Integer division
// truncates towards zero, as in the original Fortran.
std::int64_t day_number(std::int64_t year, std::int64_t month, std::int64_t day) {
    const std::int64_t a = (month - 14) / 12;
    return (1461 * (year + 4800 + a)) / 4 + (367 * (month - 2 - 12 * a)) / 12 - (3 * ((year + 4900 + a) / 100)) / 4 +
           day - 32075;
}

// The inverse: Richards (2013), Explanatory Supplement to the Astronomical Almanac, 3rd ed.,
// section 15.11, algorithm 4.
void date_of_day_number(std::int64_t number, int& year, int& month, int& day) {
    const std::int64_t f = number + 1401 + (((4 * number + 274277) / 146097) * 3) / 4 - 38;
    const std::int64_t e = 4 * f + 3;
    const std::int64_t g = (e % 1461) / 4;
    const std::int64_t h = 5 * g + 2;
    day = static_cast<int>((h % 153) / 5 + 1);
    month = static_cast<int>((h / 153 + 2) % 12 + 1);
    year = static_cast<int>(e / 1461 - 4716 + (12 + 2 - month) / 12);
}

} // namespace

double julian_date(const CalendarDate& date) {
    const auto number = static_cast<double>(day_number(date.year, date.month, date.day));
    const double day_fraction = (date.hour * 3600.0 + date.minute * 60.0 + date.second) / 86'400.0;
    return number - 0.5 + day_fraction; // the day number belongs to noon
}

CalendarDate calendar_date(double julian_date) {
    const double shifted = julian_date + 0.5; // days counted from midnight
    const double whole = std::floor(shifted);
    double seconds = (shifted - whole) * 86'400.0;

    CalendarDate date;
    date_of_day_number(static_cast<std::int64_t>(whole), date.year, date.month, date.day);
    date.hour = static_cast<int>(seconds / 3600.0);
    seconds -= date.hour * 3600.0;
    date.minute = static_cast<int>(seconds / 60.0);
    date.second = seconds - date.minute * 60.0;
    return date;
}

std::string format_date(double julian_date) {
    // Round to the second first, so that 11:59:59.9 reads 12:00:00 and not 11:59:60.
    const double shifted = julian_date + 0.5;
    double whole = std::floor(shifted);
    double seconds = std::round((shifted - whole) * 86'400.0);
    if (seconds >= 86'400.0) {
        seconds -= 86'400.0;
        whole += 1.0;
    }
    int year = 0;
    int month = 0;
    int day = 0;
    date_of_day_number(static_cast<std::int64_t>(whole), year, month, day);
    const int total = static_cast<int>(seconds);
    return std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", year, month, day, total / 3600, (total / 60) % 60,
                       total % 60);
}

std::string format_duration(double seconds) {
    const double size = std::abs(seconds);
    if (size < 120.0) {
        return std::format("{:.3g} s", seconds);
    }
    if (size < 2.0 * 3600.0) {
        return std::format("{:.3g} min", seconds / 60.0);
    }
    if (size < 2.0 * 86'400.0) {
        return std::format("{:.3g} h", seconds / 3600.0);
    }
    if (size < 2.0 * 365.25 * 86'400.0) {
        return std::format("{:.4g} d", seconds / 86'400.0);
    }
    return std::format("{:.4g} yr", seconds / (365.25 * 86'400.0));
}

} // namespace stf
