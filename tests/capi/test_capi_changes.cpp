// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: changes to the system, bodies put in and taken out, bodies that
// meet, and the system written as text.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "capi_support.hpp"
#include "stf/stf.h"

import stf.engine;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using namespace stf::testing::capi;

TEST_CASE("the system can be changed through the C interface, and goes on from there", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    REQUIRE(stf_set_model(simulation.get(), STF_NEWTON) == 1);
    REQUIRE(stf_set_ppn(simulation.get(), 1.25, 0.75) == 1);
    REQUIRE(stf_set_step_size(simulation.get(), 900.0) == 1);
    REQUIRE(stf_step(simulation.get(), 8, 1) == 8);
    const double date = stf_julian_date(simulation.get());
    const Flat before = state_of(simulation.get());

    // The Moon somewhere else, moving otherwise: what the engine does from there.
    const Vec3 place = at(before.position, 1) + Vec3(1.0e7, -2.0e7, 3.0e6);
    const Vec3 motion = at(before.velocity, 1) * 1.1;
    REQUIRE(stf_set_body_state(simulation.get(), 1, place.data(), motion.data()) == 1);
    CHECK(error().empty());
    Flat now = state_of(simulation.get());
    CHECK(at(now.position, 1) == place);
    CHECK(at(now.velocity, 1) == motion);
    CHECK(at(now.position, 0) == at(before.position, 0)); // the Earth as it was
    CHECK(at(now.velocity, 0) == at(before.velocity, 0));
    // Time and the count of steps go on; the law and the step are kept.
    CHECK(stf_time(simulation.get()) == 8.0 * 900.0);
    CHECK(stf_julian_date(simulation.get()) == date);
    CHECK(stf_steps_taken(simulation.get()) == 8);
    CHECK(stf_model(simulation.get()) == STF_NEWTON);
    CHECK(stf_step_size(simulation.get()) == 900.0);
    double beta = 0.0;
    double gamma = 0.0;
    stf_ppn(simulation.get(), &beta, &gamma);
    CHECK(beta == 1.25);
    CHECK(gamma == 0.75);

    // From the date of the change: the Earth's axis, which turns the Moon, is that of the date.
    stf::Scenario changed = *stf::make_scenario("earth-moon");
    changed.epoch_jd_tdb = date;
    changed.state.position.set(0, at(before.position, 0));
    changed.state.velocity.set(0, at(before.velocity, 0));
    changed.state.position.set(1, place);
    changed.state.velocity.set(1, motion);
    stf::Simulation engine(changed, {.model = stf::GravityModel::newtonian, .step = 900.0});
    REQUIRE(stf_step(simulation.get(), 6, 1) == 6);
    for (int i = 0; i < 6; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));
    CHECK(stf_time(simulation.get()) == 14.0 * 900.0);
    CHECK(stf_steps_taken(simulation.get()) == 14);
    // Between the last two steps, by the time counted from the scenario's start: for the
    // engine, which started at the change, that is 8 steps less.
    Flat between{std::vector<double>(6), std::vector<double>(6)};
    REQUIRE(stf_state_between_steps(simulation.get(), 13.75 * 900.0, between.position.data(), between.velocity.data(),
                                    2) == 1);
    stf::State interpolated(2);
    engine.interpolate(5.75 * 900.0, interpolated);
    CHECK(same(between, interpolated));
    CHECK(stf_state_between_steps(simulation.get(), 5.75 * 900.0, between.position.data(), between.velocity.data(),
                                  2) == 0);
    // What is conserved is counted from the change.
    stf_conserved conserved{};
    REQUIRE(stf_conserved_now(simulation.get(), &conserved) == 1);
    CHECK(std::abs(conserved.energy_error) < 1e-12);
    // And the start is the change.
    stf_reset(simulation.get());
    now = state_of(simulation.get());
    CHECK(at(now.position, 1) == place);
    CHECK(stf_time(simulation.get()) == 8.0 * 900.0);

    // One of the two alone.
    const Vec3 elsewhere = place + Vec3(5.0e6, 0.0, 0.0);
    REQUIRE(stf_set_body_state(simulation.get(), 1, elsewhere.data(), nullptr) == 1);
    now = state_of(simulation.get());
    CHECK(at(now.position, 1) == elsewhere);
    CHECK(at(now.velocity, 1) == motion);
    REQUIRE(stf_set_body_state(simulation.get(), 1, nullptr, Vec3(0.0, 0.0, 0.0).data()) == 1);
    now = state_of(simulation.get());
    CHECK(at(now.position, 1) == elsewhere);
    CHECK(at(now.velocity, 1) == Vec3::Zero());

    // A mass.
    const double heavier = 2.0 * stf_body_gm(simulation.get(), 1);
    REQUIRE(stf_set_body_gm(simulation.get(), 1, heavier) == 1);
    CHECK(stf_body_gm(simulation.get(), 1) == heavier);
    REQUIRE(stf_set_body_gm(simulation.get(), 1, 0.0) == 1); // a test particle
    CHECK(stf_body_gm(simulation.get(), 1) == 0.0);

    // What is refused leaves everything as it was.
    const Flat kept = state_of(simulation.get());
    CHECK(stf_set_body_state(simulation.get(), 2, place.data(), motion.data()) == 0);
    CHECK_THAT(error(), ContainsSubstring("there is no body 2"));
    CHECK(stf_set_body_state(simulation.get(), 1, Vec3(not_a_number, 0.0, 0.0).data(), nullptr) == 0);
    CHECK_THAT(error(), ContainsSubstring("three numbers"));
    CHECK(stf_set_body_state(simulation.get(), 1, nullptr, Vec3(0.0, not_a_number, 0.0).data()) == 0);
    CHECK(stf_set_body_gm(simulation.get(), 1, -1.0) == 0);
    CHECK_THAT(error(), ContainsSubstring("zero or more"));
    CHECK(stf_set_body_gm(simulation.get(), 1, not_a_number) == 0);
    CHECK(stf_set_body_gm(simulation.get(), 1, std::numeric_limits<double>::infinity()) == 0);
    CHECK_THAT(error(), ContainsSubstring("zero or more"));
    CHECK(stf_set_body_gm(simulation.get(), 5, 1.0) == 0);
    CHECK(state_of(simulation.get()).position == kept.position);
    CHECK(stf_body_gm(simulation.get(), 1) == 0.0);
    CHECK(stf_set_body_state(nullptr, 0, place.data(), motion.data()) == 0);
    CHECK(stf_set_body_gm(nullptr, 0, 1.0) == 0);
}

