// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "support.hpp"

import stf.core;
import stf.dynamics;
import stf.kernels;

using stf::Vec3;
using stf::test::advance;
using stf::test::mercury_orbit;
using stf::test::relative;
using stf::test::System;
using stf::test::two_body;

namespace {

constexpr double gm_sun = stf::constants::de440::gm_sun;
constexpr double gm_mercury = stf::constants::de440::gm_mercury;
constexpr double mu = gm_sun + gm_mercury;

// Long integrations in the tests use the scalar kernels: they are the reference, and they are
// much faster than Eigen in unoptimised builds. Agreement between kernel sets is tested in
// tests/kernels.
stf::NewtonianGravity newtonian() {
    return stf::NewtonianGravity(&stf::kernels::reference());
}

// Position error of the integrated relative orbit against exact Kepler motion, relative to
// the semi-major axis.
double kepler_error(stf::Integrator& integrator, int steps_per_orbit, double orbits) {
    const stf::OrbitalElements orbit = mercury_orbit();
    System system = two_body(gm_sun, gm_mercury, orbit);
    const stf::RelativeState initial = relative(system.state);
    const double period = stf::orbital_period(mu, orbit.semi_major_axis);
    const int steps = static_cast<int>(std::lround(orbits * steps_per_orbit));
    const double dt = period / steps_per_orbit;

    stf::NewtonianGravity force = newtonian();
    advance(integrator, force, system, dt, steps);

    const stf::RelativeState exact = stf::propagate_kepler(mu, initial, dt * steps);
    return (relative(system.state).position - exact.position).norm() / orbit.semi_major_axis;
}

double relative_energy_error(const System& system, double initial_energy) {
    return std::abs(stf::invariants(system.gm, system.state, {}, 0.0).energy - initial_energy) /
           std::abs(initial_energy);
}

} // namespace

TEST_CASE("Gauss-Legendre 8 reproduces Keplerian motion", "[dynamics][integrators]") {
    stf::GaussLegendre integrator(4);
    CHECK(integrator.order() == 8);

    // 20 orbits of Mercury with 100 steps per orbit (about 21 hours per step).
    const double error = kepler_error(integrator, 100, 20.0);
    INFO("relative position error after 20 orbits: " << error);
    CHECK(error < 1e-10); // metres on an orbit of 58 million km
}

TEST_CASE("integrators converge at their stated order", "[dynamics][integrators]") {
    struct Case {
        std::string name;
        int order;
        int steps_per_orbit; // coarse enough that the error is far above rounding level
    };
    const Case c = GENERATE(Case{"rk4", 4, 100}, Case{"gl4", 4, 60}, Case{"gl6", 6, 40}, Case{"gl8", 8, 24});
    CAPTURE(c.name);

    const auto make = [&]() -> std::unique_ptr<stf::Integrator> {
        if (c.name == "rk4") {
            return std::make_unique<stf::RungeKutta4>();
        }
        return std::make_unique<stf::GaussLegendre>(c.order / 2);
    };

    const auto coarse = make();
    const auto fine = make();
    REQUIRE(coarse->order() == c.order);

    const double coarse_error = kepler_error(*coarse, c.steps_per_orbit, 1.0);
    const double fine_error = kepler_error(*fine, 2 * c.steps_per_orbit, 1.0);
    const double observed_order = std::log2(coarse_error / fine_error);
    INFO("errors " << coarse_error << " -> " << fine_error << ", observed order " << observed_order);

    // Halving the step divides the error by 2^order.
    CHECK(observed_order > c.order - 0.5);
    CHECK(observed_order < c.order + 0.8);
}

TEST_CASE("Gauss-Legendre steps can be undone by stepping backwards", "[dynamics][integrators]") {
    const stf::OrbitalElements orbit = mercury_orbit();
    const double period = stf::orbital_period(mu, orbit.semi_major_axis);
    const double dt = period / 100.0;
    const int steps = 300;

    const auto round_trip_error = [&](stf::Integrator& integrator) {
        System system = two_body(gm_sun, gm_mercury, orbit);
        const stf::RelativeState initial = relative(system.state);
        stf::NewtonianGravity force = newtonian();
        advance(integrator, force, system, dt, steps);
        advance(integrator, force, system, -dt, steps);
        return (relative(system.state).position - initial.position).norm() / orbit.semi_major_axis;
    };

    stf::GaussLegendre symmetric(4);
    stf::RungeKutta4 not_symmetric;
    const double symmetric_error = round_trip_error(symmetric);
    const double other_error = round_trip_error(not_symmetric);
    INFO("round trip: Gauss-Legendre " << symmetric_error << ", RK4 " << other_error);

    CHECK(symmetric_error < 1e-13);             // rounding only
    CHECK(other_error > 1e3 * symmetric_error); // an ordinary method does not come back
}

