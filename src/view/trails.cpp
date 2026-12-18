// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.sim;

namespace stf::view {

namespace {

constexpr std::array<TrailQuantity, 10> quantities = {{
    {TrailColor::body, "body", "Body's own colour", "Each trail in the colour of its body.", "", false, false},
    {TrailColor::distance, "distance", "Distance", "How far the body is: nearest and farthest points of an orbit.", "m",
     true, false},
    {TrailColor::speed, "speed", "Speed", "How fast it moves: fastest where it is nearest (Kepler's second law).",
     "m/s", true, false},
    {TrailColor::radial_speed, "radial_speed", "Speed towards or away",
     "How fast it comes closer (blue) or goes away (red): which half of an orbit falls in.", "m/s", true, true},
    {TrailColor::acceleration, "acceleration", "Acceleration",
     "How hard gravity pulls it, compared with what it is measured from.", "m/s^2", true, false},
    {TrailColor::kinetic_energy, "kinetic_energy", "Kinetic energy",
     "Energy of motion, v\u00b2/2, per kilogram of the body.", "J/kg", true, false},
    {TrailColor::potential_energy, "potential_energy", "Potential energy",
     "-GM/r per kilogram: of the one body, or of all the others when measured from the barycentre.", "J/kg", true,
     false},
    {TrailColor::orbital_energy, "orbital_energy", "Orbital energy",
     "Kinetic plus potential, per kilogram: below zero, the body is bound and cannot leave.", "J/kg", true, false},
    {TrailColor::eccentricity, "eccentricity", "Eccentricity",
     "Of the orbit around what it is measured from, as if the two were alone: 0 a circle, 1 the edge of escape.", "",
     true, false},
    {TrailColor::clock_slowing, "clock_slowing", "Clock slowing",
     "How much slower its clock runs, from its speed and from the gravity of the others.", "", false, false},
}};

bool is_body(int index, std::size_t count) {
    return index >= 0 && static_cast<std::size_t>(index) < count;
}

// Newton's acceleration of body `k` by all the others.
Vec3 acceleration_of(std::span<const double> gm, std::span<const Vec3> position, std::size_t k) {
    Vec3 sum = Vec3::Zero();
    for (std::size_t j = 0; j < position.size(); ++j) {
        if (j != k && gm[j] != 0.0) {
            const Vec3 d = position[j] - position[k];
            const double r = d.norm();
            sum += gm[j] / (r * r * r) * d;
        }
    }
    return sum;
}

// Sum of GM/r over the bodies other than `k`, at its centre [m^2/s^2].
double potential_at(std::span<const double> gm, std::span<const Vec3> position, std::size_t k) {
    double sum = 0.0;
    for (std::size_t j = 0; j < position.size(); ++j) {
        if (j != k && gm[j] != 0.0) {
            sum += gm[j] / (position[j] - position[k]).norm();
        }
    }
    return sum;
}

// Three significant digits, without an exponent.
std::string three_digits(double value) {
    if (value != 0.0 && std::isfinite(value)) {
        const double unit = std::pow(10.0, std::floor(std::log10(std::abs(value))) - 2.0);
        value = std::round(value / unit) * unit;
    }
    const double size = std::abs(value);
    return std::format("{:.{}f}", value, size >= 100.0 ? 0 : size >= 10.0 ? 1 : 2);
}

// A value in the unit, or in a thousandth or a thousand of it, whichever reads best.
std::string scaled(double value, std::string_view unit, std::string_view small_unit, std::string_view large_unit) {
    const double size = std::abs(value);
    if (size != 0.0 && size < 0.9995) {
        return std::format("{} {}", three_digits(value * 1.0e3), small_unit);
    }
    if (size >= 999.5) {
        return std::format("{} {}", three_digits(value / 1.0e3), large_unit);
    }
    return std::format("{} {}", three_digits(value), unit);
}

} // namespace

std::span<const TrailQuantity> trail_quantities() noexcept {
    return quantities;
}

const TrailQuantity& trail_quantity(TrailColor color) noexcept {
    for (const TrailQuantity& quantity : quantities) {
        if (quantity.color == color) {
            return quantity;
        }
    }
    return quantities[0];
}

const TrailQuantity* trail_quantity(std::string_view key) noexcept {
    const auto found = std::ranges::find(quantities, key, &TrailQuantity::key);
    return found != quantities.end() ? &*found : nullptr;
}

double trail_value(TrailColor color, std::span<const double> gm, std::span<const Vec3> position,
                   std::span<const Vec3> velocity, std::size_t body, int from) {
    const std::size_t count = std::min({gm.size(), position.size(), velocity.size()});
    constexpr double none = std::numeric_limits<double>::quiet_NaN();
    if (body >= count || color == TrailColor::body) {
        return none;
    }
    if (color == TrailColor::clock_slowing) {
        return (0.5 * velocity[body].squaredNorm() + potential_at(gm.first(count), position.first(count), body)) /
               constants::c2;
    }
    const bool from_body = is_body(from, count);
    if (from_body && static_cast<std::size_t>(from) == body) {
        return none;
    }
    const auto other = static_cast<std::size_t>(from_body ? from : 0);
    // Where the body is and how it moves, as seen from what it is measured from.
    const Vec3 d = from_body ? Vec3(position[body] - position[other]) : position[body];
    const Vec3 u = from_body ? Vec3(velocity[body] - velocity[other]) : velocity[body];
    const double r = d.norm();
    const double kinetic = 0.5 * u.squaredNorm();
    const auto potential = [&] {
        return from_body ? -gm[other] / r : -potential_at(gm.first(count), position.first(count), body);
    };
    switch (color) {
    case TrailColor::distance:
        return r;
    case TrailColor::speed:
        return u.norm();
    case TrailColor::radial_speed:
        return r > 0.0 ? d.dot(u) / r : 0.0;
    case TrailColor::acceleration: {
        const Vec3 a = acceleration_of(gm.first(count), position.first(count), body);
        return from_body ? (a - acceleration_of(gm.first(count), position.first(count), other)).norm() : a.norm();
    }
    case TrailColor::kinetic_energy:
        return kinetic;
    case TrailColor::potential_energy:
        return potential();
    case TrailColor::orbital_energy:
        // Of the orbit of the two around each other: both masses pull (GM of the pair).
        return from_body ? kinetic - (gm[other] + gm[body]) / r : kinetic + potential();
    case TrailColor::eccentricity: {
        // Around a body, the two alone; around the barycentre, the whole system's GM.
        double mu = 0.0;
        if (from_body) {
            mu = gm[other] + gm[body];
        } else {
            for (std::size_t j = 0; j < count; ++j) {
                mu += gm[j];
            }
        }
        return mu > 0.0 && r > 0.0 ? eccentricity_vector(mu, {.position = d, .velocity = u}).norm() : none;
    }
    case TrailColor::body:
    case TrailColor::clock_slowing:
        break;
    }
    return none;
}

void quantity_series(const History& history, std::span<const double> gm, TrailColor color, std::size_t body, int from,
                     std::vector<double>& out) {
    const std::size_t count = std::min(history.body_count(), gm.size());
    out.resize(history.size());
    std::vector<Vec3> position(count);
    std::vector<Vec3> velocity(count);
    for (std::size_t k = 0; k < history.size(); ++k) {
        for (std::size_t j = 0; j < count; ++j) {
            position[j] = history.position(k, j);
            velocity[j] = history.velocity(k, j);
        }
        out[k] = trail_value(color, gm.first(count), position, velocity, body, from);
    }
}

std::string describe_trail_value(TrailColor color, double value) {
    if (!std::isfinite(value)) {
        return "-";
    }
    switch (color) {
    case TrailColor::distance:
        return describe_length(value);
    case TrailColor::speed:
    case TrailColor::radial_speed:
        return scaled(value, "m/s", "mm/s", "km/s");
    case TrailColor::acceleration:
        return scaled(value, "m/s\u00b2", "mm/s\u00b2", "km/s\u00b2");
    case TrailColor::kinetic_energy:
    case TrailColor::potential_energy:
    case TrailColor::orbital_energy:
        if (std::abs(value) >= 999.5e3) {
            return scaled(value / 1.0e6, "MJ/kg", "kJ/kg", "GJ/kg");
        }
        return scaled(value, "J/kg", "mJ/kg", "kJ/kg");
    case TrailColor::clock_slowing:
        return std::format("{} a day", scaled(value * constants::day * 1.0e3, "ms", "\u00b5s", "s"));
    case TrailColor::eccentricity:
        return std::format("{:.4f}", value);
    case TrailColor::body:
        break;
    }
    return three_digits(value);
}

Measure measure_of(TrailColor color) noexcept {
    switch (color) {
    case TrailColor::distance:
        return Measure::length;
    case TrailColor::speed:
    case TrailColor::radial_speed:
        return Measure::speed;
    case TrailColor::acceleration:
        return Measure::acceleration;
    case TrailColor::kinetic_energy:
    case TrailColor::potential_energy:
    case TrailColor::orbital_energy:
        return Measure::specific_energy;
    case TrailColor::eccentricity:
    case TrailColor::clock_slowing:
    case TrailColor::body:
        break;
    }
    return Measure::none;
}

gfx::Color trail_scale_color(double along, bool two_sided) {
    struct Stop {
        double at;
        gfx::Color color;
    };
    // Bright enough at both ends to be seen against the dark background.
    static constexpr std::array<Stop, 5> one_sided = {{{0.00, {0.30F, 0.42F, 1.00F, 1.0F}},
                                                       {0.25, {0.20F, 0.78F, 1.00F, 1.0F}},
                                                       {0.50, {0.35F, 0.95F, 0.50F, 1.0F}},
                                                       {0.75, {1.00F, 0.86F, 0.25F, 1.0F}},
                                                       {1.00, {1.00F, 0.33F, 0.25F, 1.0F}}}};
    static constexpr std::array<Stop, 3> signed_scale = {
        {{0.0, {0.30F, 0.55F, 1.00F, 1.0F}}, {0.5, {0.82F, 0.82F, 0.82F, 1.0F}}, {1.0, {1.00F, 0.33F, 0.28F, 1.0F}}}};
    const std::span<const Stop> stops = two_sided ? std::span<const Stop>(signed_scale) : one_sided;
    const double t = std::isfinite(along) ? std::clamp(along, 0.0, 1.0) : 0.0;
    std::size_t upper = 1;
    while (upper + 1 < stops.size() && stops[upper].at < t) {
        ++upper;
    }
    const Stop& a = stops[upper - 1];
    const Stop& b = stops[upper];
    const auto f = static_cast<float>((t - a.at) / (b.at - a.at));
    return {a.color.r + f * (b.color.r - a.color.r), a.color.g + f * (b.color.g - a.color.g),
            a.color.b + f * (b.color.b - a.color.b), 1.0F};
}

} // namespace stf::view
