// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A spacecraft checked against the path it flew: Ulysses.
//
// The solar system and the spacecraft are started from JPL's positions and velocities at
// J2000.0 (data/horizons/; the planets from the ephemeris DE441, Ulysses from the trajectory
// its navigators at JPL worked out from tracking it) and propagated with this project's
// equations of motion. At that time Ulysses was 4.2 au from the Sun and 35 degrees south of
// the plane of the planets, falling towards its second passage under the Sun's south pole;
// a year later it was 2.0 au from the Sun, 78 degrees south.
//
// A spacecraft is not moved by gravity alone, and nothing else is modelled here. What was
// found (2026-12-16), comparing every second day of the first sixty:
//
//   - The simulated craft falls behind the real one towards the Sun, smoothly, as if the
//     real one were pushed sunwards by a steady 3.6e-8 m/s^2: a ten-thousandth of the Sun's
//     pull out there. That makes 125 km after 30 days and 21 000 km after a year, in which
//     it travels 3.6 au: 4 and 40 parts in a million of the way.
//   - Between days 58 and 60 the difference jumps by 15 km: one event, of 0.1 m/s or so.
//
// What pushes it has not been established here. It is not this project's doing: a plain
// Newtonian integration written apart from it, in another language, ends 124.92 km from
// JPL's path as well. It is not sunlight, which pushes the other way and a quarter as hard
// (on 8.6 m^2 of antenna and 350 kg about 1.6e-7 m/s^2 at the Earth's distance, and less
// with the square of the distance: 1e-8 at 4.2 au). The craft's own gas is the likely
// cause. Anderson et al. (2002, Phys. Rev. D 65, 082004; sections II F 2 and V D) describe
// a craft whose attitude was changed regularly throughout the mission, whose failed
// nutation damper called for manoeuvres by the hundred, and for which what they measured
// changed after each manoeuvre and was "dominated by (what appear to be) gas leaks"; they
// could not use it to test gravity for that reason. The steady push they report for an
// earlier part of the flight, 1.2e-9 m/s^2 towards the Sun, is thirty times less than
// what is found here. It takes little: less than a gram of hydrazine a day through a
// thruster.
//
// So the comparison cannot show the relativistic terms at work: they move Ulysses by 13 m
// in a month, the unmodelled push by 125 km. It establishes that a body without mass
// follows the field of the others as a real one did, to what the forces left out allow,
// and the tests beside it that such a body is treated as one of very little mass would be
// and changes nothing for the others.
//
// The limits below are what was found with a fifth more. JPL's trajectory for Ulysses after
// 2009-Jun-29 (when contact ended) is a prediction, so the state it gives for 2010 is not
// compared with.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string_view>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;

using stf::Vec3;
namespace epochs = stf::epochs;

namespace {

constexpr double km = 1000.0;
constexpr double hour = 3600.0;
constexpr double au = stf::constants::au;

constexpr std::array<std::string_view, 12> with_ulysses = {
    "sun", "mercury", "venus", "earth", "moon", "mars", "jupiter", "saturn", "uranus", "neptune", "pluto", "ulysses"};
constexpr std::size_t sun = 0;
constexpr std::size_t ulysses = 11;

enum class Model { relativity, newton };

// The scenario propagated to the Julian date `to_jd` in steps close to six hours (the step
// of the validation of the planets: test_jpl_validation.cpp).
stf::Scenario propagated(stf::Scenario scenario, double to_jd, Model model = Model::relativity,
                         double wanted_step = 6.0 * hour) {
    stf::PostNewtonianGravity relativity{{}, stf::constants::c, &stf::kernels::reference()};
    stf::NewtonianGravity newton{&stf::kernels::reference()};
    stf::ForceModel& force = model == Model::relativity ? static_cast<stf::ForceModel&>(relativity) : newton;
    stf::GaussLegendre integrator(4);
    const double duration = (to_jd - scenario.epoch_jd_tdb) * stf::constants::day;
    const long steps = std::lround(std::ceil(duration / wanted_step));
    const double dt = duration / static_cast<double>(steps);
    for (long i = 1; i <= steps; ++i) {
        if (!integrator.step(force, scenario.gm, scenario.state, dt).converged) {
            FAIL("the integrator did not converge at step " << i);
        }
    }
    scenario.epoch_jd_tdb = to_jd;
    return scenario;
}

stf::Scenario at_j2000(std::span<const std::string_view> bodies = with_ulysses) {
    return *stf::make_scenario(bodies, epochs::j2000, stf::Origin::solar_system_barycenter);
}

const stf::EphemerisRecord& jpl(const stf::Scenario& scenario, std::size_t body) {
    const stf::EphemerisRecord* record = stf::reference_ephemeris(scenario.bodies[body].key)->at(scenario.epoch_jd_tdb);
    REQUIRE(record != nullptr);
    return *record;
}

} // namespace

