// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;

namespace stf::view {

namespace {

constexpr double arcseconds_per_radian = 648'000.0 / 3.141592653589793;

// The size and shape of the Keplerian orbit through a relative state.
struct Shape {
    Vec3 eccentricity = Vec3::Zero(); // points to periapsis; its length is the eccentricity
    double semi_major_axis = 0.0;     // negative or infinite if not bound
    [[nodiscard]] bool bound() const { return semi_major_axis > 0.0 && std::isfinite(semi_major_axis); }
};

Shape shape_of(double mu, const RelativeState& relative) {
    // Vis-viva: v^2 = mu (2/r - 1/a).
    const double inverse_a = 2.0 / relative.position.norm() - relative.velocity.squaredNorm() / mu;
    return {.eccentricity = eccentricity_vector(mu, relative), .semi_major_axis = 1.0 / inverse_a};
}

RelativeState relative_state(const State& state, std::size_t body, std::size_t around) {
    return {.position = state.position[body] - state.position[around],
            .velocity = state.velocity[body] - state.velocity[around]};
}

} // namespace

void conservation_series(const History& history, ConservationSeries& out) {
    const std::size_t count = history.size();
    out.days.resize(count);
    out.energy.resize(count);
    out.momentum.resize(count);
    out.angular_momentum.resize(count);
    out.barycenter.resize(count);
    out.energy_change.resize(count);
    out.momentum_change.resize(count);
    out.angular_momentum_change.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        const Diagnostics& diagnostics = history.diagnostics(i);
        out.days[i] = history.time(i) / constants::day;
        out.energy[i] = diagnostics.energy_error;
        out.momentum[i] = diagnostics.momentum_error;
        out.angular_momentum[i] = diagnostics.angular_momentum_error;
        out.barycenter[i] = diagnostics.barycenter_drift;
        out.energy_change[i] = diagnostics.energy_change;
        out.momentum_change[i] = diagnostics.momentum_change;
        out.angular_momentum_change[i] = diagnostics.angular_momentum_change;
    }
}

void orbit_series(const History& history, std::span<const double> gm, std::size_t body, std::size_t around,
                  PpnParameters ppn, double inverse_c2, OrbitSeries& out) {
    const std::size_t count = history.size();
    out.days.resize(count);
    out.periapsis_turn.resize(count);
    out.semi_major_axis.resize(count);
    out.eccentricity.resize(count);
    out.predicted_turn.clear();
    out.period = 0.0;
    out.predicted_rate = 0.0;
    if (count == 0 || body == around || body >= history.body_count() || around >= history.body_count()) {
        out.days.clear();
        out.periapsis_turn.clear();
        out.semi_major_axis.clear();
        out.eccentricity.clear();
        return;
    }

    const double mu = gm[body] + gm[around];
    double turned = 0.0; // radians
    Vec3 before = Vec3::Zero();
    for (std::size_t i = 0; i < count; ++i) {
        const RelativeState relative = {.position = history.position(i, body) - history.position(i, around),
                                        .velocity = history.velocity(i, body) - history.velocity(i, around)};
        const Shape shape = shape_of(mu, relative);
        const double eccentricity = shape.eccentricity.norm();

        // The angle from the previous direction of periapsis to this one, about the axis the
        // body goes around. Adding up the steps counts whole turns. A circular orbit has no
        // periapsis: nothing is added while the direction means nothing.
        const bool has_direction = eccentricity > 1.0e-13;
        if (i > 0 && has_direction && before.squaredNorm() > 0.0) {
            const Vec3 axis = relative.position.cross(relative.velocity).normalized();
            turned += std::atan2(before.cross(shape.eccentricity).dot(axis), before.dot(shape.eccentricity));
        }
        if (has_direction) {
            before = shape.eccentricity;
        }

        out.days[i] = history.time(i) / constants::day;
        out.periapsis_turn[i] = turned * arcseconds_per_radian;
        out.semi_major_axis[i] = shape.bound() ? shape.semi_major_axis : std::numeric_limits<double>::quiet_NaN();
        out.eccentricity[i] = eccentricity;

        if (i == 0 && shape.bound() && eccentricity < 1.0) {
            out.period = orbital_period(mu, shape.semi_major_axis);
            if (inverse_c2 > 0.0) {
                const double per_orbit =
                    periapsis_advance_per_orbit(mu, shape.semi_major_axis, eccentricity, ppn, inverse_c2);
                out.predicted_rate = per_orbit * arcseconds_per_radian / (out.period / constants::day);
            }
        }
    }
    if (out.period > 0.0 && inverse_c2 > 0.0) {
        out.predicted_turn.resize(count);
        for (std::size_t i = 0; i < count; ++i) {
            out.predicted_turn[i] = out.predicted_rate * (out.days[i] - out.days[0]);
        }
    }
}

int primary_of(std::span<const double> gm, const State& state, std::size_t body) {
    int primary = -1;
    double strongest = 0.0;
    for (std::size_t other = 0; other < gm.size(); ++other) {
        if (other == body || !(gm[other] > gm[body])) {
            continue;
        }
        const double distance = (state.position[other] - state.position[body]).norm();
        const double tide = gm[other] / (distance * distance * distance);
        if (tide > strongest) {
            strongest = tide;
            primary = static_cast<int>(other);
        }
    }
    return primary;
}

OrbitChoice default_orbit(std::span<const double> gm, const State& state) {
    const std::size_t count = gm.size();
    std::vector<int> primary(count);
    std::vector<bool> has_satellite(count, false);
    for (std::size_t body = 0; body < count; ++body) {
        primary[body] = primary_of(gm, state, body);
        if (primary[body] >= 0) {
            has_satellite[static_cast<std::size_t>(primary[body])] = true;
        }
    }

    // The fastest relativistic turn of periapsis; a body with a satellite only if there is
    // no other choice.
    OrbitChoice best;
    double best_rate = 0.0;
    bool best_swings = true;
    for (std::size_t body = 0; body < count; ++body) {
        if (primary[body] < 0 || !(gm[body] > 0.0)) {
            continue;
        }
        const auto around = static_cast<std::size_t>(primary[body]);
        const double mu = gm[body] + gm[around];
        const Shape shape = shape_of(mu, relative_state(state, body, around));
        const double eccentricity = shape.eccentricity.norm();
        if (!shape.bound() || eccentricity >= 1.0) {
            continue;
        }
        const double rate = periapsis_advance_per_orbit(mu, shape.semi_major_axis, eccentricity) /
                            orbital_period(mu, shape.semi_major_axis);
        const bool swings = has_satellite[body];
        if ((best_swings && !swings) || (best_swings == swings && rate > best_rate)) {
            best = {.body = static_cast<int>(body), .around = primary[body]};
            best_rate = rate;
            best_swings = swings;
        }
    }
    return best;
}

} // namespace stf::view
