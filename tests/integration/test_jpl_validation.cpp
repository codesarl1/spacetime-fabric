// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Validation against the Jet Propulsion Laboratory's ephemeris.
//
// The solar system is started from JPL's positions and velocities at J2000.0, propagated with
// this project's equations of motion and integrator, and compared with where JPL says the
// bodies are 30 days, one year and ten years later (data/horizons/, ephemeris DE441).
//
// JPL fits the same relativistic point-mass equations to observations, and adds more. Runs are
// made three ways: with relativity's point masses, with Newton's, and with relativity's and the
// shapes of the Earth and the Sun (the effect "figures"). What the JPL model has beyond those,
// and its size here:
//
//   - The shapes, in the runs of point masses. The Earth's oblateness (J2) turns the Moon's
//     orbit by about 1e-7 radians a day: 1 to 2 km in the Moon's position after a month,
//     20 km after a year. The Sun's oblateness: about 6 m for Mercury after a month.
//   - 343 asteroids and the Kuiper belt, in every run. Ceres alone makes the Sun circle a point
//     0.2 km from its centre every 4.6 years; without the asteroids the whole inner system
//     drifts instead. Expected: about 0.2 km after a year and 3 km after ten, the same for
//     every body.
//   - The Moon's own shape and the tides the Moon raises on the Earth, in every run. The tides
//     slow the Moon's orbit (it moves 3.8 cm a year further out): some hundreds of metres in
//     the Moon's position after ten years. The Moon's shape does a hundredth of what the
//     Earth's does to the Moon's orbit.
//
// What the comparison does establish is that the relativistic terms are right: leaving them
// out makes the inner planets miss by hundreds of times more. And that the shapes are: with
// them the Moon ends up some thirty to sixty times closer to where JPL has it.
//
// Tests tagged [long] cover ten years and more; they run in optimised builds only.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;

using Catch::Matchers::WithinAbs;
using stf::Vec3;
namespace epochs = stf::epochs;

namespace {

constexpr double km = 1000.0;
constexpr double hour = 3600.0;
constexpr double inverse_c2 = 1.0 / stf::constants::c2;

// Order matters: the indices below refer to it.
constexpr std::array<std::string_view, 11> solar_system = {"sun",     "mercury", "venus",  "earth",   "moon", "mars",
                                                           "jupiter", "saturn",  "uranus", "neptune", "pluto"};
constexpr std::size_t sun = 0;
constexpr std::size_t mercury = 1;
constexpr std::size_t venus = 2;
constexpr std::size_t earth = 3;
constexpr std::size_t moon = 4;
constexpr std::size_t mars = 5;

// Six hours: 109 steps per orbit of the Moon. A test below shows that the results do not change
// even when the step is doubled.
constexpr double validation_step = 6.0 * hour;

// Relativity's point masses, Newton's, or relativity's with the shapes of the bodies.
enum class Model { relativity, newton, shapes };

// Those this build can run: the shapes only where the effect "figures" is compiled in.
#if STF_HAVE_EFFECT_FIGURES
constexpr std::array models = {Model::relativity, Model::newton, Model::shapes};
#else
constexpr std::array models = {Model::relativity, Model::newton};
#endif

// The force model and the matching definition of the conserved quantities.
struct Physics {
    stf::PostNewtonianGravity relativity{{}, stf::constants::c, &stf::kernels::reference()};
    stf::NewtonianGravity newton{&stf::kernels::reference()};
    std::unique_ptr<stf::Perturbation> figures;
    stf::PerturbedGravity with_figures{relativity};
    Model model;