TEST_CASE("bodies can be put in and taken out through the C interface", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    REQUIRE(stf_step(simulation.get(), 4, 1) == 4);
    const Flat before = state_of(simulation.get());
    const double elapsed = stf_time(simulation.get());

    const Vec3 place = at(before.position, 0) + Vec3(0.0, 4.2e7, 0.0);
    const Vec3 motion = at(before.velocity, 0) + Vec3(-3.07e3, 0.0, 0.0);
    const stf_new_body relay = {.key = "relay",
                                .name = "Relay",
                                .gm = 0.0,
                                .radius = 3.0,
                                .kind = STF_BODY_SPACECRAFT,
                                .color = {0.9F, 0.8F, 0.1F}};
    REQUIRE(stf_add_body(simulation.get(), &relay, place.data(), motion.data()) == 2);
    CHECK(error().empty());
    REQUIRE(stf_body_count(simulation.get()) == 3);
    CHECK(std::string_view(stf_body_key(simulation.get(), 2)) == "relay");
    CHECK(std::string_view(stf_body_name(simulation.get(), 2)) == "Relay");
    CHECK(stf_body_kind_of(simulation.get(), 2) == STF_BODY_SPACECRAFT);
    CHECK(stf_body_radius(simulation.get(), 2) == 3.0);
    Flat now = state_of(simulation.get());
    CHECK(at(now.position, 2) == place);
    CHECK(at(now.velocity, 2) == motion);
    CHECK(at(now.position, 1) == at(before.position, 1)); // the others where they were
    CHECK(stf_time(simulation.get()) == elapsed);

    // A second of the same key gets another; a black hole without a radius, its horizon's;
    // one without a name, its key; one without a key, one.
    const stf_new_body twin = {
        .key = "relay", .name = nullptr, .gm = 1.0e20, .radius = 0.0, .kind = STF_BODY_BLACK_HOLE, .color = {}};
    const Vec3 far = place + Vec3(0.0, 0.0, 5.0e9);
    REQUIRE(stf_add_body(simulation.get(), &twin, far.data(), motion.data()) == 3);
    CHECK(std::string_view(stf_body_key(simulation.get(), 3)) != "relay");
    CHECK_THAT(std::string(stf_body_key(simulation.get(), 3)), ContainsSubstring("relay"));
    CHECK(std::string_view(stf_body_name(simulation.get(), 3)) == "relay");
    CHECK(stf_body_radius(simulation.get(), 3) == stf::horizon_radius(1.0e20));
    CHECK(stf_body_gm(simulation.get(), 3) == 1.0e20);
    CHECK(stf_body_kind_of(simulation.get(), 3) == STF_BODY_BLACK_HOLE);
    const stf_new_body nameless = {
        .key = nullptr, .name = nullptr, .gm = 0.0, .radius = 1.0, .kind = STF_BODY_ORDINARY, .color = {}};
    REQUIRE(stf_add_body(simulation.get(), &nameless, (far + Vec3(1.0e9, 0.0, 0.0)).eval().data(), motion.data()) == 4);
    CHECK(std::string_view(stf_body_key(simulation.get(), 4)) == "body");

    // Taken out again, from the middle: those after it move up.
    REQUIRE(stf_remove_body(simulation.get(), 3) == 1);
    REQUIRE(stf_body_count(simulation.get()) == 4);
    CHECK(std::string_view(stf_body_key(simulation.get(), 3)) == "body");
    REQUIRE(stf_remove_body(simulation.get(), 3) == 1);
    REQUIRE(stf_remove_body(simulation.get(), 1) == 1); // the Moon
    REQUIRE(stf_body_count(simulation.get()) == 2);
    CHECK(std::string_view(stf_body_key(simulation.get(), 1)) == "relay");
    now = state_of(simulation.get());
    CHECK(at(now.position, 1) == place);

    // It goes round the Earth: what the engine does with the two.
    stf::Scenario pair = *stf::make_scenario("earth-moon");
    stf::remove_body(pair, 1);
    pair.state.position.set(0, at(before.position, 0));
    pair.state.velocity.set(0, at(before.velocity, 0));
    stf::BodyInfo info;
    info.key = "relay";
    info.name = "Relay";
    info.radius = 3.0;
    info.kind = stf::BodyKind::spacecraft;
    stf::add_body(pair, info, {.position = place, .velocity = motion});
    pair.epoch_jd_tdb = stf_julian_date(simulation.get());
    stf::Simulation engine(pair, {.step = stf_step_size(simulation.get())});
    REQUIRE(stf_step(simulation.get(), 10, 1) == 10);
    for (int i = 0; i < 10; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));

    // What is refused.
    const std::size_t count = stf_body_count(simulation.get());
    stf_new_body bad = relay;
    bad.kind = 6;
    CHECK(stf_add_body(simulation.get(), &bad, place.data(), motion.data()) == -1);
    CHECK_THAT(error(), ContainsSubstring("no kind of body 6"));
    bad = relay;
    bad.gm = -1.0;
    CHECK(stf_add_body(simulation.get(), &bad, place.data(), motion.data()) == -1);
    bad = relay;
    bad.gm = std::numeric_limits<double>::infinity();
    CHECK(stf_add_body(simulation.get(), &bad, place.data(), motion.data()) == -1);
    bad = relay;
    bad.radius = not_a_number;
    CHECK(stf_add_body(simulation.get(), &bad, place.data(), motion.data()) == -1);
    CHECK_THAT(error(), ContainsSubstring("radius"));
    bad = relay;
    bad.radius = -1.0;
    CHECK(stf_add_body(simulation.get(), &bad, place.data(), motion.data()) == -1);
    CHECK_THAT(error(), ContainsSubstring("radius"));
    bad = relay;
    bad.radius = std::numeric_limits<double>::infinity();
    CHECK(stf_add_body(simulation.get(), &bad, place.data(), motion.data()) == -1);
    CHECK(stf_add_body(simulation.get(), &relay, Vec3(not_a_number, 0.0, 0.0).data(), motion.data()) == -1);
    CHECK(stf_add_body(simulation.get(), &relay, place.data(), Vec3(0.0, 0.0, not_a_number).data()) == -1);
    CHECK(stf_add_body(simulation.get(), nullptr, place.data(), motion.data()) == -1);
    CHECK(stf_add_body(simulation.get(), &relay, nullptr, motion.data()) == -1);
    CHECK(stf_add_body(simulation.get(), &relay, place.data(), nullptr) == -1);
    CHECK(stf_add_body(nullptr, &relay, place.data(), motion.data()) == -1);
    CHECK(stf_remove_body(simulation.get(), count) == 0);
    CHECK(stf_remove_body(nullptr, 0) == 0);
    CHECK(stf_body_count(simulation.get()) == count);
    // The last one stays.
    REQUIRE(stf_remove_body(simulation.get(), 1) == 1);
    CHECK(stf_remove_body(simulation.get(), 0) == 0);
    CHECK_THAT(error(), ContainsSubstring("last body"));
    CHECK(stf_body_count(simulation.get()) == 1);
}