TEST_CASE("Gauss-Legendre keeps the energy over many orbits; RK4 loses it", "[dynamics][integrators]") {
    const stf::OrbitalElements orbit = mercury_orbit();
    const double period = stf::orbital_period(mu, orbit.semi_major_axis);
    const int steps_per_orbit = 40;
    const int orbits = 200;
    const double dt = period / steps_per_orbit;

    const auto energy_errors = [&](stf::Integrator& integrator) {
        System system = two_body(gm_sun, gm_mercury, orbit);
        stf::NewtonianGravity force = newtonian();
        const double initial = stf::invariants(system.gm, system.state, {}, 0.0).energy;
        double largest = 0.0;
        for (int i = 0; i < orbits; ++i) {
            advance(integrator, force, system, dt, steps_per_orbit);
            largest = std::max(largest, relative_energy_error(system, initial));
        }
        return std::pair{largest, relative_energy_error(system, initial)};
    };

    stf::GaussLegendre gauss_legendre(4);
    stf::RungeKutta4 runge_kutta;
    const auto [gl_largest, gl_final] = energy_errors(gauss_legendre);
    const auto [rk_largest, rk_final] = energy_errors(runge_kutta);
    INFO("largest relative energy error: Gauss-Legendre " << gl_largest << ", RK4 " << rk_largest);

    CHECK(gl_largest < 1e-12);
    CHECK(rk_final > 1e-6);
    CHECK(rk_final > 1e5 * gl_largest);
}

TEST_CASE("an implicit step that is too long reports that it did not converge", "[dynamics][integrators]") {
    const stf::OrbitalElements orbit = mercury_orbit();
    const double period = stf::orbital_period(mu, orbit.semi_major_axis);
    stf::NewtonianGravity force = newtonian();
    stf::GaussLegendre integrator(4);

    System system = two_body(gm_sun, gm_mercury, orbit);
    const stf::StepResult sensible = integrator.step(force, system.gm, system.state, period / 100.0);
    CHECK(sensible.converged);
    CHECK(sensible.iterations > 1);
    CHECK(sensible.iterations < 30);

    const stf::StepResult absurd = integrator.step(force, system.gm, system.state, 3.0 * period);
    CHECK_FALSE(absurd.converged);
}

TEST_CASE("a step depends only on the state it is given", "[dynamics][integrators]") {
    const stf::OrbitalElements orbit = mercury_orbit();
    const double dt = stf::orbital_period(mu, orbit.semi_major_axis) / 100.0;
    stf::NewtonianGravity force = newtonian();

    // One integrator starts fresh; the other has been used on a different system before.
    stf::GaussLegendre fresh(4);
    stf::GaussLegendre used(4);
    {
        stf::OrbitalElements other = orbit;
        other.eccentricity = 0.5;
        other.true_anomaly = 2.0;
        System warm_up = two_body(gm_sun, 1.0e15, other);
        advance(used, force, warm_up, 0.7 * dt, 5);
    }

    System a = two_body(gm_sun, gm_mercury, orbit);
    System b = two_body(gm_sun, gm_mercury, orbit);
    advance(fresh, force, a, dt, 10);
    advance(used, force, b, dt, 10);

    // Bit-identical, not merely close.
    CHECK(a.state.position.x == b.state.position.x);
    CHECK(a.state.position.y == b.state.position.y);
    CHECK(a.state.position.z == b.state.position.z);
    CHECK(a.state.velocity.x == b.state.velocity.x);
    CHECK(a.state.velocity.y == b.state.velocity.y);
    CHECK(a.state.velocity.z == b.state.velocity.z);
}