    Physics(Model which, const stf::Scenario& scenario) : model(which) {
        if (which == Model::shapes) {
            std::vector<stf::Figure> shapes;
            for (const stf::BodyInfo& body : scenario.bodies) {
                shapes.push_back(body.figure);
            }
            figures = stf::make_perturbation(stf::Effect::figures,
                                             {.figures = shapes, .epoch_jd_tdb = scenario.epoch_jd_tdb});
            REQUIRE(figures != nullptr);
            with_figures.set_perturbations({figures.get()});
        }
    }
    stf::ForceModel& force() {
        switch (model) {
        case Model::newton:
            return newton;
        case Model::shapes:
            return with_figures;
        case Model::relativity:
            break;
        }
        return relativity;
    }
    [[nodiscard]] stf::Invariants invariants(const stf::Scenario& scenario, double time) const {
        stf::Invariants result =
            stf::invariants(scenario.gm, scenario.state, {}, model == Model::newton ? 0.0 : inverse_c2);
        if (figures) {
            result.energy += figures->energy(scenario.gm, scenario.state, time);
        }
        return result;
    }
};

// What was observed while propagating a scenario.
struct Record {
    stf::Scenario end;                    // the scenario at the final epoch
    double mean_earth_clock_offset = 0.0; // time average of 1 - d(tau)/dt at the geocentre
    double energy_drift = 0.0;            // largest change, relative to the initial energy
    double momentum_drift = 0.0;          // largest change, relative to the sum of |momenta|
    double angular_momentum_drift = 0.0;  // largest change, relative
    double barycenter_drift = 0.0;        // largest departure from uniform motion [m]
};

// Propagates `scenario` to the Julian date `to_jd` in steps close to `wanted_step`.
// `earth_index` may be npos when the Earth's clock is of no interest.
Record propagate(stf::Scenario scenario, double to_jd, Model model, double wanted_step,
                 std::size_t earth_index = std::string_view::npos, long check_every = 1) {
    Physics physics(model, scenario);
    stf::GaussLegendre integrator(4);

    const double duration = (to_jd - scenario.epoch_jd_tdb) * stf::constants::day;
    const long steps = std::lround(std::ceil(duration / wanted_step));
    const double dt = duration / static_cast<double>(steps);

    const stf::Invariants initial = physics.invariants(scenario, 0.0);
    double momentum_scale = 0.0;
    for (std::size_t i = 0; i < scenario.gm.size(); ++i) {
        momentum_scale += scenario.gm[i] * scenario.state.velocity[i].norm();
    }

    Record record;
    std::vector<double> clock_offsets(scenario.gm.size());
    stf::CompensatedSum clock_sum;
    const bool track_clock = earth_index != std::string_view::npos;
    const auto earth_clock = [&] {
        stf::clock_rate_offsets(scenario.gm, scenario.state, clock_offsets);
        return clock_offsets[earth_index];
    };
    double previous_clock = track_clock ? earth_clock() : 0.0;

    for (long i = 1; i <= steps; ++i) {
        const stf::StepResult result =
            integrator.step(physics.force(), scenario.gm, scenario.state, dt, dt * static_cast<double>(i - 1));
        if (!result.converged) {
            FAIL("the integrator did not converge at step " << i);
        }
        if (track_clock) {
            const double clock = earth_clock();
            clock_sum.add(0.5 * (previous_clock + clock)); // trapezoidal rule
            previous_clock = clock;
        }
        if (i % check_every == 0 || i == steps) {
            const stf::Invariants now = physics.invariants(scenario, dt * static_cast<double>(i));
            const Vec3 expected_barycenter =
                initial.barycenter() + initial.barycenter_velocity() * (dt * static_cast<double>(i));
            record.energy_drift =
                std::max(record.energy_drift, std::abs(now.energy - initial.energy) / std::abs(initial.energy));
            record.momentum_drift =
                std::max(record.momentum_drift, (now.momentum - initial.momentum).norm() / momentum_scale);
            record.angular_momentum_drift =
                std::max(record.angular_momentum_drift,
                         (now.angular_momentum - initial.angular_momentum).norm() / initial.angular_momentum.norm());
            record.barycenter_drift =
                std::max(record.barycenter_drift, (now.barycenter() - expected_barycenter).norm());
        }
    }

    record.mean_earth_clock_offset = clock_sum.value() / static_cast<double>(steps);
    scenario.epoch_jd_tdb = to_jd;
    record.end = std::move(scenario);
    return record;
}

stf::Scenario solar_system_at_j2000() {
    return *stf::make_scenario(solar_system, epochs::j2000, stf::Origin::solar_system_barycenter);
}

// The solar system propagated from J2000.0 for 30 days and on to one year. Several tests look
// at the same run, so it is computed once per model.
struct YearRun {
    Record month;
    Record year;
};

const YearRun& year_run(Model model) {
    static const std::array<YearRun, 3> runs = [] {
        std::array<YearRun, 3> result;
        for (const Model which : models) {
            YearRun& run = result[static_cast<std::size_t>(which)];
            run.month = propagate(solar_system_at_j2000(), epochs::j2000_plus_30_days, which, validation_step, earth);
            run.year = propagate(solar_system_at_j2000(), epochs::j2000_plus_1_year, which, validation_step, earth);
        }
        return result;
    }();
    return runs[static_cast<std::size_t>(model)];
}

// The same for ten years.
const Record& decade_run(Model model) {
    static const std::array<Record, 3> runs = [] {
        std::array<Record, 3> result;
        for (const Model which : models) {
            result[static_cast<std::size_t>(which)] =
                propagate(solar_system_at_j2000(), epochs::j2000_plus_10_years, which, validation_step, earth);
        }
        return result;
    }();
    return runs[static_cast<std::size_t>(model)];
}

const stf::EphemerisRecord& jpl(const stf::Scenario& scenario, std::size_t body) {
    const stf::EphemerisRecord* record = stf::reference_ephemeris(scenario.bodies[body].key)->at(scenario.epoch_jd_tdb);
    REQUIRE(record != nullptr);
    return *record;
}

// Distance [m] between where the simulation and JPL put a body.
double position_error(const stf::Scenario& scenario, std::size_t body) {
    return (scenario.state.position[body] - jpl(scenario, body).position).norm();
}

#if STF_HAVE_EFFECT_FIGURES
// The same for a body's position relative to the Sun: its orbit, without the Sun's own
// wandering about the barycentre.
double heliocentric_error(const stf::Scenario& scenario, std::size_t body) {
    const Vec3 simulated = scenario.state.position[body] - scenario.state.position[sun];
    return (simulated - (jpl(scenario, body).position - jpl(scenario, sun).position)).norm();
}
#endif

// The same for the Earth-Moon barycentre, which is what orbits the Sun smoothly.
double earth_moon_barycenter_error(const stf::Scenario& scenario) {
    const double ge = scenario.gm[earth];
    const double gm = scenario.gm[moon];
    const Vec3 simulated = (ge * scenario.state.position[earth] + gm * scenario.state.position[moon]) / (ge + gm);
    const Vec3 reference = (ge * jpl(scenario, earth).position + gm * jpl(scenario, moon).position) / (ge + gm);
    return (simulated - reference).norm();
}

// A table of the differences from JPL, shown when a test fails or is run with --success.
std::string error_table(const stf::Scenario& relativity, const stf::Scenario& newton) {
    std::string table = std::format("\ndifference from JPL after {} days [km]\n{:22} {:>14} {:>14}\n",
                                    relativity.epoch_jd_tdb - epochs::j2000, "", "relativity", "Newton");
    for (std::size_t i = 0; i < relativity.bodies.size(); ++i) {
        table += std::format("{:22} {:14.6f} {:14.6f}\n", relativity.bodies[i].name, position_error(relativity, i) / km,
                             position_error(newton, i) / km);
    }
    table += std::format("{:22} {:14.6f} {:14.6f}\n", "Earth-Moon barycentre",
                         earth_moon_barycenter_error(relativity) / km, earth_moon_barycenter_error(newton) / km);
    return table;
}

// Limits [m] on the difference from JPL; see the top of the file for where they come from.
struct Limits {
    double moon;
    double earth; // the Earth mirrors the Moon's error, 81 times smaller
    double everything_else;
};

void check_against_jpl(const stf::Scenario& scenario, Limits limits) {
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        CAPTURE(scenario.bodies[i].name);
        const double limit = i == moon ? limits.moon : i == earth ? limits.earth : limits.everything_else;
        CHECK(position_error(scenario, i) < limit);
    }
    CHECK(earth_moon_barycenter_error(scenario) < limits.everything_else);
}

