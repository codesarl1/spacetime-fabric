// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands about the simulation: its state, its settings, its steps.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "commands_support.hpp"
#include "support.hpp"

import stf.control;
import stf.engine;
import stf.gfx;
import stf.view;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::control::Failure;
using stf::testing::Driven;
using stf::testing::Json;
using stf::testing::Scratch;
using stf::testing::vector;
using namespace stf::testing::commands;

namespace {

// What the commands say of a set of effects: for each that this build has, whether it is on.
Json effects_on(stf::Effects effects) {
    Json told = Json::object();
    for (const stf::EffectInfo& info : stf::effect_catalogue()) {
        if (info.built) {
            told[std::string(info.key)] = effects.has(info.effect);
        }
    }
    return told;
}

} // namespace

TEST_CASE("the state told is the simulation's, to the last bit", "[control][commands]") {
    Driven driven("sun-earth-moon");
    driven.session.simulation().set_step_size(1800.0);
    for (int i = 0; i < 5; ++i) {
        REQUIRE(driven.session.simulation().step().converged);
    }
    const stf::Simulation& simulation = driven.session.simulation();
    const Json state = driven.call("state");
    CHECK(state.at("scenario").at("key") == "sun-earth-moon");
    CHECK(state.at("scenario").at("name") == simulation.scenario().name);
    CHECK(state.at("scenario").at("changed") == false);
    CHECK(state.at("time") == 9000.0);
    CHECK(state.at("julian_date") == simulation.julian_date());
    CHECK(state.at("law") == "relativity");
    CHECK(state.at("beta") == 1.0);
    CHECK(state.at("gamma") == 1.0);
    CHECK(state.at("step") == 1800.0);
    CHECK(state.at("steps_taken") == 5);
    CHECK(state.at("paused") == driven.session.pacer().paused());
    CHECK(state.at("pace") == driven.session.pacer().time_warp());
    CHECK(state.at("impact").is_null());
    REQUIRE(state.at("bodies").size() == 3);
    for (std::size_t body = 0; body < 3; ++body) {
        const Json& told = state["bodies"][body];
        CAPTURE(body);
        CHECK(told.at("number") == body);
        CHECK(told.at("key") == simulation.bodies()[body].key);
        CHECK(told.at("name") == simulation.bodies()[body].name);
        CHECK(told.at("gm") == simulation.gm()[body]);
        CHECK(told.at("radius") == simulation.bodies()[body].radius);
        CHECK(vector(told.at("position")) == simulation.state().position[body]);
        CHECK(vector(told.at("velocity")) == simulation.state().velocity[body]);
        CHECK(told.at("clock_rate") == simulation.clock_rates()[body]);
        CHECK(told.at("clock_lag") == simulation.clock_lags()[body]);
    }
    CHECK(state["bodies"][0].at("kind") == "star");
    CHECK(state["bodies"][1].at("kind") == "ordinary");
    const stf::Diagnostics diagnostics = simulation.diagnostics();
    CHECK(state.at("conserved").at("energy_error") == diagnostics.energy_error);
    CHECK(state.at("conserved").at("momentum_error") == diagnostics.momentum_error);
    CHECK(state.at("conserved").at("angular_momentum_error") == diagnostics.angular_momentum_error);
    CHECK(state.at("conserved").at("barycentre_drift") == diagnostics.barycenter_drift);
    CHECK(vector(state.at("conserved").at("barycentre")) == simulation.invariants().barycenter());
    CHECK(vector(state.at("conserved").at("barycentre_velocity")) == simulation.invariants().barycenter_velocity());
}