TEST_CASE("a body put in through the C interface is the body that was asked for", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    const Flat before = state_of(simulation.get());
    const Vec3 motion = at(before.velocity, 0);

    // One of every kind, each with a mass and a radius of its own (the black hole too: given
    // a radius, it keeps it), all in one colour that reads differently backwards.
    struct Kind {
        int given;
        stf::BodyKind engine;
    };
    const std::array<Kind, 6> kinds = {{{STF_BODY_ORDINARY, stf::BodyKind::ordinary},
                                        {STF_BODY_STAR, stf::BodyKind::star},
                                        {STF_BODY_WHITE_DWARF, stf::BodyKind::white_dwarf},
                                        {STF_BODY_NEUTRON_STAR, stf::BodyKind::neutron_star},
                                        {STF_BODY_BLACK_HOLE, stf::BodyKind::black_hole},
                                        {STF_BODY_SPACECRAFT, stf::BodyKind::spacecraft}}};
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const std::string key = std::format("new-{}", i);
        const double n = static_cast<double>(i + 1);
        const stf_new_body body = {.key = key.c_str(),
                                   .name = nullptr,
                                   .gm = 1.0e9 * n,
                                   .radius = 1.0e3 * n,
                                   .kind = kinds[i].given,
                                   .color = {0.25F, 0.5F, 0.75F}};
        const Vec3 place = at(before.position, 0) + Vec3(0.0, 0.0, 1.0e10 * n);
        REQUIRE(stf_add_body(simulation.get(), &body, place.data(), motion.data()) == static_cast<int>(2 + i));
    }
    char* text = stf_simulation_scenario_text(simulation.get());
    REQUIRE(text != nullptr);
    const auto written = stf::parse_scenario(text);
    stf_free(text);
    REQUIRE(written.has_value());
    REQUIRE(written->bodies.size() == 8);
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        CAPTURE(i);
        const double n = static_cast<double>(i + 1);
        CHECK(stf_body_kind_of(simulation.get(), 2 + i) == kinds[i].given);
        CHECK(stf_body_gm(simulation.get(), 2 + i) == 1.0e9 * n);
        CHECK(stf_body_radius(simulation.get(), 2 + i) == 1.0e3 * n);
        CHECK(written->bodies[2 + i].kind == kinds[i].engine);
        CHECK(written->bodies[2 + i].color == std::array<float, 3>{0.25F, 0.5F, 0.75F});
    }

    // The field is that of the bodies there are now: inside the first new one (a ball a
    // kilometre in radius) clocks run slow as inside a ball, not as near a point.
    const std::size_t count = stf_body_count(simulation.get());
    REQUIRE(count == 8);
    const Flat now = state_of(simulation.get());
    std::vector<double> gm;
    std::vector<double> radii;
    stf::Vec3Array position;
    for (std::size_t body = 0; body < count; ++body) {
        gm.push_back(stf_body_gm(simulation.get(), body));
        radii.push_back(stf_body_radius(simulation.get(), body));
        position.push_back(at(now.position, body));
    }
    const Vec3 inside = at(now.position, 2) + Vec3(300.0, 0.0, 0.0);
    stf::Vec3Array points;
    points.push_back(inside);
    std::array<double, 1> potential{};
    stf::evaluate_potential({.gm = gm, .position = std::as_const(position).view(), .velocity = {}, .radius = radii},
                            std::as_const(points).view(), potential);
    double slowing = 0.0;
    REQUIRE(stf_clock_slowing(simulation.get(), inside.data(), 1, &slowing) == 1);
    CHECK(slowing == potential[0] / stf::constants::c2);
    // The ball's own share is GM / (2 R c^2) (3 - r^2 / R^2) = 1.62e-11; a point's would be 3.7e-11.
    CHECK(slowing > 1.6e-11);
    CHECK(slowing < 1.8e-11);
}