namespace {

// A push that changes with time and not with place: a(t) = cos(t) along x, in units where the
// numbers are of order one. Its motion has a closed form,
//   v(t) = v0 + sin t - sin t0,   x(t) = x0 + (v0 - sin t0)(t - t0) + cos t0 - cos t.
class Swing final : public stf::ForceModel {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "swing"; }
    void accelerations(std::span<const double>, const stf::State& state, stf::Vec3Array& out) override {
        out.resize(state.size());
        out.set(0, Vec3(std::cos(time()), 0.0, 0.0));
    }
};

// The error in place after integrating the swing from t0 = 2 to 12 in `steps` steps.
double swing_error(stf::Integrator& integrator, int steps) {
    constexpr double start = 2.0;
    constexpr double length = 10.0;
    const double dt = length / steps;
    Swing force;
    const std::array gm = {0.0};
    stf::State state;
    state.add(Vec3(1.0, 0.0, 0.0), Vec3(0.5, 0.0, 0.0));
    for (int i = 0; i < steps; ++i) {
        const stf::StepResult result = integrator.step(force, gm, state, dt, start + i * dt);
        REQUIRE(result.converged);
    }
    const double end = start + length;
    const double exact = 1.0 + (0.5 - std::sin(start)) * length + std::cos(start) - std::cos(end);
    return std::abs(state.position[0].x() - exact);
}

} // namespace

TEST_CASE("integrators take a force that changes with time at their stages' own times", "[dynamics][integrators]") {
    // Were a stage evaluated at the start of its step instead, the error would fall only as
    // the first power of the step.
    struct Case {
        std::string name;
        int order;
        int steps;
    };
    const Case c = GENERATE(Case{"rk4", 4, 40}, Case{"gl4", 4, 20}, Case{"gl6", 6, 10}, Case{"gl8", 8, 5});
    CAPTURE(c.name);
    const auto make = [&]() -> std::unique_ptr<stf::Integrator> {
        if (c.name == "rk4") {
            return std::make_unique<stf::RungeKutta4>();
        }
        return std::make_unique<stf::GaussLegendre>(c.order / 2);
    };
    const auto coarse = make();
    const auto fine = make();
    const double coarse_error = swing_error(*coarse, c.steps);
    const double fine_error = swing_error(*fine, 2 * c.steps);
    const double observed_order = std::log2(coarse_error / fine_error);
    INFO("errors " << coarse_error << " -> " << fine_error << ", observed order " << observed_order);
    CHECK(observed_order > c.order - 0.5);
    CHECK(observed_order < c.order + 0.8);
}

TEST_CASE("a Gauss-Legendre method has 2, 3 or 4 stages and iterates at least once", "[dynamics][integrators]") {
    CHECK_THROWS_AS(stf::GaussLegendre(1), std::invalid_argument);
    CHECK_THROWS_AS(stf::GaussLegendre(5), std::invalid_argument);
    CHECK_THROWS_AS(stf::GaussLegendre(-2), std::invalid_argument);
    CHECK_THROWS_AS(stf::GaussLegendre(4, 0), std::invalid_argument);
    CHECK_THROWS_AS(stf::gauss_legendre_tableau(7), std::invalid_argument);
    CHECK(stf::GaussLegendre(2).order() == 4);
}

TEST_CASE("a step that meets numbers that are not finite has not converged", "[dynamics][integrators]") {
    stf::NewtonianGravity force = newtonian();
    stf::GaussLegendre integrator(4);
    // Two bodies at the same place: the pull between them has no value (0/0 even between two
    // without mass).
    const double gm = GENERATE(0.0, gm_sun);
    CAPTURE(gm);
    const std::array masses = {gm_sun, gm, gm};
    stf::State state;
    state.add(Vec3::Zero(), Vec3::Zero());
    state.add(Vec3(1.0e11, 0.0, 0.0), Vec3(0.0, 3.0e4, 0.0));
    state.add(Vec3(1.0e11, 0.0, 0.0), Vec3(0.0, 3.1e4, 0.0));
    const stf::StepResult result = integrator.step(force, masses, state, 3600.0);
    CHECK_FALSE(result.converged);
    CHECK(result.iterations < 3); // given up at once, not after every iteration allowed
}
