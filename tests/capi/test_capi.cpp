// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: the library, the scenarios, the bodies, steps, the state, the law of
// gravity, and what is conserved.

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

TEST_CASE("the C interface says what it is", "[capi]") {
    CHECK(stf_api_version() == STF_API_VERSION);
    CHECK(std::string_view(stf_version()) == stf::version());
    CHECK(stf_speed_of_light() == stf::constants::c);
    CHECK(stf_gravitational_constant() == stf::constants::G);
    CHECK(stf_astronomical_unit() == stf::constants::au);
    CHECK(error().empty());
}

TEST_CASE("the C interface offers the kernels of the build", "[capi]") {
    const auto sets = stf::kernels::available();
    REQUIRE(stf_kernels_count() == sets.size());
    for (std::size_t i = 0; i < sets.size(); ++i) {
        REQUIRE(stf_kernels_name(i) != nullptr);
        CHECK(std::string_view(stf_kernels_name(i)) == sets[i].name);
    }
    CHECK(stf_kernels_name(sets.size()) == nullptr);
    CHECK_THAT(error(), ContainsSubstring("no set of kernels"));

    const std::string before(stf_kernels());
    CHECK(before == stf::kernels::active().name);
    REQUIRE(stf_set_kernels("scalar") == 1);
    CHECK(std::string_view(stf_kernels()) == "scalar");
    CHECK(stf::kernels::active().name == "scalar");
    CHECK(stf_set_kernels("abacus") == 0);
    CHECK_THAT(error(), ContainsSubstring("'abacus'"));
    CHECK(std::string_view(stf_kernels()) == "scalar"); // left as it was
    CHECK(stf_set_kernels(nullptr) == 0);
    REQUIRE(stf_set_kernels(before.c_str()) == 1);
    CHECK(error().empty()); // a call that succeeds leaves no reason behind
}

TEST_CASE("the C interface lists the built-in scenarios", "[capi]") {
    const auto catalogue = stf::scenario_catalogue();
    REQUIRE(stf_scenario_count() == catalogue.size());
    for (std::size_t i = 0; i < catalogue.size(); ++i) {
        CAPTURE(i);
        REQUIRE(stf_scenario_key(i) != nullptr);
        CHECK(std::string_view(stf_scenario_key(i)) == catalogue[i].key);
        CHECK(std::string_view(stf_scenario_name(i)) == catalogue[i].name);
        CHECK(std::string_view(stf_scenario_group(i)) == catalogue[i].group);
        CHECK(std::string_view(stf_scenario_description(i)) == catalogue[i].description);
        // Each can be created, and is that scenario.
        const SimulationPtr simulation = create(stf_scenario_key(i));
        const stf::Scenario scenario = *stf::make_scenario(catalogue[i].key);
        CHECK(std::string_view(stf_simulation_name(simulation.get())) == scenario.name);
        CHECK(stf_body_count(simulation.get()) == scenario.bodies.size());
        CHECK(same(state_of(simulation.get()), scenario.state));
    }
    const std::size_t beyond = catalogue.size();
    CHECK(stf_scenario_key(beyond) == nullptr);
    CHECK(stf_scenario_name(beyond) == nullptr);
    CHECK(stf_scenario_group(beyond) == nullptr);
    CHECK(stf_scenario_description(beyond) == nullptr);
    CHECK_THAT(error(), ContainsSubstring("there is no scenario"));

    CHECK(stf_simulation_create("atlantis") == nullptr);
    CHECK_THAT(error(), ContainsSubstring("atlantis"));
    CHECK(stf_simulation_create(nullptr) == nullptr);
    CHECK_THAT(error(), ContainsSubstring("null pointer"));
}