TEST_CASE("how the simulation runs is set by command", "[control][commands]") {
    Driven driven;
    const Json set = driven.call(
        "simulation_set",
        {{"law", "newton"}, {"beta", 1.25}, {"gamma", 0.5}, {"step", 600.0}, {"paused", true}, {"pace", -5000.0}});
    CHECK(set == Json({{"law", "newton"},
                       {"beta", 1.25},
                       {"gamma", 0.5},
                       {"effects", effects_on(stf::Effects::all_built())},
                       {"step", 600.0},
                       {"paused", true},
                       {"pace", -5000.0}}));
    const stf::Simulation& simulation = driven.session.simulation();
    CHECK(simulation.model() == stf::GravityModel::newtonian);
    CHECK(simulation.ppn() == stf::PpnParameters{.beta = 1.25, .gamma = 0.5});
    CHECK(simulation.step_size() == 600.0);
    CHECK(driven.session.pacer().paused());
    CHECK(driven.session.pacer().time_warp() == -5000.0);
    // ... and the state tells each of them as what it is.
    const Json told = driven.call("state");
    CHECK(told.at("law") == "newton");
    CHECK(told.at("beta") == 1.25);
    CHECK(told.at("gamma") == 0.5);
    CHECK(told.at("step") == 600.0);
    CHECK(told.at("paused") == true);
    CHECK(told.at("pace") == -5000.0);
    // One alone leaves the others.
    CHECK(driven.call("simulation_set", {{"law", "relativity"}}).at("gamma") == 0.5);
    CHECK(simulation.model() == stf::GravityModel::relativistic);
    CHECK(driven.call("simulation_set", {{"gamma", 1.0}}).at("beta") == 1.25);
    CHECK(driven.call("simulation_set", {{"paused", false}}).at("paused") == false);
    CHECK_FALSE(driven.session.pacer().paused());

    CHECK(driven.fails("simulation_set").kind == Failure::Kind::refused);
    CHECK(driven.fails("simulation_set", {{"law", "aristotle"}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("simulation_set", {{"beta", 2.5}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("simulation_set", {{"pace", 1.0e10}}).kind == Failure::Kind::bad_arguments);
    CHECK(simulation.ppn() == stf::PpnParameters{.beta = 1.25, .gamma = 1.0});
}

TEST_CASE("the effects beyond point masses are switched by command", "[control][commands]") {
    Driven driven("sun-earth-moon");
    const stf::Simulation& simulation = driven.session.simulation();
    // Every effect this build has is on to begin with; state tells which act on these bodies.
    CHECK(simulation.effects() == stf::Effects::all_built());
    Json told = driven.call("state");
    CHECK(told.at("effects") == effects_on(stf::Effects::all_built()));
    CHECK(told.at("effects_acting").size() == (stf::built(stf::Effect::figures) ? 1U : 0U));

    // Off, and the bodies are points.
    CHECK(driven.call("simulation_set", {{"effects", {{"figures", false}}}}).at("effects") == effects_on({}));
    CHECK_FALSE(simulation.effects().has(stf::Effect::figures));
    CHECK_FALSE(simulation.acting(stf::Effect::figures));
    told = driven.call("state");
    CHECK(told.at("effects_acting") == Json::array());

    // On again, if this build has it; refused if it has not.
    if (stf::built(stf::Effect::figures)) {
        CHECK(driven.call("simulation_set", {{"effects", {{"figures", true}}}}).at("effects").at("figures") == true);
        CHECK(simulation.acting(stf::Effect::figures));
        CHECK(driven.call("state").at("effects_acting") == Json::array({"figures"}));
    } else {
        const auto failure = driven.fails("simulation_set", {{"effects", {{"figures", true}}}});
        CHECK(failure.kind == Failure::Kind::refused);
        CHECK_THAT(failure.message, ContainsSubstring("STF_EFFECTS"));
    }
    // An effect there is not, or not said as on or off, is not taken.
    CHECK(driven.fails("simulation_set", {{"effects", {{"magic", true}}}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("simulation_set", {{"effects", {{"figures", 1}}}}).kind == Failure::Kind::bad_arguments);
}

TEST_CASE("steps taken by command are the engine's steps", "[control][commands]") {
    Driven driven;
    driven.session.pacer().set_paused(true); // steps asked for are taken all the same
    stf::Simulation engine(*stf::make_scenario("earth-moon"));
    const double step = engine.step_size();

    Json went = driven.call("simulation_step");
    REQUIRE(engine.step().converged);
    CHECK(went.at("steps") == 1);
    CHECK(went.at("time") == step);
    CHECK(went.at("went") == step);
    CHECK(went.at("julian_date") == engine.julian_date());
    CHECK(went.at("stopped_early") == false);
    CHECK(went.at("impact").is_null());
    CHECK_FALSE(went.contains("why"));
    CHECK(same(driven.session.simulation().state(), engine.state()));
    // What is shown is where the simulation is.
    CHECK(driven.session.display_time() == step);
    CHECK(same(driven.session.shown(), engine.state()));

    went = driven.call("simulation_step", {{"steps", 7}});
    for (int i = 0; i < 7; ++i) {
        REQUIRE(engine.step().converged);
    }
    CHECK(went.at("steps") == 7);
    CHECK(went.at("time") == engine.time());
    CHECK(same(driven.session.simulation().state(), engine.state()));

    // For a time: as many steps as it takes to get there; the last may go past it.
    went = driven.call("simulation_step", {{"seconds", 2.5 * step}});
    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine.step().converged);
    }
    CHECK(went.at("steps") == 3);
    CHECK(went.at("went") == 3.0 * step);
    CHECK(same(driven.session.simulation().state(), engine.state()));
    went = driven.call("simulation_step", {{"seconds", 2.0 * step}});
    CHECK(went.at("steps") == 2); // and no step more for a time that steps reach exactly
    for (int i = 0; i < 2; ++i) {
        REQUIRE(engine.step().converged);
    }

    // Backwards.
    went = driven.call("simulation_step", {{"steps", 4}, {"backwards", true}});
    for (int i = 0; i < 4; ++i) {
        REQUIRE(engine.step(-1).converged);
    }
    CHECK(went.at("went") == -4.0 * step);
    CHECK(went.at("time") == engine.time());
    CHECK(same(driven.session.simulation().state(), engine.state()));
    went = driven.call("simulation_step", {{"seconds", 1.5 * step}, {"backwards", true}});
    CHECK(went.at("steps") == 2);
    CHECK(went.at("went") == -2.0 * step);

    const Failure both = driven.fails("simulation_step", {{"steps", 2}, {"seconds", 60.0}});
    CHECK(both.kind == Failure::Kind::refused);
    CHECK_THAT(both.message, ContainsSubstring("one way"));
}

TEST_CASE("stepping by command stops where two bodies meet, and says so", "[control][commands]") {
    Driven driven;
    driven.call("scenario_load", {{"text", two_rocks}});
    const Json went = driven.call("simulation_step", {{"seconds", 86400.0}});
    CHECK(went.at("stopped_early") == true);
    CHECK(went.at("steps") > 10);
    CHECK(went.at("why") == "two bodies have met: the simulation stops where they touch");
    const Json& impact = went.at("impact");
    REQUIRE(impact.is_object());
    CHECK(impact.at("first") == "a");
    CHECK(impact.at("second") == "b");
    CHECK(impact.at("time") == driven.session.simulation().time());
    CHECK_THAT(impact.at("distance").get<double>(), WithinRel(200.0e3, 1e-3));
    CHECK(impact.at("in_words") ==
          stf::view::describe(*driven.session.simulation().impact(), driven.session.simulation().scenario()));
    CHECK(driven.call("state").at("impact") == impact);
    // No further; and a step too long for the system is said to be that.
    CHECK(driven.call("simulation_step").at("steps") == 0);
    driven.call("scenario_load", {{"key", "earth-moon"}});
    driven.call("simulation_set", {{"step", 1.0e24}});
    const Json stuck = driven.call("simulation_step", {{"steps", 3}});
    CHECK(stuck.at("steps") == 0);
    CHECK(stuck.at("stopped_early") == true);
    CHECK(stuck.at("impact").is_null());
    CHECK_THAT(stuck.at("why").get<std::string>(), ContainsSubstring("too long for this system"));
}

TEST_CASE("the recorded past is had by command, quantity by quantity", "[control][commands]") {
    Driven driven("sun-earth-moon");
    driven.call("simulation_step", {{"steps", 50}});
    const stf::Simulation& simulation = driven.session.simulation();
    const stf::History& recorded = simulation.history();
    REQUIRE(recorded.size() >= 2);

    const Json got = driven.call("history", {{"series",
                                              {{{"quantity", "distance"}, {"body", "moon"}, {"from", "earth"}},
                                               {{"quantity", "clock_slowing"}, {"body", 1}},
                                               {{"quantity", "speed"}, {"body", "earth"}, {"from", "earth"}}}}});
    REQUIRE(got.at("time").size() == recorded.size());
    CHECK(got["time"][0] == recorded.time(0));
    CHECK(got["time"].back() == simulation.time());
    REQUIRE(got.at("series").size() == 3);
    const Json& distance = got["series"][0];
    CHECK(distance.at("quantity") == "distance");
    CHECK(distance.at("body") == "moon");
    CHECK(distance.at("from") == "earth");
    CHECK(distance.at("unit") == "m");
    std::vector<double> expected;
    stf::view::quantity_series(recorded, simulation.gm(), stf::view::TrailColor::distance, 2, 1, expected);
    REQUIRE(distance.at("values").size() == expected.size());
    for (std::size_t k = 0; k < expected.size(); ++k) {
        CHECK(distance["values"][k] == expected[k]);
    }
    // A quantity measured from nothing says so; one of a body from itself is not there.
    CHECK(got["series"][1].at("from").is_null());
    CHECK(got["series"][1].at("unit") == "");
    CHECK(got["series"][1]["values"][0].get<double>() > 0.0);
    CHECK(got["series"][2]["values"][0].is_null());

    // Every tenth instant, and the newest.
    const Json brief = driven.call(
        "history", {{"series", {{{"quantity", "distance"}, {"body", "moon"}, {"from", "earth"}}}}, {"every", 10}});
    CHECK(brief.at("time").size() == (recorded.size() + 9) / 10 + ((recorded.size() - 1) % 10 != 0 ? 1 : 0));
    CHECK(brief["time"][1] == recorded.time(10));
    CHECK(brief["time"].back() == simulation.time());
    CHECK(brief["series"][0]["values"].back() == expected.back());

    CHECK(driven.fails("history", {{"series", {{{"quantity", "body"}, {"body", "moon"}}}}}).kind ==
          Failure::Kind::bad_arguments); // a colour, not a quantity
    CHECK(driven.fails("history", {{"series", {{{"quantity", "distance"}, {"body", "pluto"}}}}}).kind ==
          Failure::Kind::refused);
    CHECK(driven.fails("history", {{"series", Json::array()}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("history").kind == Failure::Kind::bad_arguments);
}