TEST_CASE("what one falling with a body does not notice is the field of balls, not of points", "[capi]") {
    // A probe inside a ball of rock, a fifth of the way out from its centre.
    const char* text =
        "name = Inside\n"
        "[body]\nkey = rock\nname = Rock\ngm = 1e13\nradius = 100e3\nposition = 0 0 0\nvelocity = 0 0 0\n"
        "[body]\nkey = probe\nname = Probe\ngm = 0\nradius = 0\nposition = 20e3 0 0\nvelocity = 0 0 0\n";
    SimulationPtr simulation(stf_simulation_create_from_text(text));
    INFO(stf_last_error());
    REQUIRE(simulation != nullptr);
    stf_trend trend{};
    REQUIRE(stf_trend_at_body(simulation.get(), 1, &trend) == 1);
    const std::array<double, 1> gm = {1.0e13};
    const std::array<double, 1> radii = {100.0e3};
    stf::Vec3Array position;
    position.push_back(Vec3::Zero());
    const stf::SlowingField rock = {
        .sources = {.gm = gm, .position = std::as_const(position).view(), .velocity = {}, .radius = radii},
        .trend = {}};
    const Vec3 probe(20.0e3, 0.0, 0.0);
    CHECK(trend.value == rock.at(probe));
    CHECK(Vec3(trend.gradient[0], trend.gradient[1], trend.gradient[2]) == rock.gradient(probe));
    // GM / (2 R c^2) (3 - r^2 / R^2); a point's would be GM / (r c^2), more than three times that.
    CHECK_THAT(trend.value, WithinRel(1.0e13 / (2.0 * 100.0e3 * stf::constants::c2) * (3.0 - 0.04), 1e-12));
}

