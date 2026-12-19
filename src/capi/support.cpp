// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the files of the C interface share (internal.hpp): the checks, the copies between C
// arrays and the engine's own, and the reason of the last failure.

#include "internal.hpp"

#include <Eigen/Core>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;

using stf::Vec3;
using namespace stf::capi;

namespace stf::capi {

static_assert(sizeof(Vec3) == 3 * sizeof(double), "a vector is three numbers, one after the other");

// The reason of the last failure, on each thread.
std::string& last_error() {
    thread_local std::string reason;
    return reason;
}

const stf::Simulation* engine(const stf_simulation* simulation) {
    if (simulation == nullptr || !simulation->simulation) {
        last_error() = "no simulation was given (a null pointer)";
        return nullptr;
    }
    return simulation->simulation.get();
}

stf::Simulation* engine(stf_simulation* simulation) {
    if (simulation == nullptr || !simulation->simulation) {
        last_error() = "no simulation was given (a null pointer)";
        return nullptr;
    }
    return simulation->simulation.get();
}

bool has_body(const stf::Simulation& simulation, std::size_t body) {
    if (body >= simulation.body_count()) {
        last_error() = std::format("there is no body {}: the simulation has {}", body, simulation.body_count());
        return false;
    }
    return true;
}

bool finite(const double* three) {
    return std::isfinite(three[0]) && std::isfinite(three[1]) && std::isfinite(three[2]);
}

Vec3 vector(const double* three) {
    return {three[0], three[1], three[2]};
}

void write(double* three, const Vec3& value) {
    three[0] = value.x();
    three[1] = value.y();
    three[2] = value.z();
}

std::vector<double> radii_of(const stf::Scenario& scenario) {
    std::vector<double> radii;
    radii.reserve(scenario.bodies.size());
    for (const stf::BodyInfo& body : scenario.bodies) {
        radii.push_back(body.radius);
    }
    return radii;
}

// The scenario that goes on from where the simulation is, with the step it is set to.
stf::Scenario as_it_is(const stf::Simulation& simulation) {
    stf::Scenario scenario = stf::continued(simulation.scenario(), simulation.state(), simulation.time());
    scenario.suggested_step = simulation.step_size();
    return scenario;
}

std::filesystem::path utf8_path(const char* path) {
    const std::string_view text(path);
    // As UTF-8 on every system: a narrow string would be read in Windows' code page.
    return {std::u8string(text.begin(), text.end())};
}

} // namespace stf::capi
