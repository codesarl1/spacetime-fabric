// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands that change the bodies, and what a body would do.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

module stf.control;

import :commands;
import :detail;
import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

namespace stf::control::detail {

namespace {

// Where a body is to be, from what was given: as it is, or counted from another body.
RelativeState from_arguments(const Simulation& simulation, const Json& arguments, const RelativeState& present) {
    RelativeState wanted = present;
    Vec3 origin = Vec3::Zero();
    Vec3 origin_velocity = Vec3::Zero();
    if (const auto relative = arguments.find("relative_to"); relative != arguments.end()) {
        const std::size_t other = body_of(simulation, *relative);
        origin = simulation.state().position[other];
        origin_velocity = simulation.state().velocity[other];
    }
    if (const auto position = arguments.find("position"); position != arguments.end()) {
        wanted.position = origin + vector_of(*position);
    }
    if (const auto velocity = arguments.find("velocity"); velocity != arguments.end()) {
        wanted.velocity = origin_velocity + vector_of(*velocity);
    }
    return wanted;
}

} // namespace

Json body_set(Host& host, const Json& arguments) {
    view::Session& session = *host.session;
    const Simulation& simulation = session.simulation();
    const std::size_t body = body_of(simulation, arguments["body"]);
    if (!arguments.contains("position") && !arguments.contains("velocity") && !arguments.contains("gm")) {
        refuse("nothing to set was given: position, velocity or gm");
    }
    Scenario scenario = as_it_is(simulation);
    const RelativeState wanted =
        from_arguments(simulation, arguments,
                       {.position = simulation.state().position[body], .velocity = simulation.state().velocity[body]});
    scenario.state.position.set(body, wanted.position);
    scenario.state.velocity.set(body, wanted.velocity);
    if (const auto gm = arguments.find("gm"); gm != arguments.end()) {
        set_gm(scenario, body, gm->get<double>());
    }
    session.change(std::move(scenario));
    return outcome_of(session);
}

Json body_change(Host& host, const Json& arguments) {
    view::Session& session = *host.session;
    const Simulation& simulation = session.simulation();
    if (simulation.body_count() < 2) {
        refuse("a body's speed and distance are counted from another body, and there is only one");
    }
    view::BodyChange change;
    const std::size_t body = body_of(simulation, arguments["body"]);
    const std::size_t around = arguments.contains("around") ? body_of(simulation, arguments["around"])
                                                            : primary_of(simulation.scenario(), body);
    if (around == body) {
        refuse("a body's speed and distance are counted from another body, not from itself");
    }
    change.body = static_cast<int>(body);
    change.around = static_cast<int>(around);
    change.speed = arguments.value("speed", 1.0);
    change.distance = arguments.value("distance", 1.0);
    change.mass = arguments.value("mass", 1.0);
    if (!change.changes()) {
        refuse("nothing to change was given: speed, distance or mass, as multiples of what they are");
    }
    if (!view::apply(session, change)) {
        refuse("that change cannot be made to this system");
    }
    Json result = outcome_of(session);
    result["around"] = session.simulation().bodies()[around].key;
    return result;
}

Json body_templates(Host&, const Json&) {
    Json list = Json::array();
    for (const view::BodyTemplate& one : view::body_templates()) {
        list.push_back({{"like", one.name},
                        {"note", one.note},
                        {"kind", word_of(kinds, one.kind)},
                        {"gm", one.gm},
                        {"radius", one.radius}});
    }
    return {{"templates", std::move(list)}};
}

Json body_add(Host& host, const Json& arguments) {
    view::Session& session = *host.session;
    const Simulation& simulation = session.simulation();
    const std::size_t count = simulation.body_count();
    // With a template the name may be left to it; a key may always be left to the name.
    if (const auto name = arguments.find("name"); name != arguments.end()) {
        one_line(name->get<std::string_view>(), "the name");
    }
    if (const auto key = arguments.find("key"); key != arguments.end()) {
        one_line(key->get<std::string_view>(), "the key");
        // Those words name the centre of mass, or all the bodies, wherever a body can be named.
        if (reserved_body_key(key->get<std::string_view>())) {
            refuse(std::format("\"{}\" names {}: a body needs another key", key->get<std::string_view>(),
                               key->get<std::string_view>() == "every" ? "all the bodies"
                                                                       : "the centre of mass of all the bodies"));
        }
    }
    if (const auto like = arguments.find("like"); like != arguments.end()) {
        // One of the kinds on offer, on a circle around a body: what "Add a body" does.
        for (const std::string_view other :
             {"gm", "radius", "kind", "color", "position", "velocity", "relative_to", "key"}) {
            if (arguments.contains(other)) {
                refuse(std::format(
                    "a body like one of the templates is put on a circle around another (around, distance, bearing): "
                    "'{}' goes with a body given by its own numbers, without 'like'",
                    other));
            }
        }
        if (!arguments.contains("around")) {
            refuse("a body like one of the templates goes around another: say which (around)");
        }
        const std::span<const view::BodyTemplate> templates = view::body_templates();
        view::NewBody body;
        body.kind = templates.size();
        std::string names;
        for (std::size_t i = 0; i < templates.size(); ++i) {
            if (templates[i].name == like->get<std::string_view>()) {
                body.kind = i;
            }
            names += std::format("{}\"{}\"", names.empty() ? "" : ", ", templates[i].name);
        }
        if (body.kind == templates.size()) {
            refuse(std::format("there is no template {}: there are {}", like->dump(), names));
        }
        body.name = arguments.value("name", std::string());
        const std::size_t around = body_of(simulation, arguments["around"]);
        body.around = static_cast<int>(around);
        body.distance = arguments.value("distance", view::suggest_distance(simulation.scenario(), around));
        body.bearing = arguments.value("bearing", 0.0);
        if (!view::add(session, body)) {
            refuse("that body cannot be put there: it would be inside another, or the place is none");
        }
    } else {
        for (const std::string_view needed : {"name", "gm", "position", "velocity"}) {
            if (!arguments.contains(needed)) {
                refuse(std::format(
                    "a body given by its own numbers needs name, gm, position and velocity: '{}' is missing "
                    "(or say 'like' for one of the templates)",
                    needed));
            }
        }
        for (const std::string_view other : {"around", "distance", "bearing"}) {
            if (arguments.contains(other)) {
                refuse(std::format(
                    "'{}' goes with 'like'; a body given by its own numbers is placed by position and velocity "
                    "(counted from another body with relative_to)",
                    other));
            }
        }
        BodyInfo info;
        info.name = arguments["name"].get<std::string>();
        // "My pulsar" gives "my-pulsar".
        info.key = arguments.contains("key") ? arguments["key"].get<std::string>() : scenario_file_stem(info.name);
        info.kind = arguments.contains("kind") ? choice_of(kinds, arguments["kind"]) : BodyKind::ordinary;
        info.gm = arguments["gm"].get<double>();
        const double radius = arguments.value("radius", 0.0);
        info.radius = info.kind == BodyKind::black_hole && radius == 0.0 ? horizon_radius(info.gm) : radius;
        info.color = {0.8F, 0.8F, 0.8F};
        if (const auto color = arguments.find("color"); color != arguments.end()) {
            info.color = {(*color)[0].get<float>(), (*color)[1].get<float>(), (*color)[2].get<float>()};
        }
        Scenario scenario = as_it_is(simulation);
        add_body(scenario, info, from_arguments(simulation, arguments, {}));
        session.change(std::move(scenario));
    }
    Json result = outcome_of(session);
    if (session.simulation().body_count() == count + 1) {
        result["added"] = session.simulation().bodies()[count].key;
        result["number"] = count;
    }
    return result;
}

Json body_remove(Host& host, const Json& arguments) {
    view::Session& session = *host.session;
    const std::size_t body = body_of(session.simulation(), arguments["body"]);
    const std::string key = session.simulation().bodies()[body].key;
    if (!view::remove(session, body)) {
        refuse("the last body cannot be taken out: a system has at least one");
    }
    Json result = outcome_of(session);
    result["removed"] = key;
    return result;
}

Json forecast(Host& host, const Json& arguments) {
    const Simulation& simulation = host.session->simulation();
    if (simulation.body_count() < 2) {
        refuse("what a body does is told of it and another, and there is only one");
    }
    const std::size_t body = body_of(simulation, arguments["body"]);
    const Scenario scenario = as_it_is(simulation);
    const std::size_t around =
        arguments.contains("around") ? body_of(simulation, arguments["around"]) : primary_of(scenario, body);
    if (around == body) {
        refuse("what a body does is told of it and another, not of it and itself");
    }
    const view::Forecast told = view::forecast(scenario, body, around);
    return {{"body", simulation.bodies()[body].key},
            {"around", simulation.bodies()[around].key},
            {"fate", word_of(fates, told.fate)},
            {"in_words", view::describe(told, scenario, body, around)},
            {"distance", told.distance},
            {"speed", told.speed},
            {"circular_speed", told.circular_speed},
            {"escape_speed", told.escape_speed},
            {"touching", told.touching},
            {"nearest", told.nearest},
            {"farthest", number_or_null(told.farthest)},
            {"period", number_or_null(told.period)},
            {"until_impact", told.until_impact ? Json(*told.until_impact) : Json(nullptr)}};
}

} // namespace stf::control::detail
