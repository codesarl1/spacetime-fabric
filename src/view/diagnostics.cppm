// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstddef>
#include <span>
#include <vector>

export module stf.view:diagnostics;

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;

// The recorded past of a simulation laid out for plotting against time. Everything here is
// worked out from the history, so it is the same whenever it is asked for and covers the
// whole of the recorded past, whichever orbit is asked about.

export namespace stf::view {

/// How far the conserved quantities have moved, against time.
struct ConservationSeries {
    std::vector<double> days;                    ///< time since the scenario's epoch [d]
    std::vector<double> energy;                  ///< change of the total energy, relative to its size
    std::vector<double> momentum;                ///< change of the total momentum, relative
    std::vector<double> angular_momentum;        ///< change of the total angular momentum, relative
    std::vector<double> barycenter;              ///< departure of the barycentre from uniform motion [m]
    std::vector<double> energy_change;           ///< change of the total energy [J]
    std::vector<double> momentum_change;         ///< size of the change of the total momentum [N s]
    std::vector<double> angular_momentum_change; ///< size of the change of the total angular momentum [J s]

    [[nodiscard]] std::size_t size() const noexcept { return days.size(); }
};

/// Fills `out` with one value per sample of the history, oldest first.
void conservation_series(const History& history, ConservationSeries& out);

/// The orbit of one body around another, against time. At each recorded instant it is the
/// Keplerian orbit that passes through the body's position and velocity relative to the
/// other at that instant (the "osculating" orbit): the orbit the body would follow from then
/// on if the two were alone and gravity were Newton's. How that orbit changes shows what
/// else acts: the pull of other bodies, and relativity.
struct OrbitSeries {
    std::vector<double> days; ///< time since the scenario's epoch [d]
    /// How far periapsis (the point of closest approach) has turned since the oldest sample,
    /// in the direction of the orbital motion [arcseconds]. Whole turns are counted.
    std::vector<double> periapsis_turn;
    /// What general relativity predicts for the same two bodies alone, with the PPN parameters
    /// given: periapsis advancing steadily, 6 pi mu / (c^2 a (1 - e^2)) per orbit, with a and
    /// e those of the oldest sample [arcseconds]. Empty when the law of gravity is Newton's or
    /// the body is not in orbit.
    std::vector<double> predicted_turn;
    std::vector<double> semi_major_axis; ///< [m]; not a number where the body is not bound
    std::vector<double> eccentricity;

    double period = 0.0;         ///< of the orbit through the oldest sample [s]; zero if not bound
    double predicted_rate = 0.0; ///< of that prediction [arcseconds per day]

    [[nodiscard]] std::size_t size() const noexcept { return days.size(); }
};

/// Fills `out` for the orbit of `body` around `around`, with one value per sample of the
/// history, oldest first. `inverse_c2` is 1/c^2, or zero for Newtonian gravity.
void orbit_series(const History& history, std::span<const double> gm, std::size_t body, std::size_t around,
                  PpnParameters ppn, double inverse_c2, OrbitSeries& out);

/// The body that `body` orbits, or -1 if it is the heaviest. Of the heavier bodies it is the
/// one whose gravity varies most across the body's neighbourhood (the largest GM / r^3): the
/// Earth for the Moon, although the Sun pulls on the Moon twice as hard.
[[nodiscard]] int primary_of(std::span<const double> gm, const State& state, std::size_t body);

/// Two bodies, one in orbit around the other.
struct OrbitChoice {
    int body = -1;
    int around = -1;

    friend bool operator==(const OrbitChoice&, const OrbitChoice&) = default;
};

/// The orbit of a scenario in which relativity shows best: of the bodies in a closed orbit
/// that have no satellite of their own (which would make them swing), the one whose
/// periapsis general relativity turns fastest. Mercury in the solar system, the Moon beside
/// the Earth. Both -1 if nothing is in orbit.
[[nodiscard]] OrbitChoice default_orbit(std::span<const double> gm, const State& state);

} // namespace stf::view
