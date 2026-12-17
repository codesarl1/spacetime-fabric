// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Numeric building blocks that protect accuracy over long integrations.
export module stf.core:numerics;

export namespace stf {

/// Running sum with error compensation (Neumaier's improvement of Kahan summation).
///
/// Adding many small increments to a large value loses the low bits of each increment; over
/// millions of integration steps those losses accumulate. This keeps the lost part in a second
/// variable and adds it back, so the error stays at the level of a single rounding instead of
/// growing with the number of terms.
///
/// It relies on IEEE arithmetic being performed exactly as written, which is why the project
/// is built with floating-point contraction off and never with fast-math.
class CompensatedSum {
public:
    constexpr CompensatedSum() noexcept = default;
    constexpr explicit CompensatedSum(double initial) noexcept : sum_(initial) {}

    constexpr void add(double x) noexcept {
        const double t = sum_ + x;
        if (magnitude(sum_) >= magnitude(x)) {
            compensation_ += (sum_ - t) + x; // low bits of x were lost
        } else {
            compensation_ += (x - t) + sum_; // low bits of the running sum were lost
        }
        sum_ = t;
    }

    constexpr CompensatedSum& operator+=(double x) noexcept {
        add(x);
        return *this;
    }

    /// The compensated total.
    [[nodiscard]] constexpr double value() const noexcept { return sum_ + compensation_; }

private:
    static constexpr double magnitude(double v) noexcept { return v < 0.0 ? -v : v; }

    double sum_ = 0.0;
    double compensation_ = 0.0;
};

} // namespace stf
