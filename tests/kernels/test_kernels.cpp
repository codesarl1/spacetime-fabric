// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.kernels;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::Vec3Array;

// Runs the enclosing test case once for every kernel set compiled into this build.
#define EACH_KERNEL_SET()                                                                                              \
    stf::kernels::available()[GENERATE_COPY(Catch::Generators::range(std::size_t{0}, stf::kernels::available().size()))]

namespace {

constexpr double inverse_c2 = 1.0 / stf::constants::c2;

struct Bodies {
    std::vector<double> gm;
    Vec3Array position;
    Vec3Array velocity;

    void add(double gm_value, const Vec3& r, const Vec3& v) {
        gm.push_back(gm_value);
        position.push_back(r);
        velocity.push_back(v);
    }
    [[nodiscard]] std::size_t size() const { return gm.size(); }
    [[nodiscard]] stf::kernels::BodyView view() const {
        return {.gm = gm, .position = position.view(), .velocity = velocity.view()};
    }
};

struct Result {
    Vec3Array newtonian;
    std::vector<double> potential;
    Vec3Array correction;
};

Result evaluate(const stf::kernels::KernelSet& kernels, const Bodies& bodies, stf::PpnParameters ppn = {},
                double inv_c2 = inverse_c2) {
    Result result{.newtonian = Vec3Array(bodies.size()),
                  .potential = std::vector<double>(bodies.size()),
                  .correction = Vec3Array(bodies.size())};
    kernels.newtonian_gravity(bodies.view(), result.newtonian.view(), result.potential);
    kernels.post_newtonian_correction(bodies.view(), result.newtonian.view(), result.potential, ppn, inv_c2,
                                      result.correction.view());
    return result;
}

// A solar-system-like random configuration: one heavy body, the rest spread over ~1 au with
// orbital-scale velocities.
Bodies random_system(std::size_t count, std::uint64_t seed) {
    std::mt19937_64 generator(seed);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    std::uniform_real_distribution<double> exponent(12.0, 17.0);

    Bodies bodies;
    for (std::size_t i = 0; i < count; ++i) {
        const double gm = (i == 0) ? stf::constants::de440::gm_sun : std::pow(10.0, exponent(generator));
        const Vec3 r = stf::constants::au * Vec3(unit(generator), unit(generator), unit(generator));
        const Vec3 v = 3.0e4 * Vec3(unit(generator), unit(generator), unit(generator));
        bodies.add(gm, r, v);
    }
    return bodies;
}

double max_norm(const Vec3Array& values) {
    double largest = 0.0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        largest = std::max(largest, values[i].norm());
    }
    return largest;
}

} // namespace

TEST_CASE("kernel registry lists the scalar reference first", "[kernels]") {
    const auto sets = stf::kernels::available();
    REQUIRE_FALSE(sets.empty());
    CHECK(sets.front().name == "scalar");
    CHECK(&stf::kernels::reference() == &sets.front());

    for (const auto& set : sets) {
        CHECK(stf::kernels::find(set.name) == &set);
        CHECK(set.newtonian_gravity != nullptr);
        CHECK(set.post_newtonian_correction != nullptr);
        CHECK(set.field_potential != nullptr);
        CHECK(set.field_gradient != nullptr);
        CHECK(set.field_tidal != nullptr);
    }
    CHECK(stf::kernels::find("no-such-kernels") == nullptr);
}

// STF_ENABLE_HIGHWAY and STF_ENABLE_XSIMD add a set each; a build without them has none of
// their code.
TEST_CASE("the build switches decide which kernel sets exist", "[kernels]") {
    std::string names;
    for (const auto& set : stf::kernels::available()) {
        names += (names.empty() ? "" : ",") + std::string(set.name);
    }
    CHECK(names == STF_EXPECTED_KERNEL_SETS);
}

