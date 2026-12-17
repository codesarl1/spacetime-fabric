// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <optional>
#include <vector>

module stf.sim;

import stf.core;
import stf.dynamics;

namespace stf {

History::History(std::size_t body_count, std::size_t capacity)
    : body_count_(body_count), capacity_(std::max<std::size_t>(capacity, 1)), time_(capacity_),
      x_(capacity_ * body_count), y_(capacity_ * body_count), z_(capacity_ * body_count), vx_(capacity_ * body_count),
      vy_(capacity_ * body_count), vz_(capacity_ * body_count), diagnostics_(capacity_) {}

void History::clear() noexcept {
    first_ = 0;
    size_ = 0;
}

void History::push(double time, const State& state, const Diagnostics& diagnostics) {
    assert(state.size() == body_count_);
    std::size_t target = 0;
    if (size_ < capacity_) {
        target = slot(size_);
        ++size_;
    } else {
        target = first_; // overwrite the oldest
        first_ = (first_ + 1) % capacity_;
    }
    time_[target] = time;
    diagnostics_[target] = diagnostics;
    const auto offset = static_cast<std::ptrdiff_t>(target * body_count_);
    std::copy(state.position.x.begin(), state.position.x.end(), x_.begin() + offset);
    std::copy(state.position.y.begin(), state.position.y.end(), y_.begin() + offset);
    std::copy(state.position.z.begin(), state.position.z.end(), z_.begin() + offset);
    std::copy(state.velocity.x.begin(), state.velocity.x.end(), vx_.begin() + offset);
    std::copy(state.velocity.y.begin(), state.velocity.y.end(), vy_.begin() + offset);
    std::copy(state.velocity.z.begin(), state.velocity.z.end(), vz_.begin() + offset);
}

void History::pop_newest() noexcept {
    if (size_ > 0) {
        --size_;
    }
}

Vec3 History::position(std::size_t sample, std::size_t body) const noexcept {
    const std::size_t index = slot(sample) * body_count_ + body;
    return {x_[index], y_[index], z_[index]};
}

Vec3 History::velocity(std::size_t sample, std::size_t body) const noexcept {
    const std::size_t index = slot(sample) * body_count_ + body;
    return {vx_[index], vy_[index], vz_[index]};
}

std::size_t History::copy_trail(std::size_t body, Vec3ArrayView out,
                                std::optional<std::size_t> relative_to) const noexcept {
    assert(body < body_count_);
    const std::size_t count = std::min(size_, out.size());
    const std::size_t skipped = size_ - count; // the oldest samples, if `out` is too short
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t base = slot(skipped + i) * body_count_;
        double px = x_[base + body];
        double py = y_[base + body];
        double pz = z_[base + body];
        if (relative_to) {
            px -= x_[base + *relative_to];
            py -= y_[base + *relative_to];
            pz -= z_[base + *relative_to];
        }
        out.x[i] = px;
        out.y[i] = py;
        out.z[i] = pz;
    }
    return count;
}

} // namespace stf