TEST_CASE("the C interface describes the bodies", "[capi]") {
    const SimulationPtr simulation = create("gaia-bh1");
    const stf::Scenario scenario = *stf::make_scenario("gaia-bh1");
    const std::size_t count = scenario.bodies.size();
    REQUIRE(stf_body_count(simulation.get()) == count);
    bool a_black_hole = false;
    for (std::size_t body = 0; body < count; ++body) {
        const stf::BodyInfo& info = scenario.bodies[body];
        CHECK(std::string_view(stf_body_key(simulation.get(), body)) == info.key);
        CHECK(std::string_view(stf_body_name(simulation.get(), body)) == info.name);
        CHECK(stf_body_gm(simulation.get(), body) == info.gm);
        CHECK(stf_body_radius(simulation.get(), body) == info.radius);
        CHECK(stf_body_kind_of(simulation.get(), body) == static_cast<int>(info.kind));
        CHECK(stf_body_find(simulation.get(), info.key.c_str()) == static_cast<int>(body));
        a_black_hole = a_black_hole || stf_body_kind_of(simulation.get(), body) == STF_BODY_BLACK_HOLE;
    }
    CHECK(a_black_hole);
    // The kinds have the numbers the header gives them.
    CHECK(static_cast<int>(stf::BodyKind::ordinary) == STF_BODY_ORDINARY);
    CHECK(static_cast<int>(stf::BodyKind::star) == STF_BODY_STAR);
    CHECK(static_cast<int>(stf::BodyKind::white_dwarf) == STF_BODY_WHITE_DWARF);
    CHECK(static_cast<int>(stf::BodyKind::neutron_star) == STF_BODY_NEUTRON_STAR);
    CHECK(static_cast<int>(stf::BodyKind::black_hole) == STF_BODY_BLACK_HOLE);
    CHECK(static_cast<int>(stf::BodyKind::spacecraft) == STF_BODY_SPACECRAFT);

    // No such body.
    CHECK(stf_body_key(simulation.get(), count) == nullptr);
    CHECK_THAT(error(), ContainsSubstring(std::format("there is no body {}", count)));
    CHECK(stf_body_name(simulation.get(), count) == nullptr);
    CHECK(stf_body_gm(simulation.get(), count) == 0.0);
    CHECK(stf_body_radius(simulation.get(), count) == 0.0);
    CHECK(stf_body_kind_of(simulation.get(), count) == -1);
    CHECK(stf_body_find(simulation.get(), "vulcan") == -1);
    CHECK_THAT(error(), ContainsSubstring("'vulcan'"));
    CHECK(stf_body_find(simulation.get(), nullptr) == -1);
    // No simulation.
    CHECK(stf_body_count(nullptr) == 0);
    CHECK_THAT(error(), ContainsSubstring("null pointer"));
    CHECK(stf_body_key(nullptr, 0) == nullptr);
    CHECK(stf_simulation_name(nullptr) == nullptr);
}

TEST_CASE("steps through the C interface are the engine's steps", "[capi]") {
    const SimulationPtr simulation = create("sun-earth-moon");
    stf::Simulation engine(*stf::make_scenario("sun-earth-moon"));
    CHECK(stf_step_size(simulation.get()) == engine.step_size());
    CHECK(stf_time(simulation.get()) == 0.0);
    CHECK(stf_julian_date(simulation.get()) == engine.julian_date());
    CHECK(stf_steps_taken(simulation.get()) == 0);

    REQUIRE(stf_step(simulation.get(), 25, 1) == 25);
    for (int i = 0; i < 25; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));
    CHECK(stf_time(simulation.get()) == engine.time());
    CHECK(stf_julian_date(simulation.get()) == engine.julian_date());
    CHECK(stf_steps_taken(simulation.get()) == 25);
    CHECK(error().empty());

    // Backwards, and with another step.
    REQUIRE(stf_step(simulation.get(), 10, -1) == 10);
    for (int i = 0; i < 10; ++i) {
        REQUIRE(engine.step(-1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));
    CHECK(stf_steps_taken(simulation.get()) == engine.steps_taken());
    REQUIRE(stf_set_step_size(simulation.get(), 600.0) == 1);
    engine.set_step_size(600.0);
    CHECK(stf_step_size(simulation.get()) == 600.0);
    REQUIRE(stf_step(simulation.get(), 3, 1) == 3);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));
    CHECK(stf_time(simulation.get()) == engine.time());

    // No steps, and what is not a direction or a length.
    CHECK(stf_step(simulation.get(), 0, 1) == 0);
    CHECK(error().empty());
    CHECK(stf_step(simulation.get(), -4, 1) == 0);
    CHECK(same(state_of(simulation.get()), engine.state()));
    CHECK(stf_step(simulation.get(), 5, 0) == 0);
    CHECK_THAT(error(), ContainsSubstring("direction"));
    CHECK(stf_step(simulation.get(), 5, 2) == 0);
    CHECK(same(state_of(simulation.get()), engine.state()));
    for (const double bad : {0.0, -60.0, not_a_number, std::numeric_limits<double>::infinity()}) {
        CHECK(stf_set_step_size(simulation.get(), bad) == 0);
        CHECK_THAT(error(), ContainsSubstring("longer than zero"));
    }
    CHECK(stf_step_size(simulation.get()) == 600.0);
    CHECK(stf_step(nullptr, 1, 1) == 0);
    CHECK(stf_set_step_size(nullptr, 60.0) == 0);

    // Back to the start.
    stf_reset(simulation.get());
    engine.reset();
    CHECK(stf_time(simulation.get()) == 0.0);
    CHECK(stf_steps_taken(simulation.get()) == 0);
    CHECK(same(state_of(simulation.get()), engine.state()));
    stf_reset(nullptr); // nothing happens
}