TEST_CASE("every kernel set says which instructions it runs on", "[kernels]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    REQUIRE(kernels.instructions != nullptr);
    const std::string_view instructions = kernels.instructions();
    CAPTURE(instructions);
    CHECK_FALSE(instructions.empty());
    CHECK(kernels.instructions() == instructions); // the choice is made once

#if defined(__aarch64__)
    // Every 64-bit Arm processor has NEON, and each library says so in its own words.
    if (kernels.name != "scalar") {
        std::string lower(instructions);
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool arm = lower.contains("neon") || lower.contains("sve");
        CHECK(arm);
    }
#endif
}

TEST_CASE("the active kernel set can be switched at run time", "[kernels]") {
    const std::string original(stf::kernels::active().name);
    CHECK(original == STF_EXPECTED_DEFAULT_KERNEL_SET); // the STF_SIMD build switch

    CHECK_FALSE(stf::kernels::set_active("no-such-kernels"));
    CHECK(stf::kernels::active().name == original);

    for (const auto& set : stf::kernels::available()) {
        REQUIRE(stf::kernels::set_active(set.name));
        CHECK(stf::kernels::active().name == set.name);
    }
    REQUIRE(stf::kernels::set_active(original));
}

TEST_CASE("Newtonian gravity of two bodies matches the textbook formula", "[kernels][newtonian]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const double gm_earth = stf::constants::de440::gm_earth;
    const double gm_moon = stf::constants::de440::gm_moon;
    const double distance = 384'400'000.0;

    Bodies bodies;
    bodies.add(gm_earth, Vec3(0.0, 0.0, 0.0), Vec3::Zero());
    bodies.add(gm_moon, Vec3(distance, 0.0, 0.0), Vec3::Zero());
    const Result result = evaluate(kernels, bodies);

    // Each body accelerates towards the other with GM_other / r^2.
    CHECK_THAT(result.newtonian.x[0], WithinRel(gm_moon / (distance * distance), 1e-15));
    CHECK_THAT(result.newtonian.x[1], WithinRel(-gm_earth / (distance * distance), 1e-15));
    CHECK(result.newtonian.y[0] == 0.0);
    CHECK(result.newtonian.z[1] == 0.0);

    // The potential at each body is that of the other one.
    CHECK_THAT(result.potential[0], WithinRel(gm_moon / distance, 1e-15));
    CHECK_THAT(result.potential[1], WithinRel(gm_earth / distance, 1e-15));
}

TEST_CASE("a single body feels nothing", "[kernels]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    Bodies bodies;
    bodies.add(1.0e20, Vec3(1.0, 2.0, 3.0), Vec3(4.0, 5.0, 6.0));
    const Result result = evaluate(kernels, bodies);

    CHECK(result.newtonian[0] == Vec3::Zero());
    CHECK(result.potential[0] == 0.0);
    CHECK(result.correction[0] == Vec3::Zero());
}

TEST_CASE("Newtonian forces cancel in pairs", "[kernels][newtonian]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const Bodies bodies = random_system(9, 42);
    const Result result = evaluate(kernels, bodies);

    // Newton's third law: sum of GM_i a_i vanishes. Compare with the sum of magnitudes.
    Vec3 total = Vec3::Zero();
    double scale = 0.0;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        total += bodies.gm[i] * result.newtonian[i];
        scale += bodies.gm[i] * result.newtonian[i].norm();
    }
    CHECK(total.norm() <= 1e-14 * scale);
}