// How many times further from JPL the Newtonian run ends than the relativistic one.
double newtonian_handicap(const stf::Scenario& relativity, const stf::Scenario& newton, std::size_t body) {
    return position_error(newton, body) / position_error(relativity, body);
}

} // namespace

// One test case with sections, so that the two one-year propagations are computed once.
TEST_CASE("the solar system propagated for a year agrees with JPL's ephemeris", "[integration][jpl][relativity]") {
    const YearRun& relativity = year_run(Model::relativity);
    const YearRun& newton = year_run(Model::newton);
    INFO(error_table(relativity.month.end, newton.month.end));
    INFO(error_table(relativity.year.end, newton.year.end));

    SECTION("after 30 days the planets are within metres") {
        check_against_jpl(relativity.month.end, {.moon = 5.0 * km, .earth = 100.0, .everything_else = 20.0});
    }

    SECTION("after a year the planets are within a kilometre") {
        check_against_jpl(relativity.year.end, {.moon = 60.0 * km, .earth = 1.5 * km, .everything_else = 1.0 * km});
    }

    SECTION("general relativity matches JPL far better than Newtonian gravity") {
        for (const std::size_t body : {mercury, venus, mars}) {
            CAPTURE(solar_system[body]);
            CHECK(newtonian_handicap(relativity.month.end, newton.month.end, body) > 50.0);
            CHECK(newtonian_handicap(relativity.year.end, newton.year.end, body) > 50.0);
        }
        CHECK(earth_moon_barycenter_error(newton.month.end) > 50.0 * earth_moon_barycenter_error(relativity.month.end));
        CHECK(earth_moon_barycenter_error(newton.year.end) > 50.0 * earth_moon_barycenter_error(relativity.year.end));

        // The size of what Newton misses: Mercury is out by 9 km after a month, 58 km after a year.
        CHECK(position_error(newton.month.end, mercury) > 5.0 * km);
        CHECK(position_error(newton.year.end, mercury) > 30.0 * km);
        CHECK(earth_moon_barycenter_error(newton.year.end) > 30.0 * km);
    }

#if STF_HAVE_EFFECT_FIGURES
    SECTION("with the shapes of the Earth and the Sun the Moon is fifty times closer") {
        const YearRun& shapes = year_run(Model::shapes);
        INFO(error_table(shapes.month.end, relativity.month.end));
        INFO(error_table(shapes.year.end, relativity.year.end));
        // Measured: the Moon 0.04 km after a month and 0.4 km after a year, against 1.8 and
        // 23 km without the shapes.
        check_against_jpl(shapes.month.end, {.moon = 0.2 * km, .earth = 20.0, .everything_else = 20.0});
        check_against_jpl(shapes.year.end, {.moon = 1.5 * km, .earth = 0.5 * km, .everything_else = 1.0 * km});
        CHECK(position_error(relativity.month.end, moon) > 20.0 * position_error(shapes.month.end, moon));
        CHECK(position_error(relativity.year.end, moon) > 20.0 * position_error(shapes.year.end, moon));

        // What is conserved. The bodies' axes are prescribed: the shapes turn the orbits,
        // and the angular momentum that the Earth's spin would take up is missing.
        const Record& run = shapes.year;
        INFO("energy " << run.energy_drift << ", momentum " << run.momentum_drift << ", angular momentum "
                       << run.angular_momentum_drift << ", barycentre " << run.barycenter_drift << " m");
        CHECK(run.energy_drift < 1e-13);
        CHECK(run.momentum_drift < 1e-13);
        CHECK(run.barycenter_drift < 1e-3); // metres
    }
#endif

    SECTION("the result does not depend on the step size") {
        // If the numerical error mattered, changing the step would change the answer. Doubling
        // the step multiplies the error of the order-8 integrator by 256.
        const Record coarse =
            propagate(solar_system_at_j2000(), epochs::j2000_plus_1_year, Model::relativity, 2.0 * validation_step);
        for (std::size_t i = 0; i < coarse.end.bodies.size(); ++i) {
            CAPTURE(coarse.end.bodies[i].name);
            // Centimetres after a year, on orbits up to 6e12 m across.
            CHECK((coarse.end.state.position[i] - relativity.year.end.state.position[i]).norm() < 0.05);
        }
    }

    SECTION("energy, momentum and the motion of the barycentre are conserved") {
        const Record& run = relativity.year;
        INFO("energy " << run.energy_drift << ", momentum " << run.momentum_drift << ", angular momentum "
                       << run.angular_momentum_drift << ", barycentre " << run.barycenter_drift << " m");
        CHECK(run.energy_drift < 1e-13);
        CHECK(run.momentum_drift < 1e-13);
        CHECK(run.angular_momentum_drift < 1e-13);
        CHECK(run.barycenter_drift < 1e-3); // metres
    }

    // IAU 2000 Resolution B1.5 defines L_C = 1.48082686741e-8 as the mean rate at which a clock
    // at the centre of the Earth falls behind barycentric time. Nothing in the simulation knows
    // this number: it comes out of the Earth's motion and the bodies' potentials.
    SECTION("the Earth's clock falls behind at the rate the IAU gives") {
        const double mean = relativity.year.mean_earth_clock_offset;
        INFO(std::format("mean over one year {:.9e}, IAU L_C {:.9e}, relative difference {:+.2e}", mean,
                         stf::constants::L_C, mean / stf::constants::L_C - 1.0));

        // One year is a short average: Venus and Jupiter shift the Earth's distance from the
        // Sun by 1e-5 of its size with periods of 1.6 and 1.1 years, and Jupiter was near
        // perihelion in 2000. Over ten years the agreement is ten times closer (tested below).
        CHECK(std::abs(mean / stf::constants::L_C - 1.0) < 5e-5);
        // 0.467 seconds a year.
        CHECK_THAT(mean * stf::constants::julian_year, WithinAbs(0.4673, 0.0001));
    }
}