TEST_CASE("the C interface says when two bodies have met", "[capi]") {
    // Two balls of rock a thousand kilometres apart, at rest: they fall together.
    const char* text = "name = Two rocks\n"
                       "[body]\nkey = a\nname = A\ngm = 1e13\nradius = 100e3\nposition = -500e3 0 0\nvelocity = 0 0 0\n"
                       "[body]\nkey = b\nname = B\ngm = 1e13\nradius = 100e3\nposition = 500e3 0 0\nvelocity = 0 0 0\n";
    SimulationPtr simulation(stf_simulation_create_from_text(text));
    INFO(stf_last_error());
    REQUIRE(simulation != nullptr);
    CHECK(stf_impact(simulation.get(), nullptr, nullptr, nullptr, nullptr) == 0);
    const std::int64_t taken = stf_step(simulation.get(), 100000, 1);
    CHECK(taken > 0);
    CHECK(taken < 100000);
    CHECK_THAT(error(), ContainsSubstring("two bodies have met"));
    std::size_t first = 9;
    std::size_t second = 9;
    double time = 0.0;
    double distance = 0.0;
    REQUIRE(stf_impact(simulation.get(), &first, &second, &time, &distance) == 1);
    CHECK(first == 0);
    CHECK(second == 1);
    CHECK_THAT(distance, WithinRel(200.0e3, 1e-3)); // where they touch
    CHECK(time > 0.0);
    CHECK(time <= stf_time(simulation.get()) + stf_step_size(simulation.get()));
    const Flat there = state_of(simulation.get());
    CHECK_THAT((at(there.position, 0) - at(there.position, 1)).norm(), WithinRel(200.0e3, 1e-2));
    CHECK(stf_impact(simulation.get(), nullptr, nullptr, nullptr, nullptr) == 1); // only whether
    // No further.
    CHECK(stf_step(simulation.get(), 5, 1) == 0);
    // Backwards it goes, and then there is no impact any more.
    CHECK(stf_step(simulation.get(), 1, -1) == 1);
    CHECK(stf_impact(simulation.get(), &first, &second, &time, &distance) == 0);
    CHECK(stf_impact(nullptr, &first, &second, &time, &distance) == 0);

    // After a change to the system, when they met is still counted from the scenario's
    // start: it is the time the simulation stands at.
    SimulationPtr changed(stf_simulation_create_from_text(text));
    REQUIRE(changed != nullptr);
    REQUIRE(stf_step(changed.get(), 3, 1) == 3);
    const double changed_at = stf_time(changed.get());
    REQUIRE(changed_at > 0.0);
    REQUIRE(stf_set_body_gm(changed.get(), 0, 1.0e13) == 1);
    CHECK(stf_step(changed.get(), 100000, 1) < 100000);
    REQUIRE(stf_impact(changed.get(), nullptr, nullptr, &time, nullptr) == 1);
    CHECK(time > changed_at);
    CHECK(time == stf_time(changed.get()));
}