TEST_CASE("every kernel set agrees with the scalar reference", "[kernels]") {
    const auto& kernels = EACH_KERNEL_SET();
    // Around the lengths of vectors (2, 4 and 8 doubles), so that body i falls in every lane
    // and the bodies left over after the whole vectors number from none to all but one.
    const std::size_t count =
        GENERATE(std::size_t{2}, std::size_t{3}, std::size_t{4}, std::size_t{5}, std::size_t{7}, std::size_t{8},
                 std::size_t{9}, std::size_t{16}, std::size_t{17}, std::size_t{33});
    CAPTURE(kernels.name, count);

    const Bodies bodies = random_system(count, 1000 + count);
    const stf::PpnParameters ppn{.beta = 1.25, .gamma = 0.75}; // exercise every coefficient
    const Result expected = evaluate(stf::kernels::reference(), bodies, ppn);
    const Result actual = evaluate(kernels, bodies, ppn);

    // The terms are identical; only their summation order may differ. Allow a few rounding
    // errors relative to the largest value, which bounds the size of the terms being summed.
    const double tolerance = 64.0 * std::numeric_limits<double>::epsilon();
    const double newtonian_scale = max_norm(expected.newtonian);
    const double correction_scale = max_norm(expected.correction);
    const double potential_scale = *std::ranges::max_element(expected.potential);

    for (std::size_t i = 0; i < count; ++i) {
        CAPTURE(i);
        CHECK((actual.newtonian[i] - expected.newtonian[i]).norm() <= tolerance * newtonian_scale);
        CHECK((actual.correction[i] - expected.correction[i]).norm() <= tolerance * correction_scale);
        CHECK(std::abs(actual.potential[i] - expected.potential[i]) <= tolerance * potential_scale);
    }
}

// The other side of the comparison above: a set that is not the reference adds the terms in
// another order, and with enough bodies that shows in the last bits. A set that only handed
// everything to the reference would pass every other test here, and be timed in its place.
TEST_CASE("the other kernel sets are implementations of their own", "[kernels]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);
    if (&kernels == &stf::kernels::reference()) {
        SUCCEED();
        return;
    }

    const Bodies bodies = random_system(33, 77);
    const Result expected = evaluate(stf::kernels::reference(), bodies);
    const Result actual = evaluate(kernels, bodies);
    std::size_t different = 0;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        different += actual.newtonian[i] != expected.newtonian[i] ? 1U : 0U;
        different += actual.correction[i] != expected.correction[i] ? 1U : 0U;
    }
    CHECK(different > 0);
}

// With one or two massive bodies among massless ones every sum has at most two terms that are
// not zero, and adding two numbers gives the same in either order. What is left to compare is
// the arithmetic of each pair, which every kernel set must do exactly as the reference does.
TEST_CASE("each pair's term is the reference's to the last bit", "[kernels][pn]") {
    const auto& kernels = EACH_KERNEL_SET();
    const std::size_t count = GENERATE(std::size_t{2}, std::size_t{5}, std::size_t{9}, std::size_t{33});
    const std::size_t heavy = GENERATE_COPY(std::size_t{0}, count / 2, count - 1);
    const bool companion = GENERATE(false, true);
    // A second massive body: its pull on the first brings in the terms with the acceleration
    // of the attracting body, which are zero when everything else is massless.
    const std::size_t second = (heavy + 1 + count / 3) % count;
    CAPTURE(kernels.name, count, heavy, companion, second);
    REQUIRE(second != heavy);

    Bodies bodies = random_system(count, 500 + count);
    for (std::size_t i = 0; i < count; ++i) {
        bodies.gm[i] = 0.0;
    }
    bodies.gm[heavy] = stf::constants::de440::gm_sun;
    if (companion) {
        bodies.gm[second] = 1.0e-3 * stf::constants::de440::gm_sun;
    }
    const stf::PpnParameters ppn{.beta = 1.25, .gamma = 0.75};
    const Result expected = evaluate(stf::kernels::reference(), bodies, ppn);
    const Result actual = evaluate(kernels, bodies, ppn);

    for (std::size_t i = 0; i < count; ++i) {
        CAPTURE(i);
        CHECK(actual.newtonian[i] == expected.newtonian[i]);
        CHECK(actual.potential[i] == expected.potential[i]);
        CHECK(actual.correction[i] == expected.correction[i]);
        if (i != heavy || companion) {
            CHECK(expected.newtonian[i].norm() > 0.0); // something pulls on it
            CHECK(expected.correction[i].norm() > 0.0);
        }
    }
}