// A Moon without a Sun is nearly a Kepler orbit, and returns to where it started.
TEST_CASE("the Moon of the isolated Earth-Moon scenario closes its orbit", "[integration]") {
    const stf::Scenario start = *stf::make_scenario("earth-moon");
    const Vec3 separation = start.state.position[1] - start.state.position[0];
    const stf::RelativeState relative = {.position = separation,
                                         .velocity = start.state.velocity[1] - start.state.velocity[0]};
    const double mu = start.gm[0] + start.gm[1];
    const double period = stf::orbital_period(mu, stf::elements_from_state(mu, relative).semi_major_axis);
    CHECK_THAT(period / stf::constants::day, WithinAbs(27.3, 0.8));

    const Record run =
        propagate(start, start.epoch_jd_tdb + period / stf::constants::day, Model::relativity, start.suggested_step);
    const Vec3 final_separation = run.end.state.position[1] - run.end.state.position[0];
    INFO("after one orbit the Moon is " << (final_separation - separation).norm() << " m from where it started");
    // Relativity turns the orbit by 2e-10 radians per revolution: under a tenth of a metre.
    CHECK((final_separation - separation).norm() < 0.5);
    CHECK(run.energy_drift < 1e-13);
    CHECK(run.barycenter_drift < 1e-6);
}

