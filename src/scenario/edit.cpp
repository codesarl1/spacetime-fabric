// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

module stf.scenario;

import stf.core;
import stf.dynamics;

// Changing a scenario: "what if". Every function here leaves a scenario that can be simulated:
// the three lists that describe its bodies (bodies, gm, state) stay in step.

namespace stf {

namespace {

constexpr std::string_view changed_mark = ", changed";

void move(Scenario& scenario, std::size_t body, const Vec3& by, const Vec3& faster_by) {
    scenario.state.position.set(body, scenario.state.position[body] + by);
    scenario.state.velocity.set(body, scenario.state.velocity[body] + faster_by);
}

} // namespace

Scenario continued(const Scenario& scenario, const State& now, double elapsed) {
    Scenario next = scenario;
    next.state = now;
    next.epoch_jd_tdb = scenario.epoch_jd_tdb + elapsed / constants::day;
    if (!next.name.ends_with(changed_mark)) {
        next.name += changed_mark;
    }
    return next;
}

RelativeState relative_state(const Scenario& scenario, std::size_t body, std::size_t around) {
    return {.position = scenario.state.position[body] - scenario.state.position[around],
            .velocity = scenario.state.velocity[body] - scenario.state.velocity[around]};
}

std::vector<std::size_t> satellites(const Scenario& scenario, std::size_t body, std::size_t around) {
    std::vector<std::size_t> found;
    if (body == around || !(scenario.gm[body] > 0.0) || !(scenario.gm[body] < scenario.gm[around])) {
        return found; // only the lighter of two has a neighbourhood of its own
    }
    const double apart = (scenario.state.position[body] - scenario.state.position[around]).norm();
    const double reach = apart * std::cbrt(scenario.gm[body] / (3.0 * scenario.gm[around]));
    for (std::size_t other = 0; other < scenario.gm.size(); ++other) {
        if (other == body || other == around || !(scenario.gm[other] < scenario.gm[body])) {
            continue;
        }
        if ((scenario.state.position[other] - scenario.state.position[body]).norm() < reach) {
            found.push_back(other);
        }
    }
    return found;
}

std::size_t primary_of(const Scenario& scenario, std::size_t body) {
    const std::size_t count = scenario.gm.size();
    std::size_t heaviest = 0;
    for (std::size_t other = 1; other < count; ++other) {
        if (scenario.gm[other] > scenario.gm[heaviest]) {
            heaviest = other;
        }
    }
    std::size_t found = body;
    if (body != heaviest) {
        found = heaviest;
        for (std::size_t candidate = 0; candidate < count; ++candidate) {
            if (candidate == body || candidate == heaviest || !(scenario.gm[candidate] < scenario.gm[found])) {
                continue;
            }
            const std::vector<std::size_t> held = satellites(scenario, candidate, heaviest);
            if (std::ranges::find(held, body) != held.end()) {
                found = candidate;
            }
        }
        return found;
    }
    double strongest = -1.0;
    for (std::size_t other = 0; other < count; ++other) {
        if (other == body) {
            continue;
        }
        const double pull =
            scenario.gm[other] / (scenario.state.position[other] - scenario.state.position[body]).squaredNorm();
        if (pull > strongest) {
            strongest = pull;
            found = other;
        }
    }
    return found;
}

void set_relative_state(Scenario& scenario, std::size_t body, std::size_t around, const RelativeState& relative) {
    if (body == around) {
        return;
    }
    const RelativeState before = relative_state(scenario, body, around);
    const Vec3 by = relative.position - before.position;
    const Vec3 faster_by = relative.velocity - before.velocity;

    // Each of the two goes with its satellites, as one thing; the two things share the change
    // in inverse proportion to their masses, which leaves their common centre of mass alone.
    std::vector<std::size_t> with_body = satellites(scenario, body, around);
    std::vector<std::size_t> with_other = satellites(scenario, around, body);
    with_body.push_back(body);
    with_other.push_back(around);
    const auto mass = [&](const std::vector<std::size_t>& group) {
        double sum = 0.0;
        for (const std::size_t member : group) {
            sum += scenario.gm[member];
        }
        return sum;
    };
    const double both = mass(with_body) + mass(with_other);
    const double share = both > 0.0 ? mass(with_other) / both : 1.0; // of the change, taken by the body
    for (const std::size_t member : with_body) {
        move(scenario, member, share * by, share * faster_by);
    }
    for (const std::size_t member : with_other) {
        move(scenario, member, -(1.0 - share) * by, -(1.0 - share) * faster_by);
    }
}

void scale_relative_velocity(Scenario& scenario, std::size_t body, std::size_t around, double factor) {
    RelativeState relative = relative_state(scenario, body, around);
    relative.velocity *= factor;
    set_relative_state(scenario, body, around, relative);
}

void set_gm(Scenario& scenario, std::size_t body, double gm) {
    scenario.gm[body] = gm;
    scenario.bodies[body].gm = gm;
    if (scenario.bodies[body].kind == BodyKind::black_hole) {
        scenario.bodies[body].radius = horizon_radius(gm);
    }
}

bool reserved_body_key(std::string_view key) noexcept {
    return key == "barycentre" || key == "barycenter" || key == "every";
}

std::size_t add_body(Scenario& scenario, BodyInfo body, const RelativeState& relative,
                     std::optional<std::size_t> around) {
    // A key of its own: the one given as it reads back from text, or that with the first
    // number that makes it differ.
    for (char& character : body.key) {
        if (character == '\n' || character == '\r' || character == '#') {
            character = ' ';
        }
    }
    const std::size_t first = body.key.find_first_not_of(" \t");
    body.key = first == std::string::npos ? std::string()
                                          : body.key.substr(first, body.key.find_last_not_of(" \t") - first + 1);
    const auto taken = [&](const std::string& key) {
        return reserved_body_key(key) ||
               std::ranges::any_of(scenario.bodies, [&](const BodyInfo& other) { return other.key == key; });
    };
    if (body.key.empty()) {
        body.key = "body";
    }
    const std::string wanted = body.key;
    for (int number = 2; taken(body.key); ++number) {
        body.key = std::format("{}-{}", wanted, number);
    }

    Vec3 position = relative.position;
    Vec3 velocity = relative.velocity;
    if (around && *around < scenario.gm.size()) {
        position += scenario.state.position[*around];
        velocity += scenario.state.velocity[*around];
    }
    scenario.gm.push_back(body.gm);
    scenario.bodies.push_back(std::move(body));
    scenario.state.add(position, velocity);
    return scenario.gm.size() - 1;
}

void remove_body(Scenario& scenario, std::size_t body) {
    if (body >= scenario.gm.size()) {
        return;
    }
    const auto at = static_cast<std::ptrdiff_t>(body);
    scenario.bodies.erase(scenario.bodies.begin() + at);
    scenario.gm.erase(scenario.gm.begin() + at);
    State rest;
    for (std::size_t i = 0; i < scenario.state.size(); ++i) {
        if (i != body) {
            rest.add(scenario.state.position[i], scenario.state.velocity[i]);
        }
    }
    scenario.state = std::move(rest);
    // The first view: of those of its bodies that are left, or of all if that is no longer a pair.
    if (body < scenario.framed) {
        --scenario.framed;
    }
    if (scenario.framed < 2) {
        scenario.framed = 0;
    }
}

} // namespace stf