TEST_CASE("the post-Newtonian correction is exactly proportional to 1/c^2", "[kernels][pn]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const Bodies bodies = random_system(5, 7);
    const Result once = evaluate(kernels, bodies, {}, inverse_c2);
    const Result twice = evaluate(kernels, bodies, {}, 2.0 * inverse_c2); // doubling is exact
    const Result none = evaluate(kernels, bodies, {}, 0.0);               // c -> infinity

    for (std::size_t i = 0; i < bodies.size(); ++i) {
        CHECK(twice.correction[i] == 2.0 * once.correction[i]);
        CHECK(none.correction[i] == Vec3::Zero());
    }
}

TEST_CASE("the post-Newtonian correction has solar-system magnitude", "[kernels][pn]") {
    // For Mercury around the Sun the correction is of order (v/c)^2 ~ 3e-8 of the Newtonian pull.
    const double gm_sun = stf::constants::de440::gm_sun;
    const double r = 0.387 * stf::constants::au;
    const double v = std::sqrt(gm_sun / r);

    Bodies bodies;
    bodies.add(gm_sun, Vec3::Zero(), Vec3::Zero());
    bodies.add(stf::constants::de440::gm_mercury, Vec3(r, 0.0, 0.0), Vec3(0.0, v, 0.0));
    const Result result = evaluate(stf::kernels::reference(), bodies);

    const double ratio = result.correction[1].norm() / result.newtonian[1].norm();
    CHECK(ratio > 1e-8);
    CHECK(ratio < 1e-7);
}

// Independent check of the N-body equations: for two bodies the relative acceleration has a
// well-known closed form at first post-Newtonian order (the 1PN part of the centre-of-mass
// relative acceleration in harmonic coordinates; see e.g. Blanchet, "Gravitational Radiation
// from Post-Newtonian Sources and Inspiralling Compact Binaries", Living Rev. Relativity 17:2
// (2014)):
//
//   a = -(GM/r^2) n + (GM / (c^2 r^2)) { n [ (4 + 2 eta) GM/r - (1 + 3 eta) v^2 + (3/2) eta rdot^2 ]
//                                         + (4 - 2 eta) rdot v }
//
// with M = m1 + m2, eta = m1 m2 / M^2, r = r1 - r2, n = r/|r|, v = v1 - v2, rdot = n.v, valid
// when the velocities satisfy the Newtonian centre-of-mass relation m1 v1 + m2 v2 = 0.
TEST_CASE("two-body post-Newtonian acceleration matches the closed form", "[kernels][pn]") {
    const auto& kernels = EACH_KERNEL_SET();
    const double mass_ratio = GENERATE(1.0, 0.3, 1.0e-3, 1.0e-9);
    CAPTURE(kernels.name, mass_ratio);

    const double gm1 = 1.0e20;
    const double gm2 = mass_ratio * gm1;
    const double gm = gm1 + gm2;
    const double eta = gm1 * gm2 / (gm * gm);

    // An eccentric, inclined configuration so that no term vanishes by symmetry.
    const Vec3 r(4.0e10, -2.5e10, 1.0e10);
    const Vec3 v(1.1e4, 3.7e4, -0.9e4);

    Bodies bodies;
    bodies.add(gm1, (gm2 / gm) * r, (gm2 / gm) * v);
    bodies.add(gm2, -(gm1 / gm) * r, -(gm1 / gm) * v);
    const Result result = evaluate(kernels, bodies);

    const double distance = r.norm();
    const Vec3 n = r / distance;
    const double rdot = n.dot(v);
    const Vec3 expected =
        (gm / (distance * distance)) * inverse_c2 *
        (n * ((4.0 + 2.0 * eta) * gm / distance - (1.0 + 3.0 * eta) * v.squaredNorm() + 1.5 * eta * rdot * rdot) +
         (4.0 - 2.0 * eta) * rdot * v);

    const Vec3 relative_correction = result.correction[0] - result.correction[1];
    CHECK((relative_correction - expected).norm() <= 1e-12 * expected.norm());

    // And the Newtonian part of the relative acceleration is -GM n / r^2.
    const Vec3 relative_newtonian = result.newtonian[0] - result.newtonian[1];
    CHECK((relative_newtonian + (gm / (distance * distance)) * n).norm() <= 1e-14 * gm / (distance * distance));
}