// ---------------------------------------------------------------------------------------------
// Ten years and more: optimised builds only.
// ---------------------------------------------------------------------------------------------

TEST_CASE("after ten years the planets are within kilometres of JPL's ephemeris", "[integration][jpl][long]") {
    const stf::Scenario& relativity = decade_run(Model::relativity).end;
    const stf::Scenario& newton = decade_run(Model::newton).end;
    INFO(error_table(relativity, newton));

    check_against_jpl(relativity, {.moon = 600.0 * km, .earth = 20.0 * km, .everything_else = 20.0 * km});

    for (const std::size_t body : {mercury, venus, mars}) {
        CAPTURE(solar_system[body]);
        CHECK(newtonian_handicap(relativity, newton, body) > 30.0);
    }
    CHECK(earth_moon_barycenter_error(newton) > 30.0 * earth_moon_barycenter_error(relativity));
    CHECK(position_error(newton, mercury) > 1000.0 * km);
}

#if STF_HAVE_EFFECT_FIGURES
TEST_CASE("after ten years with the shapes of the Earth and the Sun the Moon is within kilometres of JPL's",
          "[integration][jpl][long]") {
    const stf::Scenario& shapes = decade_run(Model::shapes).end;
    const stf::Scenario& relativity = decade_run(Model::relativity).end;
    INFO(error_table(shapes, relativity));

    // Measured: the Moon 7 km from where JPL has it, against 195 km without the shapes.
    check_against_jpl(shapes, {.moon = 20.0 * km, .earth = 20.0 * km, .everything_else = 20.0 * km});
    CHECK(position_error(relativity, moon) > 15.0 * position_error(shapes, moon));

    // The Sun's flattening turns Mercury's orbit: relative to the Sun, Mercury ends 0.2 km
    // from JPL's with it and 0.9 km without.
    INFO("Mercury from the Sun: " << heliocentric_error(shapes, mercury) / km << " km with the shapes, "
                                  << heliocentric_error(relativity, mercury) / km << " km without");
    CHECK(heliocentric_error(relativity, mercury) > 3.0 * heliocentric_error(shapes, mercury));
}
#endif

