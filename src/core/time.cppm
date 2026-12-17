// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <string>

export module stf.core:time;

export namespace stf {

/// A date and time of day in the Gregorian calendar (also for dates before its introduction
/// in 1582: the "proleptic" Gregorian calendar, as astronomical ephemerides use).
struct CalendarDate {
    int year = 2000;
    int month = 1; ///< 1 to 12
    int day = 1;   ///< 1 to 31
    int hour = 0;
    int minute = 0;
    double second = 0.0;

    friend bool operator==(const CalendarDate&, const CalendarDate&) = default;
};

/// Julian date of a calendar date. Julian dates count days, with the day changing at noon:
/// 2000-01-01 12:00 is 2 451 545.0.
///
/// The time scale is whatever the caller's is; nothing is converted. The simulation's is TDB,
/// which differs from clock time on the ground (UTC) by about 69 s in 2026.
[[nodiscard]] double julian_date(const CalendarDate& date);

/// Calendar date of a Julian date.
[[nodiscard]] CalendarDate calendar_date(double julian_date);

/// "2000-01-01 12:00:00", rounded to the nearest second.
[[nodiscard]] std::string format_date(double julian_date);

/// A length of time in words suited to its size: "42 s", "3.5 h", "27.3 d", "11.9 yr".
[[nodiscard]] std::string format_duration(double seconds);

} // namespace stf
