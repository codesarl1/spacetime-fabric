// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>
#include <optional>
#include <vector>

export module stf.sim:history;

import stf.core;
import stf.dynamics;

export namespace stf {

/// How well the simulation is conserving what it should conserve. All zero at the start.
struct Diagnostics {
    double energy_error = 0.0;            ///< change of the total energy, relative to its size
    double momentum_error = 0.0;          ///< change of the total momentum, relative to the sum of |momenta|
    double angular_momentum_error = 0.0;  ///< change of the total angular momentum, relative
    double barycenter_drift = 0.0;        ///< departure of the barycentre from uniform motion [m]
    double energy_change = 0.0;           ///< change of the total energy [J]
    double momentum_change = 0.0;         ///< size of the change of the total momentum [N s]
    double angular_momentum_change = 0.0; ///< size of the change of the total angular momentum [J s]
};

/// A record of the recent past: positions and velocities of all bodies and the diagnostics,
/// sampled at regular intervals. It holds a fixed number of samples; new ones replace the
/// oldest.
///
/// Used to draw trails and to plot the diagnostics and the orbits against time.
class History {
public:
    History(std::size_t body_count, std::size_t capacity);

    [[nodiscard]] std::size_t body_count() const noexcept { return body_count_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    void clear() noexcept;

    /// Appends a sample, dropping the oldest if the history is full.
    void push(double time, const State& state, const Diagnostics& diagnostics);

    /// Removes the newest sample. Used when time runs backwards over recorded ground.
    void pop_newest() noexcept;

    // Samples are numbered from 0, the oldest, to size() - 1, the newest.

    [[nodiscard]] double time(std::size_t sample) const noexcept { return time_[slot(sample)]; }
    [[nodiscard]] Vec3 position(std::size_t sample, std::size_t body) const noexcept;
    [[nodiscard]] Vec3 velocity(std::size_t sample, std::size_t body) const noexcept;
    [[nodiscard]] const Diagnostics& diagnostics(std::size_t sample) const noexcept {
        return diagnostics_[slot(sample)];
    }

    /// Copies the trail of one body into `out`, oldest sample first, and returns the number of
    /// samples written. If `out` is shorter than the history, the newest samples are kept.
    ///
    /// With `relative_to`, each position is given relative to that body's position at the same
    /// instant: the trail as seen from it (the Moon's path around the Earth, say).
    std::size_t copy_trail(std::size_t body, Vec3ArrayView out,
                           std::optional<std::size_t> relative_to = std::nullopt) const noexcept;

private:
    [[nodiscard]] std::size_t slot(std::size_t sample) const noexcept { return (first_ + sample) % capacity_; }

    std::size_t body_count_;
    std::size_t capacity_;
    std::size_t first_ = 0; // slot of the oldest sample
    std::size_t size_ = 0;
    std::vector<double> time_;
    std::vector<double> x_, y_, z_;    // positions: capacity * body_count, sample-major
    std::vector<double> vx_, vy_, vz_; // velocities, likewise
    std::vector<Diagnostics> diagnostics_;
};

} // namespace stf
