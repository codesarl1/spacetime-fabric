// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C++23 features Spacetime Fabric may use, each exercised once.
//
// Rule for the code base: a C++23 feature may be used only if it appears here. To start using
// another one, add it to this file first; the build on every supported platform then proves it
// is available everywhere.
//
// Known to be missing from the reference toolchain (Clang 23 + libc++ 23) and therefore not
// allowed: std::generator, <stacktrace>, std::move_only_function, views::chunk / slide,
// views::cartesian_product (found missing by this file), <stdfloat>, constexpr <cmath>, and
// `import std`.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <flat_map>
#include <format>
#include <functional>
#include <mdspan>
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

// --- language ---------------------------------------------------------------------------------

struct Counter {
    int value = 0;

    // Explicit object parameter ("deducing this"): one function for const and non-const use.
    template <class Self>
    auto&& get(this Self&& self) {
        return std::forward<Self>(self).value;
    }
};

struct Grid {
    std::array<int, 6> cells{};

    // Multidimensional subscript operator.
    constexpr int& operator[](std::size_t row, std::size_t column) { return cells[row * 3 + column]; }
};

struct Doubler {
    // Static call operator.
    static constexpr int operator()(int x) { return 2 * x; }
};

constexpr int compile_time_or_run_time() {
    if consteval {
        return 1;
    } else {
        return 2;
    }
}

enum class Colour : std::uint8_t { red = 7 };

std::expected<double, std::string> safe_divide(double numerator, double denominator) {
    if (denominator == 0.0) {
        return std::unexpected("division by zero");
    }
    return numerator / denominator;
}

} // namespace

TEST_CASE("C++23 language features in the allowed subset", "[portability]") {
    Counter counter;
    counter.get() = 5;
    const Counter& view = counter;
    CHECK(view.get() == 5);

    Grid grid;
    grid[1, 2] = 9;
    CHECK(grid.cells[5] == 9);

    CHECK(Doubler::operator()(4) == 8);
    CHECK(Doubler{}(5) == 10);

    constexpr int at_compile_time = compile_time_or_run_time();
    STATIC_CHECK(at_compile_time == 1);

    // size_t literal suffix and [[assume]].
    const auto count = 3uz;
    [[assume(count > 0)]];
    CHECK(count == 3);
    CHECK((std::same_as<decltype(count), const std::size_t>));

    // auto(x): an explicit decay-copy.
    std::vector<int> values{1, 2, 3};
    auto copy = auto(values);
    copy.push_back(4);
    CHECK(values.size() == 3);
}

TEST_CASE("C++23 library features in the allowed subset", "[portability]") {
    SECTION("std::expected and its monadic operations") {
        const auto ok = safe_divide(1.0, 4.0).transform([](double v) { return v * 2.0; });
        REQUIRE(ok.has_value());
        CHECK(*ok == 0.5);

        const auto failed = safe_divide(1.0, 0.0);
        REQUIRE_FALSE(failed.has_value());
        CHECK(failed.error() == "division by zero");
        CHECK(failed.value_or(-1.0) == -1.0);
    }

    SECTION("monadic std::optional") {
        const std::optional<int> some = 20;
        CHECK(some.transform([](int v) { return v + 1; }).value_or(0) == 21);
        CHECK(std::optional<int>{}.or_else([] { return std::optional<int>{7}; }).value() == 7);
    }

    SECTION("std::mdspan") {
        std::array<double, 6> storage{};
        const std::mdspan<double, std::dextents<std::size_t, 2>> matrix(storage.data(), 2, 3);
        matrix[1, 2] = 4.5;
        CHECK(storage[5] == 4.5);
        CHECK(matrix.extent(0) == 2);
        CHECK(matrix.extent(1) == 3);
    }

    SECTION("std::flat_map") {
        std::flat_map<int, std::string> bodies;
        bodies[399] = "Earth";
        bodies[10] = "Sun";
        CHECK(bodies.begin()->first == 10); // kept sorted
        CHECK(bodies.contains(399));
    }

    SECTION("ranges: to, zip, enumerate, stride, fold_left, contains") {
        const std::vector<int> a{1, 2, 3, 4};
        const std::vector<int> b{10, 20, 30, 40};

        const auto sums =
            std::views::zip(a, b) |
            std::views::transform([](const auto& pair) { return std::get<0>(pair) + std::get<1>(pair); }) |
            std::ranges::to<std::vector>();
        CHECK(sums == std::vector<int>{11, 22, 33, 44});

        std::ptrdiff_t index_sum = 0;
        for (const auto [index, value] : a | std::views::enumerate) {
            index_sum += index * value;
        }
        CHECK(index_sum == 0 * 1 + 1 * 2 + 2 * 3 + 3 * 4);

        const auto every_other = a | std::views::stride(2) | std::ranges::to<std::vector>();
        CHECK(every_other == std::vector<int>{1, 3});

        CHECK(std::ranges::fold_left(a, 0, std::plus{}) == 10);
        CHECK(std::ranges::contains(b, 30));
    }

    SECTION("utilities: to_underlying, unreachable, std::format and std::print") {
        CHECK(std::to_underlying(Colour::red) == 7);

        const auto classify = [](int v) -> int {
            switch (v) {
            case 0:
                return 10;
            case 1:
                return 11;
            }
            std::unreachable();
        };
        CHECK(classify(1) == 11);

        // Shortest representation that round-trips, which is what we want for printing state.
        CHECK(std::format("{}", 0.1) == "0.1");
        CHECK(std::format("{:.3e}", 149597870700.0) == "1.496e+11");

        std::string sink;
        std::format_to(std::back_inserter(sink), "{}-{}", 1, 2);
        CHECK(sink == "1-2");

        // std::print must compile and link; its output goes to the test's stdout.
        std::print("{}", "");
    }
}