TEST_CASE("the C interface gives the state to arrays that have room for it", "[capi]") {
    const SimulationPtr simulation = create("solar-system");
    const std::size_t count = stf_body_count(simulation.get());
    REQUIRE(count == 11);
    // Too little room: the number of bodies, and nothing written.
    std::vector<double> small(3 * 10, -7.0);
    CHECK(stf_state(simulation.get(), small.data(), small.data(), 10) == count);
    CHECK(std::ranges::all_of(small, [](double value) { return value == -7.0; }));
    CHECK(stf_state(simulation.get(), nullptr, nullptr, 0) == count);
    // More than enough: only as much as there is, is written.
    std::vector<double> large(3 * 12, -7.0);
    CHECK(stf_state(simulation.get(), large.data(), nullptr, 12) == count);
    CHECK(large[3 * 11] == -7.0);
    CHECK(large[3 * 10] != -7.0);
    // Either one alone.
    const Flat whole = state_of(simulation.get());
    std::vector<double> velocity(3 * count);
    CHECK(stf_state(simulation.get(), nullptr, velocity.data(), count) == count);
    CHECK(velocity == whole.velocity);
    CHECK(stf_state(nullptr, large.data(), nullptr, 12) == 0);
}

TEST_CASE("between two steps the C interface gives the engine's interpolation", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    stf::Simulation engine(*stf::make_scenario("earth-moon"));
    REQUIRE(stf_step(simulation.get(), 3, 1) == 3);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    const double step = engine.step_size();
    const double between = 2.25 * step;
    Flat flat{std::vector<double>(6), std::vector<double>(6)};
    REQUIRE(stf_state_between_steps(simulation.get(), between, flat.position.data(), flat.velocity.data(), 2) == 1);
    stf::State expected(2);
    engine.interpolate(between, expected);
    CHECK(same(flat, expected));
    // It is between the two: not the state after the second step, nor the third.
    CHECK((at(flat.position, 1) - engine.previous_state().position[1]).norm() > 1.0);
    CHECK((at(flat.position, 1) - engine.state().position[1]).norm() > 1.0);
    // At the ends it is the steps themselves.
    REQUIRE(stf_state_between_steps(simulation.get(), 3.0 * step, flat.position.data(), flat.velocity.data(), 2) == 1);
    CHECK((at(flat.position, 1) - engine.state().position[1]).norm() < 1e-6);

    // Outside them there is nothing to interpolate.
    CHECK(stf_state_between_steps(simulation.get(), 1.5 * step, flat.position.data(), flat.velocity.data(), 2) == 0);
    CHECK_THAT(error(), ContainsSubstring("not between the latest two steps"));
    CHECK(stf_state_between_steps(simulation.get(), 3.5 * step, flat.position.data(), flat.velocity.data(), 2) == 0);
    CHECK(stf_state_between_steps(simulation.get(), not_a_number, flat.position.data(), flat.velocity.data(), 2) == 0);
    CHECK(stf_state_between_steps(simulation.get(), between, flat.position.data(), flat.velocity.data(), 1) == 0);
    CHECK_THAT(error(), ContainsSubstring("room for 1"));
    CHECK(stf_state_between_steps(nullptr, between, flat.position.data(), flat.velocity.data(), 2) == 0);
}

