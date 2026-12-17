// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The integrator's coefficients are generated literals. These tests verify them from first
// principles, independently of the generator: Butcher's simplifying assumptions B(2s), C(s)
// and D(s) together prove that an s-stage method has order 2s.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <limits>

import stf.dynamics;

namespace {

constexpr double tolerance = 4.0 * std::numeric_limits<double>::epsilon();

} // namespace

TEST_CASE("Gauss-Legendre tableaux satisfy the conditions for order 2s", "[dynamics][tableau]") {
    const int s = GENERATE(2, 3, 4);
    CAPTURE(s);
    const stf::ButcherTableau& t = stf::gauss_legendre_tableau(s);
    REQUIRE(t.stages == s);
    REQUIRE(t.order == 2 * s);
    REQUIRE(t.c.size() == static_cast<std::size_t>(s));
    REQUIRE(t.b.size() == static_cast<std::size_t>(s));
    REQUIRE(t.a.size() == static_cast<std::size_t>(s * s));

    SECTION("B(2s): the weights integrate polynomials up to degree 2s - 1 exactly") {
        for (int k = 1; k <= 2 * s; ++k) {
            double sum = 0.0;
            for (int i = 0; i < s; ++i) {
                sum += t.b[static_cast<std::size_t>(i)] * std::pow(t.c[static_cast<std::size_t>(i)], k - 1);
            }
            CAPTURE(k);
            CHECK(std::abs(sum - 1.0 / k) <= tolerance);
        }
    }

    SECTION("C(s): each stage integrates polynomials up to degree s - 1 exactly") {
        for (int k = 1; k <= s; ++k) {
            for (int i = 0; i < s; ++i) {
                double sum = 0.0;
                for (int j = 0; j < s; ++j) {
                    sum += t.a_at(i, j) * std::pow(t.c[static_cast<std::size_t>(j)], k - 1);
                }
                CAPTURE(k, i);
                CHECK(std::abs(sum - std::pow(t.c[static_cast<std::size_t>(i)], k) / k) <= tolerance);
            }
        }
    }

    SECTION("D(s)") {
        for (int k = 1; k <= s; ++k) {
            for (int j = 0; j < s; ++j) {
                double sum = 0.0;
                for (int i = 0; i < s; ++i) {
                    sum += t.b[static_cast<std::size_t>(i)] * std::pow(t.c[static_cast<std::size_t>(i)], k - 1) *
                           t.a_at(i, j);
                }
                const double expected =
                    t.b[static_cast<std::size_t>(j)] * (1.0 - std::pow(t.c[static_cast<std::size_t>(j)], k)) / k;
                CAPTURE(k, j);
                CHECK(std::abs(sum - expected) <= tolerance);
            }
        }
    }
}

TEST_CASE("Gauss-Legendre tableaux are symplectic and time-symmetric", "[dynamics][tableau]") {
    const int s = GENERATE(2, 3, 4);
    CAPTURE(s);
    const stf::ButcherTableau& t = stf::gauss_legendre_tableau(s);
    const auto b = [&](int i) { return t.b[static_cast<std::size_t>(i)]; };
    const auto c = [&](int i) { return t.c[static_cast<std::size_t>(i)]; };

    for (int i = 0; i < s; ++i) {
        for (int j = 0; j < s; ++j) {
            CAPTURE(i, j);
            // Symplecticity (conservation of quadratic invariants): b_i a_ij + b_j a_ji = b_i b_j.
            CHECK(std::abs(b(i) * t.a_at(i, j) + b(j) * t.a_at(j, i) - b(i) * b(j)) <= tolerance);
            // Symmetry: the method run backwards is the same method.
            CHECK(std::abs(t.a_at(s - 1 - i, s - 1 - j) + t.a_at(i, j) - b(j)) <= tolerance);
        }
        CHECK(std::abs(c(s - 1 - i) + c(i) - 1.0) <= tolerance);
        CHECK(std::abs(b(s - 1 - i) - b(i)) <= tolerance);
    }
}