// For a massless body the equations reduce to the motion of a test particle in the PPN metric
// of the other body at rest, the standard result with only beta and gamma non-trivial (see
// e.g. Will, "Theory and Experiment in Gravitational Physics"):
//
//   a = -(GM/r^2) n + (GM / (c^2 r^2)) { n [ 2 (beta + gamma) GM/r - gamma v^2 ] + 2 (1 + gamma) rdot v }
TEST_CASE("a massless body moves as a test particle in the PPN metric", "[kernels][pn]") {
    const auto& kernels = EACH_KERNEL_SET();
    const stf::PpnParameters ppn = GENERATE(stf::PpnParameters{1.0, 1.0}, stf::PpnParameters{1.3, 1.0},
                                            stf::PpnParameters{1.0, 0.6}, stf::PpnParameters{0.8, 1.7});
    CAPTURE(kernels.name, ppn.beta, ppn.gamma);

    const double gm = stf::constants::de440::gm_sun;
    const Vec3 r(5.0e10, 2.0e10, -1.0e10);
    const Vec3 v(-1.5e4, 4.0e4, 0.7e4);

    Bodies bodies;
    bodies.add(gm, Vec3::Zero(), Vec3::Zero());
    bodies.add(0.0, r, v);
    const Result result = evaluate(kernels, bodies, ppn);

    const double distance = r.norm();
    const Vec3 n = r / distance;
    const double rdot = n.dot(v);
    const Vec3 expected = (gm / (distance * distance)) * inverse_c2 *
                          (n * (2.0 * (ppn.beta + ppn.gamma) * gm / distance - ppn.gamma * v.squaredNorm()) +
                           2.0 * (1.0 + ppn.gamma) * rdot * v);

    CHECK((result.correction[1] - expected).norm() <= 1e-12 * expected.norm());
    // The massive body is not affected by a massless one.
    CHECK(result.newtonian[0] == Vec3::Zero());
    CHECK(result.correction[0] == Vec3::Zero());
}

TEST_CASE("accelerations do not depend on where the origin is or how the axes point", "[kernels][invariance]") {
    const auto& kernels = EACH_KERNEL_SET();
    CAPTURE(kernels.name);

    const Bodies bodies = random_system(6, 99);
    const Result original = evaluate(kernels, bodies);

    const stf::Mat3 rotation = (Eigen::AngleAxisd(0.7, Vec3(1.0, 2.0, -0.5).normalized()) *
                                Eigen::AngleAxisd(-1.9, Vec3(0.2, -1.0, 0.4).normalized()))
                                   .toRotationMatrix();

    SECTION("rotation") {
        Bodies rotated;
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            rotated.add(bodies.gm[i], rotation * bodies.position[i], rotation * bodies.velocity[i]);
        }
        const Result result = evaluate(kernels, rotated);
        const double newtonian_scale = max_norm(original.newtonian);
        const double correction_scale = max_norm(original.correction);
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            CAPTURE(i);
            CHECK((result.newtonian[i] - rotation * original.newtonian[i]).norm() <= 1e-13 * newtonian_scale);
            CHECK((result.correction[i] - rotation * original.correction[i]).norm() <= 1e-13 * correction_scale);
            CHECK_THAT(result.potential[i], WithinRel(original.potential[i], 1e-13));
        }
    }

    SECTION("translation") {
        // A shift smaller than the separations, so that it does not cost significant digits.
        const Vec3 shift(1.0e9, -2.0e9, 0.5e9);
        Bodies shifted;
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            shifted.add(bodies.gm[i], bodies.position[i] + shift, bodies.velocity[i]);
        }
        const Result result = evaluate(kernels, shifted);
        const double newtonian_scale = max_norm(original.newtonian);
        const double correction_scale = max_norm(original.correction);
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            CAPTURE(i);
            CHECK((result.newtonian[i] - original.newtonian[i]).norm() <= 1e-12 * newtonian_scale);
            CHECK((result.correction[i] - original.correction[i]).norm() <= 1e-12 * correction_scale);
        }
    }
}