TEST_CASE("the law of gravity can be chosen through the C interface", "[capi]") {
    const SimulationPtr simulation = create("earth-moon");
    CHECK(stf_model(simulation.get()) == STF_RELATIVITY);
    double beta = 0.0;
    double gamma = 0.0;
    stf_ppn(simulation.get(), &beta, &gamma);
    CHECK(beta == 1.0);
    CHECK(gamma == 1.0);

    stf::Simulation engine(*stf::make_scenario("earth-moon"));
    REQUIRE(stf_set_model(simulation.get(), STF_NEWTON) == 1);
    engine.set_model(stf::GravityModel::newtonian);
    CHECK(stf_model(simulation.get()) == STF_NEWTON);
    REQUIRE(stf_step(simulation.get(), 5, 1) == 5);
    for (int i = 0; i < 5; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));
    // Relativity moves the Moon elsewhere.
    stf::Simulation einstein(*stf::make_scenario("earth-moon"));
    for (int i = 0; i < 5; ++i) {
        REQUIRE(einstein.step(1).converged);
    }
    CHECK_FALSE(same(state_of(simulation.get()), einstein.state()));

    REQUIRE(stf_set_model(simulation.get(), STF_RELATIVITY) == 1);
    REQUIRE(stf_set_ppn(simulation.get(), 1.5, 0.75) == 1);
    engine.set_model(stf::GravityModel::relativistic);
    engine.set_ppn({.beta = 1.5, .gamma = 0.75});
    stf_ppn(simulation.get(), &beta, &gamma);
    CHECK(beta == 1.5);
    CHECK(gamma == 0.75);
    stf_ppn(simulation.get(), nullptr, &gamma); // either may be left out
    stf_ppn(simulation.get(), &beta, nullptr);
    REQUIRE(stf_step(simulation.get(), 5, 1) == 5);
    for (int i = 0; i < 5; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));

    CHECK(stf_set_model(simulation.get(), 2) == 0);
    CHECK_THAT(error(), ContainsSubstring("STF_NEWTON"));
    CHECK(stf_set_model(simulation.get(), -1) == 0);
    CHECK(stf_model(simulation.get()) == STF_RELATIVITY);
    CHECK(stf_set_ppn(simulation.get(), not_a_number, 1.0) == 0);
    CHECK(stf_set_ppn(simulation.get(), 1.0, not_a_number) == 0);
    stf_ppn(simulation.get(), &beta, &gamma);
    CHECK(beta == 1.5);
    CHECK(stf_model(nullptr) == -1);
    CHECK(stf_set_model(nullptr, STF_NEWTON) == 0);
    CHECK(stf_set_ppn(nullptr, 1.0, 1.0) == 0);
    beta = 9.0;
    stf_ppn(nullptr, &beta, &gamma);
    CHECK(beta == 9.0);
}

TEST_CASE("the effects beyond point masses are switched through the C interface", "[capi]") {
    // Those this build has, in the order of the engine's catalogue.
    std::vector<const stf::EffectInfo*> built;
    for (const stf::EffectInfo& info : stf::effect_catalogue()) {
        if (info.built) {
            built.push_back(&info);
        }
    }
    REQUIRE(stf_effects_count() == built.size());
    for (std::size_t i = 0; i < built.size(); ++i) {
        CHECK(std::string_view(stf_effects_key(i)) == built[i]->key);
        CHECK(std::string_view(stf_effects_name(i)) == built[i]->name);
    }
    CHECK(stf_effects_key(built.size()) == nullptr);
    CHECK_THAT(error(), ContainsSubstring("no effect"));

    const SimulationPtr simulation = create("earth-moon");
    CHECK(stf_effect(simulation.get(), "magic") == -1);
    CHECK_THAT(error(), ContainsSubstring("'magic'"));
    CHECK(stf_set_effect(simulation.get(), "magic", 1) == 0);
    CHECK(stf_effect(simulation.get(), nullptr) == -1);
    CHECK(stf_effect(nullptr, "figures") == -1);
    if (!stf::built(stf::Effect::figures)) {
        CHECK(stf_set_effect(simulation.get(), "figures", 1) == 0);
        CHECK_THAT(error(), ContainsSubstring("STF_EFFECTS"));
        return;
    }

    // On to begin with, and acting: the Earth has a shape. The engine does the same.
    CHECK(stf_effect(simulation.get(), "figures") == 1);
    CHECK(stf_effect_acting(simulation.get(), "figures") == 1);
    stf::Simulation engine(*stf::make_scenario("earth-moon"));
    REQUIRE(stf_step(simulation.get(), 5, 1) == 5);
    for (int i = 0; i < 5; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));

    // Off, the bodies are points from then on.
    REQUIRE(stf_set_effect(simulation.get(), "figures", 0) == 1);
    CHECK(error().empty());
    CHECK(stf_effect(simulation.get(), "figures") == 0);
    CHECK(stf_effect_acting(simulation.get(), "figures") == 0);
    engine.set_effects({});
    REQUIRE(stf_step(simulation.get(), 5, 1) == 5);
    for (int i = 0; i < 5; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    CHECK(same(state_of(simulation.get()), engine.state()));

    // On, but with nothing to act through: two bodies without shapes.
    const SimulationPtr rocks = create("double-pulsar");
    CHECK(stf_effect(rocks.get(), "figures") == 1);
    CHECK(stf_effect_acting(rocks.get(), "figures") == 0);
}