TEST_CASE("Ulysses follows the path it flew as closely as gravity alone allows", "[integration][jpl][ulysses]") {
    const stf::Scenario start = at_j2000();
    REQUIRE(start.bodies[ulysses].key == "ulysses");
    REQUIRE(start.gm[ulysses] == 0.0);
    const Vec3 from = jpl(start, ulysses).position;
    CHECK(start.state.position[ulysses] == from); // started where JPL has it
    CHECK(start.state.velocity[ulysses] == jpl(start, ulysses).velocity);

    SECTION("after 30 days: within 150 km, 5 parts in a million of the way") {
        const stf::Scenario end = propagated(start, epochs::j2000_plus_30_days);
        const Vec3 off = end.state.position[ulysses] - jpl(end, ulysses).position;
        const double moved = (jpl(end, ulysses).position - from).norm();
        CAPTURE(off.norm() / km, moved / au);
        CHECK(moved > 0.2 * au);
        CHECK(off.norm() < 150.0 * km);
        CHECK(off.norm() < 5.0e-6 * moved);
        CHECK((end.state.velocity[ulysses] - jpl(end, ulysses).velocity).norm() < 0.12); // of 12 km/s
        // Nearly all of it along the line from the Sun, the real craft the nearer: what a
        // push towards the Sun does, and an error of this project's in where the planets
        // are or how they pull would not.
        const Vec3 from_sun = (jpl(end, ulysses).position - jpl(end, sun).position).normalized();
        CHECK(off.dot(from_sun) > 0.95 * off.norm());

        // None of it is the integrator's: with half the step the craft ends where it did.
        const stf::Scenario finer = propagated(start, epochs::j2000_plus_30_days, Model::relativity, 3.0 * hour);
        CHECK((finer.state.position[ulysses] - end.state.position[ulysses]).norm() < 1.0e-3);

        // And the relativistic terms act on a body without mass as on any other: here they
        // move it by metres, which this comparison cannot tell from nothing.
        const stf::Scenario newton = propagated(start, epochs::j2000_plus_30_days, Model::newton);
        const double relativity_moves_it = (newton.state.position[ulysses] - end.state.position[ulysses]).norm();
        CAPTURE(relativity_moves_it);
        CHECK(relativity_moves_it > 5.0);
        CHECK(relativity_moves_it < 50.0);
        CHECK((newton.state.position[ulysses] - jpl(newton, ulysses).position).norm() < 150.0 * km);
    }

    SECTION("after a year: within 25 000 km, 5 parts in a hundred thousand of the way") {
        const stf::Scenario end = propagated(start, epochs::j2000_plus_1_year);
        const Vec3 off = end.state.position[ulysses] - jpl(end, ulysses).position;
        const double moved = (jpl(end, ulysses).position - from).norm();
        CAPTURE(off.norm() / km, moved / au);
        CHECK(moved > 3.5 * au);
        CHECK(off.norm() < 25'000.0 * km);
        CHECK(off.norm() < 5.0e-5 * moved);
        CHECK((end.state.velocity[ulysses] - jpl(end, ulysses).velocity).norm() < 2.5); // of 25 km/s
        // Relativity's part in that: kilometres.
        const stf::Scenario newton = propagated(start, epochs::j2000_plus_1_year, Model::newton);
        const double relativity_moves_it = (newton.state.position[ulysses] - end.state.position[ulysses]).norm();
        CAPTURE(relativity_moves_it);
        CHECK(relativity_moves_it > 1.0 * km);
        CHECK(relativity_moves_it < 20.0 * km);
        // By then it is 2 au from the Sun and almost under its south pole.
        const Vec3 from_sun = end.state.position[ulysses] - end.state.position[sun];
        CHECK(from_sun.norm() > 2.0 * au);
        CHECK(from_sun.norm() < 2.1 * au);
        CHECK(from_sun.z() < -0.97 * from_sun.norm());
    }
}

TEST_CASE("a spacecraft changes nothing for the planets", "[integration][ulysses]") {
    const Model model = GENERATE(Model::relativity, Model::newton);
    CAPTURE(model == Model::relativity);
    const stf::Scenario with = propagated(at_j2000(), epochs::j2000_plus_30_days, model);
    const stf::Scenario without =
        propagated(at_j2000(std::span(with_ulysses).first(ulysses)), epochs::j2000_plus_30_days, model);
    REQUIRE(with.state.size() == without.state.size() + 1);
    // Not nearly the same: the same numbers. Its mass is nothing, and nothing is what it
    // adds to every sum the others' motion is worked out from.
    for (std::size_t i = 0; i < without.state.size(); ++i) {
        CAPTURE(without.bodies[i].name);
        CHECK(with.state.position[i] == without.state.position[i]);
        CHECK(with.state.velocity[i] == without.state.velocity[i]);
    }
    // The craft itself has gone its way meanwhile.
    CHECK((with.state.position[ulysses] - at_j2000().state.position[ulysses]).norm() > 0.2 * au);
}

TEST_CASE("a body without mass moves as one of very little mass does", "[integration][ulysses]") {
    const Model model = GENERATE(Model::relativity, Model::newton);
    CAPTURE(model == Model::relativity);
    const stf::Scenario massless = propagated(at_j2000(), epochs::j2000_plus_30_days, model);
    // The 370 kg it had at launch, as G times the mass [m^3/s^2].
    stf::Scenario real = at_j2000();
    real.gm[ulysses] = 370.0 * stf::constants::G;
    real.bodies[ulysses].gm = real.gm[ulysses];
    REQUIRE(real.gm[ulysses] > 0.0);
    REQUIRE(real.gm[ulysses] < 1.0e-7);
    const stf::Scenario massive = propagated(std::move(real), epochs::j2000_plus_30_days, model);
    // To the rounding of positions of 6e11 m, carried through 120 steps.
    CHECK((massive.state.position[ulysses] - massless.state.position[ulysses]).norm() < 0.01);
    CHECK((massive.state.velocity[ulysses] - massless.state.velocity[ulysses]).norm() < 1.0e-8);
    for (std::size_t i = 0; i < ulysses; ++i) {
        CAPTURE(massless.bodies[i].name);
        CHECK((massive.state.position[i] - massless.state.position[i]).norm() < 0.01);
    }
}
