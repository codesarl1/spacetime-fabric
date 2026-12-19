// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The engine in plain C (include/stf/stf.h): each function a thin layer over the modules.
// Nothing is computed here that the modules do not compute; what is here is the checking of
// what comes in, the copying between C arrays and the engine's own, and the catching of
// whatever is thrown, since nothing may be thrown through C.
//
// What the files of the C interface share: the objects a caller holds a pointer to, and the
// helpers that check what comes in and catch what is thrown. Private to the library.
//
// This header imports the engine's modules: it is for the library's own source files.
#pragma once

#include "stf/stf.h"

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;

// What the caller holds a pointer to.
struct stf_simulation {
    std::unique_ptr<stf::Simulation> simulation;
    std::vector<double> radii;       // of the bodies, as the field wants them
    double before = 0.0;             // [s] that passed before the system was last changed
    std::int64_t steps_before = 0;   // and the steps taken until then
    std::vector<double> lags_before; // [s] each body's clock had lost by then (none: nothing)
};

struct stf_shells {
    stf::LevelSurfaces surfaces;
};

namespace stf::capi {

// The reason of the last failure on this thread: what stf_last_error() gives.
std::string& last_error();

// Runs what a function of the interface does. Whatever is thrown becomes the reason of a
// failure, and `failed` what the function returns.
template <typename Result, typename Body>
Result guarded(Result failed, Body&& body) noexcept {
    try {
        last_error().clear();
        return std::forward<Body>(body)();
    } catch (const std::exception& error) {
        try {
            last_error() = error.what();
        } catch (...) { // NOLINT(bugprone-empty-catch): no memory even for the reason
        }
    } catch (...) {
        try {
            last_error() = "something went wrong that has no description";
        } catch (...) { // NOLINT(bugprone-empty-catch)
        }
    }
    return failed;
}

// A failure with its reason: returns `failed`.
template <typename Result>
Result fail(Result failed, std::string why) {
    last_error() = std::move(why);
    return failed;
}

const stf::Simulation* engine(const stf_simulation* simulation);

stf::Simulation* engine(stf_simulation* simulation);

bool has_body(const stf::Simulation& simulation, std::size_t body);

bool finite(const double* three);

Vec3 vector(const double* three);

void write(double* three, const Vec3& value);

std::vector<double> radii_of(const stf::Scenario& scenario);

// The scenario that goes on from where the simulation is, with the step it is set to.
stf::Scenario as_it_is(const stf::Simulation& simulation);

// A file named in UTF-8, as the interface takes names.
std::filesystem::path utf8_path(const char* path);

// Changes the system as it is now and goes on from there, with everything else as it was
// set. `edit` is given the scenario to change and says whether it could.
template <typename Edit>
bool change(stf_simulation& held, Edit&& edit) {
    const stf::Simulation& old = *held.simulation;
    stf::Scenario scenario = as_it_is(old);
    if (!std::forward<Edit>(edit)(scenario)) {
        return false;
    }
    const stf::SimulationOptions options = {.model = old.model(),
                                            .ppn = old.ppn(),
                                            .effects = old.effects(),
                                            .step = old.step_size(),
                                            .step_resolution = old.step_resolution(),
                                            .history_capacity = old.history().capacity(),
                                            .history_stride = old.history_stride()};
    std::vector<double> radii = radii_of(scenario);
    // Each clock goes on from what it had lost, found by its body's key (a body put in starts
    // at nothing).
    std::vector<double> lags(scenario.bodies.size(), 0.0);
    const std::span<const double> lost = old.clock_lags();
    for (std::size_t body = 0; body < lags.size(); ++body) {
        for (std::size_t was = 0; was < old.body_count(); ++was) {
            if (old.bodies()[was].key == scenario.bodies[body].key) {
                lags[body] = lost[was] + (was < held.lags_before.size() ? held.lags_before[was] : 0.0);
                break;
            }
        }
    }
    auto next = std::make_unique<stf::Simulation>(std::move(scenario), options);
    held.before += old.time();
    held.steps_before += old.steps_taken();
    held.lags_before = std::move(lags);
    held.radii = std::move(radii);
    held.simulation = std::move(next);
    return true;
}

} // namespace stf::capi