TEST_CASE("the C interface gives what is conserved, and the clocks", "[capi]") {
    const SimulationPtr simulation = create("sun-earth-moon");
    stf::Simulation engine(*stf::make_scenario("sun-earth-moon"));
    REQUIRE(stf_step(simulation.get(), 40, 1) == 40);
    for (int i = 0; i < 40; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    stf_conserved conserved{};
    REQUIRE(stf_conserved_now(simulation.get(), &conserved) == 1);
    const stf::Diagnostics diagnostics = engine.diagnostics();
    const stf::Invariants invariants = engine.invariants();
    CHECK(conserved.energy_error == diagnostics.energy_error);
    CHECK(conserved.momentum_error == diagnostics.momentum_error);
    CHECK(conserved.angular_momentum_error == diagnostics.angular_momentum_error);
    CHECK(conserved.barycenter_drift == diagnostics.barycenter_drift);
    CHECK(Vec3(conserved.barycenter[0], conserved.barycenter[1], conserved.barycenter[2]) == invariants.barycenter());
    CHECK(Vec3(conserved.barycenter_velocity[0], conserved.barycenter_velocity[1], conserved.barycenter_velocity[2]) ==
          invariants.barycenter_velocity());
    CHECK(std::abs(conserved.energy_error) < 1e-12);
    // And they are numbers that were worked out: not all of them come out as nothing at all.
    CHECK((conserved.energy_error != 0.0 || conserved.momentum_error != 0.0 ||
           conserved.angular_momentum_error != 0.0 || conserved.barycenter_drift != 0.0));
    CHECK(stf_conserved_now(simulation.get(), nullptr) == 0);
    CHECK(stf_conserved_now(nullptr, &conserved) == 0);

    std::array<double, 3> rates{};
    std::array<double, 3> lags{};
    REQUIRE(stf_clocks(simulation.get(), rates.data(), lags.data(), 3) == 3);
    for (std::size_t body = 0; body < 3; ++body) {
        CHECK(rates[body] == engine.clock_rates()[body]);
        CHECK(lags[body] == engine.clock_lags()[body]);
    }
    // The Earth's. Over a year it is 1.48e-8 (constants::L_C); in January, nearest the Sun, more.
    CHECK_THAT(rates[1], WithinRel(1.48e-8, 0.03));
    CHECK(rates[1] > 1.48e-8);
    CHECK(lags[1] > 0.0);
    std::array<double, 3> untouched = {-1.0, -1.0, -1.0};
    CHECK(stf_clocks(simulation.get(), untouched.data(), untouched.data(), 2) == 3);
    CHECK(untouched[0] == -1.0);
    CHECK(stf_clocks(simulation.get(), nullptr, lags.data(), 3) == 3);
    CHECK(stf_clocks(simulation.get(), rates.data(), nullptr, 3) == 3);
    CHECK(stf_clocks(nullptr, rates.data(), lags.data(), 3) == 0);
}

TEST_CASE("every simulation of the C interface is its own", "[capi]") {
    const SimulationPtr first = create("earth-moon");
    const SimulationPtr second = create("earth-moon");
    REQUIRE(stf_step(first.get(), 7, 1) == 7);
    CHECK(stf_time(second.get()) == 0.0);
    CHECK(state_of(first.get()).position != state_of(second.get()).position);
    REQUIRE(stf_remove_body(second.get(), 1) == 1);
    CHECK(stf_body_count(first.get()) == 2);
}