TEST_CASE("over ten years the Earth's clock rate agrees with the IAU value to a few parts in a million",
          "[integration][clocks][relativity][long]") {
    const double mean = decade_run(Model::relativity).mean_earth_clock_offset;
    INFO(std::format("mean over ten years {:.9e}, IAU L_C {:.9e}, relative difference {:+.2e}", mean,
                     stf::constants::L_C, mean / stf::constants::L_C - 1.0));
    // What remains is Jupiter's and Saturn's potential at the Earth, which varies over their
    // 12- and 29-year orbits; the IAU value is an average over centuries.
    CHECK(std::abs(mean / stf::constants::L_C - 1.0) < 3e-6);
}

// The planets turn Mercury's perihelion by 532 arcseconds a century, relativity by another 43.
// Running the same solar system with and without relativity isolates the 43.
TEST_CASE("relativity turns Mercury's perihelion by 43 arcseconds a century in the full solar system",
          "[integration][relativity][long]") {
    const stf::Scenario& relativity = decade_run(Model::relativity).end;
    const stf::Scenario& newton = decade_run(Model::newton).end;

    const double mu = relativity.gm[sun] + relativity.gm[mercury];
    const auto heliocentric = [](const stf::Scenario& scenario) {
        return stf::RelativeState{.position = scenario.state.position[mercury] - scenario.state.position[sun],
                                  .velocity = scenario.state.velocity[mercury] - scenario.state.velocity[sun]};
    };
    const Vec3 e_relativity = stf::eccentricity_vector(mu, heliocentric(relativity));
    const Vec3 e_newton = stf::eccentricity_vector(mu, heliocentric(newton));
    const stf::RelativeState state = heliocentric(newton);
    const Vec3 orbit_normal = state.position.cross(state.velocity).normalized();
    const double lead = std::atan2(e_newton.cross(e_relativity).dot(orbit_normal), e_newton.dot(e_relativity));
    const double arcsec_per_century = lead * (180.0 / std::numbers::pi) * 3600.0 * 10.0;

    const stf::OrbitalElements orbit = stf::elements_from_state(mu, heliocentric(solar_system_at_j2000()));
    const double orbits_per_century = stf::constants::julian_century / stf::orbital_period(mu, orbit.semi_major_axis);
    const double predicted = stf::periapsis_advance_per_orbit(mu, orbit.semi_major_axis, orbit.eccentricity) *
                             orbits_per_century * (180.0 / std::numbers::pi) * 3600.0;
    INFO("measured " << arcsec_per_century << " arcsec/century, formula " << predicted);

    // The osculating perihelion wobbles by a few thousandths of an arcsecond within each
    // orbit, which over ten years is 0.05 arcseconds a century.
    CHECK_THAT(arcsec_per_century, WithinAbs(predicted, 0.1));
    CHECK_THAT(arcsec_per_century, WithinAbs(42.98, 0.1));
}

TEST_CASE("Sun, Earth and Moon keep their energy and barycentre for ten thousand lunar orbits",
          "[integration][conservation][long]") {
    const stf::Scenario start = *stf::make_scenario("sun-earth-moon");
    const double sidereal_month = 27.321661; // days
    const Record run = propagate(start, start.epoch_jd_tdb + 10'000.0 * sidereal_month, Model::relativity,
                                 validation_step, std::string_view::npos, 100);
    INFO("energy " << run.energy_drift << ", momentum " << run.momentum_drift << ", angular momentum "
                   << run.angular_momentum_drift << ", barycentre " << run.barycenter_drift << " m");

    // 748 years, 1.1 million steps.
    CHECK(run.energy_drift < 1e-12);
    CHECK(run.momentum_drift < 1e-12);
    CHECK(run.angular_momentum_drift < 1e-12);
    CHECK(run.barycenter_drift < 1.0); // metres, on an orbit 3e11 m across
}
