// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <vector>

module stf.view;

import stf.core;

namespace stf::view {

namespace {

// A unit, and the least value (in size) shown in it.
struct Step {
    double size;
    double from;
    std::string name;
};

// The SI prefixes a thousand apart, from 10^-30 (quecto) to 10^30 (quetta).
constexpr std::array<std::string_view, 21> prefixes = {"q", "r", "y", "z", "a", "f", "p", "n", "\u00b5", "m", "",
                                                       "k", "M", "G", "T", "P", "E", "Z", "Y", "R",      "Q"};

// The unit with every prefix from 10^least to 10^most, each from one of it on.
std::vector<Step> prefixed(std::string_view unit, int least, int most) {
    std::vector<Step> steps;
    for (int power = least; power <= most; power += 3) {
        // Read from "1e-9", the double nearest the power of ten, which pow() need not give.
        const std::string written = std::format("1e{}", power);
        double size = 1.0;
        std::from_chars(written.data(), written.data() + written.size(), size);
        steps.push_back({size, size, std::format("{}{}", prefixes[static_cast<std::size_t>((power + 30) / 3)], unit)});
    }
    return steps;
}

const std::vector<Step>& ladder(Measure measure) {
    using constants::c;
    using constants::day;
    using constants::julian_year;
    static const std::vector<Step> none = {{1.0, 0.0, ""}};
    static const std::vector<Step> time = {{1.0e-9, 1.0e-9, "ns"},
                                           {1.0e-6, 1.0e-6, "\u00b5s"},
                                           {1.0e-3, 1.0e-3, "ms"},
                                           {1.0, 1.0, "s"},
                                           {60.0, 60.0, "min"},
                                           {3600.0, 3600.0, "hours"},
                                           {day, day, "days"},
                                           {julian_year, julian_year, "years"},
                                           {100.0 * julian_year, 100.0 * julian_year, "centuries"}};
    // The astronomical unit and the light-units from half of one: 0.6 au reads better than
    // 90 million km. A light-month is a twelfth of a light-year.
    static const std::vector<Step> length = {{1.0e-10, 1.0e-10, "\u00c5"},
                                             {1.0e-9, 1.0e-9, "nm"},
                                             {1.0e-6, 1.0e-6, "\u00b5m"},
                                             {1.0e-3, 1.0e-3, "mm"},
                                             {1.0, 1.0, "m"},
                                             {1.0e3, 1.0e3, "km"},
                                             {c, 0.5 * c, "light-seconds"},
                                             {1.0e9, 1.0e9, "million km"},
                                             {constants::au, 0.5 * constants::au, "au"},
                                             {c * day, 0.5 * c * day, "light-days"},
                                             {c * julian_year / 12.0, 0.5 * c * julian_year / 12.0, "light-months"},
                                             {constants::light_year, 0.5 * constants::light_year, "light-years"}};
    static const std::vector<Step> angle = {{1.0e-6, 1.0e-6, "\u00b5as"},
                                            {1.0e-3, 1.0e-3, "mas"},
                                            {1.0, 1.0, "arcsec"},
                                            {60.0, 60.0, "arcmin"},
                                            {3600.0, 3600.0, "degrees"}};
    // Kilometres a second are as large as speeds are written in; megametres are not used.
    static const std::vector<Step> speed = prefixed("m/s", -9, 3);
    static const std::vector<Step> acceleration = prefixed("m/s\u00b2", -15, 3);
    static const std::vector<Step> energy = prefixed("J", -30, 30);
    static const std::vector<Step> specific_energy = prefixed("J/kg", -30, 30);
    static const std::vector<Step> momentum = prefixed("N\u00b7s", -30, 30);
    static const std::vector<Step> angular_momentum = prefixed("J\u00b7s", -30, 30);
    switch (measure) {
    case Measure::none:
        return none;
    case Measure::time:
        return time;
    case Measure::length:
        return length;
    case Measure::angle:
        return angle;
    case Measure::speed:
        return speed;
    case Measure::acceleration:
        return acceleration;
    case Measure::energy:
        return energy;
    case Measure::specific_energy:
        return specific_energy;
    case Measure::momentum:
        return momentum;
    case Measure::angular_momentum:
        return angular_momentum;
    }
    return none;
}

} // namespace

Unit unit_for(Measure measure, double largest) {
    const std::vector<Step>& steps = ladder(measure);
    const double size = std::abs(largest);
    if (!(size > 0.0) || !std::isfinite(size)) {
        for (const Step& step : steps) {
            if (step.size == 1.0) {
                return {.size = step.size, .name = step.name};
            }
        }
    }
    // The steps go up in size, and so does where each begins.
    const Step* chosen = &steps.front();
    for (const Step& step : steps) {
        if (size >= step.from) {
            chosen = &step;
        }
    }
    return {.size = chosen->size, .name = chosen->name};
}

std::string describe(double value, const Unit& unit) {
    if (!std::isfinite(value)) {
        return "-";
    }
    const double in_unit = value / unit.size;
    // Four significant digits, without a power of ten up to ten thousand of the unit; whole
    // numbers beyond (only past the largest unit).
    std::string number = std::abs(in_unit) >= 9999.5 ? std::format("{:.0f}", in_unit) : std::format("{:.4g}", in_unit);
    if (!unit.name.empty()) {
        number += ' ';
        // One of them is one hour, not one hours.
        const bool one = number == "1 " || number == "-1 ";
        if (one && unit.name == "centuries") {
            number += "century";
        } else if (one && (unit.name == "hours" || unit.name == "days" || unit.name == "years" ||
                           unit.name == "degrees" || unit.name.starts_with("light-"))) {
            number += unit.name.substr(0, unit.name.size() - 1);
        } else {
            number += unit.name;
        }
    }
    return number;
}

std::string describe(Measure measure, double value) {
    // The unit is chosen for the value as it is written: 0.99996 m is "1 m", not "1000 mm".
    double written = value;
    if (value != 0.0 && std::isfinite(value)) {
        const double digit = std::pow(10.0, std::floor(std::log10(std::abs(value))) - 3.0);
        written = std::round(value / digit) * digit;
    }
    return describe(value, unit_for(measure, written));
}

} // namespace stf::view