TEST_CASE("a simulation is written as text through the C interface and goes on from it", "[capi]") {
    const SimulationPtr simulation = create("alpha-centauri");
    REQUIRE(stf_step(simulation.get(), 12, 1) == 12);
    char* text = stf_simulation_scenario_text(simulation.get());
    REQUIRE(text != nullptr);
    const stf::Scenario expected = stf::continued(
        *stf::make_scenario("alpha-centauri"),
        [&] {
            stf::Simulation engine(*stf::make_scenario("alpha-centauri"));
            for (int i = 0; i < 12; ++i) {
                REQUIRE(engine.step(1).converged);
            }
            return engine.state();
        }(),
        stf_time(simulation.get()));
    CHECK(std::string_view(text) == stf::format_scenario(expected));

    SimulationPtr again(stf_simulation_create_from_text(text));
    stf_free(text);
    REQUIRE(again != nullptr);
    CHECK(stf_body_count(again.get()) == 3);
    CHECK(stf_julian_date(again.get()) == stf_julian_date(simulation.get()));
    CHECK(stf_time(again.get()) == 0.0); // a new start
    const Flat a = state_of(simulation.get());
    const Flat b = state_of(again.get());
    CHECK(a.position == b.position); // the text has every digit
    CHECK(a.velocity == b.velocity);

    // To a file and back.
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() /
        std::format("stf_capi_{}.stf", static_cast<long long>(stf_julian_date(simulation.get()) * 1e6));
    std::filesystem::remove_all(file); // whatever an earlier run may have left there
    REQUIRE(stf_simulation_save(simulation.get(), file.string().c_str()) == 1);
    SimulationPtr read(stf_simulation_create_from_file(file.string().c_str()));
    REQUIRE(read != nullptr);
    CHECK(state_of(read.get()).position == a.position);
    std::filesystem::remove(file);

    // What is not a scenario, and what is not there.
    CHECK(stf_simulation_create_from_text("gm = lots\n") == nullptr);
    CHECK_FALSE(error().empty());
    CHECK(stf_simulation_create_from_text(nullptr) == nullptr);
    CHECK(stf_simulation_create_from_file(file.string().c_str()) == nullptr);
    CHECK_FALSE(error().empty());
    CHECK(stf_simulation_create_from_file(nullptr) == nullptr);
    CHECK(stf_simulation_scenario_text(nullptr) == nullptr);
    CHECK(stf_simulation_save(nullptr, file.string().c_str()) == 0);
    CHECK(stf_simulation_save(simulation.get(), nullptr) == 0);
    // Nor can anything be kept below what is a file and not a directory.
    {
        std::ofstream(file) << "in the way\n";
    }
    CHECK(stf_simulation_save(simulation.get(), (file / "below" / "a" / "file").string().c_str()) == 0);
    CHECK_FALSE(error().empty());
    std::filesystem::remove(file);
}

TEST_CASE("the clocks go on through changes to the system made through the C interface", "[capi][clocks]") {
    const SimulationPtr simulation = create("earth-moon");
    REQUIRE(stf_step(simulation.get(), 10, 1) == 10);
    const auto lags = [&] {
        std::vector<double> lag(stf_body_count(simulation.get()));
        REQUIRE(stf_clocks(simulation.get(), nullptr, lag.data(), lag.size()) == lag.size());
        return lag;
    };
    const std::vector<double> before = lags();
    REQUIRE(before[0] > 0.0);

    // A change that changes nothing changes no clock; neither does one that moves a body.
    REQUIRE(stf_set_body_state(simulation.get(), 0, nullptr, nullptr) == 1);
    CHECK(lags() == before);
    REQUIRE(stf_step(simulation.get(), 10, 1) == 10);
    const std::vector<double> later = lags();
    CHECK(later[0] > before[0]);
    CHECK(later[1] > before[1]);

    // A body put in starts at nothing; one taken out takes its clock with it, and the others'
    // keep theirs as their numbers change.
    const stf_new_body probe = {.key = "probe",
                                .name = "Probe",
                                .gm = 0.0,
                                .radius = 1.0,
                                .kind = STF_BODY_SPACECRAFT,
                                .color = {1.0F, 1.0F, 1.0F}};
    const std::array place = {4.2e7, 0.0, 0.0};
    const std::array motion = {0.0, 3.0e3, 0.0};
    REQUIRE(stf_add_body(simulation.get(), &probe, place.data(), motion.data()) == 2);
    const std::vector<double> three = lags();
    CHECK(three[0] == later[0]);
    CHECK(three[1] == later[1]);
    CHECK(three[2] == 0.0);
    REQUIRE(stf_remove_body(simulation.get(), 0) == 1);
    const std::vector<double> two = lags();
    REQUIRE(two.size() == 2);
    CHECK(two[0] == later[1]); // the Moon, now first
    CHECK(two[1] == 0.0);
}

TEST_CASE("a simulation's text through the C interface has the step it is set to", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    REQUIRE(stf_set_step_size(simulation.get(), 600.0) == 1);
    char* text = stf_simulation_scenario_text(simulation.get());
    REQUIRE(text != nullptr);
    CHECK_THAT(std::string(text), ContainsSubstring("\nstep = 600\n"));
    const SimulationPtr again(stf_simulation_create_from_text(text));
    stf_free(text);
    REQUIRE(again != nullptr);
    CHECK(stf_step_size(again.get()) == 600.0);
}

TEST_CASE("a body put in through the C interface has a colour that a scenario's text can hold", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    const std::array place = {4.2e7, 0.0, 0.0};
    const std::array motion = {0.0, 3.0e3, 0.0};
    for (const float wrong : {2.0F, -0.1F, std::numeric_limits<float>::quiet_NaN()}) {
        const stf_new_body body = {.key = "probe",
                                   .name = "Probe",
                                   .gm = 0.0,
                                   .radius = 1.0,
                                   .kind = STF_BODY_SPACECRAFT,
                                   .color = {1.0F, wrong, 1.0F}};
        CHECK(stf_add_body(simulation.get(), &body, place.data(), motion.data()) == -1);
        CHECK_THAT(error(), ContainsSubstring("a colour is three numbers from 0 to 1"));
    }
    CHECK(stf_body_count(simulation.get()) == 2);
    // So what is saved reads back.
    char* text = stf_simulation_scenario_text(simulation.get());
    REQUIRE(text != nullptr);
    const SimulationPtr again(stf_simulation_create_from_text(text));
    stf_free(text);
    CHECK(again != nullptr);
}
