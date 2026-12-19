// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: a simulation, its bodies, where they are, its steps, its law of gravity,
// what it conserves, its clocks, and changes to the system.

#include "internal.hpp"

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;

using stf::Vec3;
using namespace stf::capi;

namespace {

// A text for the caller to keep, to be given back with stf_free().
char* copy_out(std::string_view text) {
    auto* copy = static_cast<char*>(std::malloc(text.size() + 1));
    if (copy == nullptr) {
        return fail<char*>(nullptr, "out of memory");
    }
    std::memcpy(copy, text.data(), text.size());
    copy[text.size()] = '\0';
    return copy;
}

stf_simulation* started(stf::Scenario scenario) {
    auto result = std::make_unique<stf_simulation>();
    result->radii = radii_of(scenario);
    result->simulation = std::make_unique<stf::Simulation>(std::move(scenario));
    return result.release();
}

std::optional<stf::BodyKind> kind_of(int kind) {
    switch (kind) {
    case STF_BODY_ORDINARY:
        return stf::BodyKind::ordinary;
    case STF_BODY_STAR:
        return stf::BodyKind::star;
    case STF_BODY_WHITE_DWARF:
        return stf::BodyKind::white_dwarf;
    case STF_BODY_NEUTRON_STAR:
        return stf::BodyKind::neutron_star;
    case STF_BODY_BLACK_HOLE:
        return stf::BodyKind::black_hole;
    case STF_BODY_SPACECRAFT:
        return stf::BodyKind::spacecraft;
    default:
        return std::nullopt;
    }
}

int number_of(stf::BodyKind kind) {
    switch (kind) {
    case stf::BodyKind::ordinary:
        return STF_BODY_ORDINARY;
    case stf::BodyKind::star:
        return STF_BODY_STAR;
    case stf::BodyKind::white_dwarf:
        return STF_BODY_WHITE_DWARF;
    case stf::BodyKind::neutron_star:
        return STF_BODY_NEUTRON_STAR;
    case stf::BodyKind::black_hole:
        return STF_BODY_BLACK_HOLE;
    case stf::BodyKind::spacecraft:
        return STF_BODY_SPACECRAFT;
    }
    return -1;
}

// The effect of a key, if this build has it; the reason why not left behind if not.
std::optional<stf::Effect> built_effect(const char* key) {
    if (key == nullptr) {
        return fail<std::optional<stf::Effect>>(std::nullopt, "no effect was named (a null pointer)");
    }
    const std::optional<stf::Effect> effect = stf::find_effect(key);
    if (!effect) {
        return fail<std::optional<stf::Effect>>(std::nullopt, std::format("there is no effect '{}'", key));
    }
    if (!stf::built(*effect)) {
        return fail<std::optional<stf::Effect>>(
            std::nullopt, std::format("this build does not have the effect '{}' (the CMake option STF_EFFECTS)", key));
    }
    return effect;
}

} // namespace

extern "C" {

// --- A simulation -----------------------------------------------------------------------------

stf_simulation* stf_simulation_create(const char* scenario_key) {
    return guarded<stf_simulation*>(nullptr, [&]() -> stf_simulation* {
        if (scenario_key == nullptr) {
            return fail<stf_simulation*>(nullptr, "no scenario was named (a null pointer)");
        }
        auto scenario = stf::make_scenario(scenario_key);
        if (!scenario) {
            return fail<stf_simulation*>(nullptr, scenario.error());
        }
        return started(std::move(*scenario));
    });
}

stf_simulation* stf_simulation_create_from_text(const char* scenario_text) {
    return guarded<stf_simulation*>(nullptr, [&]() -> stf_simulation* {
        if (scenario_text == nullptr) {
            return fail<stf_simulation*>(nullptr, "no text was given (a null pointer)");
        }
        auto scenario = stf::parse_scenario(scenario_text);
        if (!scenario) {
            return fail<stf_simulation*>(nullptr, scenario.error());
        }
        return started(std::move(*scenario));
    });
}

stf_simulation* stf_simulation_create_from_file(const char* path) {
    return guarded<stf_simulation*>(nullptr, [&]() -> stf_simulation* {
        if (path == nullptr) {
            return fail<stf_simulation*>(nullptr, "no file was named (a null pointer)");
        }
        auto scenario = stf::read_scenario_file(utf8_path(path));
        if (!scenario) {
            return fail<stf_simulation*>(nullptr, scenario.error());
        }
        return started(std::move(*scenario));
    });
}

void stf_simulation_destroy(stf_simulation* simulation) {
    delete simulation;
}

char* stf_simulation_scenario_text(const stf_simulation* simulation) {
    return guarded<char*>(nullptr, [&]() -> char* {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? copy_out(stf::format_scenario(as_it_is(*held))) : nullptr;
    });
}

int stf_simulation_save(const stf_simulation* simulation, const char* path) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        if (path == nullptr) {
            return fail(0, "no file was named (a null pointer)");
        }
        const auto written = stf::write_scenario_file(as_it_is(*held), utf8_path(path));
        return written ? 1 : fail(0, written.error());
    });
}

const char* stf_simulation_name(const stf_simulation* simulation) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? held->scenario().name.c_str() : nullptr;
    });
}

// --- The bodies -------------------------------------------------------------------------------

size_t stf_body_count(const stf_simulation* simulation) {
    return guarded<std::size_t>(0, [&]() -> std::size_t {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? held->body_count() : 0;
    });
}

const char* stf_body_key(const stf_simulation* simulation, size_t body) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr && has_body(*held, body) ? held->bodies()[body].key.c_str() : nullptr;
    });
}

const char* stf_body_name(const stf_simulation* simulation, size_t body) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr && has_body(*held, body) ? held->bodies()[body].name.c_str() : nullptr;
    });
}

double stf_body_gm(const stf_simulation* simulation, size_t body) {
    return guarded(0.0, [&] {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr && has_body(*held, body) ? held->gm()[body] : 0.0;
    });
}

double stf_body_radius(const stf_simulation* simulation, size_t body) {
    return guarded(0.0, [&] {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr && has_body(*held, body) ? held->bodies()[body].radius : 0.0;
    });
}

int stf_body_kind_of(const stf_simulation* simulation, size_t body) {
    return guarded(-1, [&] {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr && has_body(*held, body) ? number_of(held->bodies()[body].kind) : -1;
    });
}

int stf_body_find(const stf_simulation* simulation, const char* key) {
    return guarded(-1, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return -1;
        }
        if (key == nullptr) {
            return fail(-1, "no key was given (a null pointer)");
        }
        const std::string_view wanted = key;
        for (std::size_t body = 0; body < held->body_count(); ++body) {
            if (held->bodies()[body].key == wanted) {
                return static_cast<int>(body);
            }
        }
        return fail(-1, std::format("the simulation has no body with the key '{}'", wanted));
    });
}

// --- Where things are -------------------------------------------------------------------------

double stf_time(const stf_simulation* simulation) {
    return guarded(0.0, [&] {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? simulation->before + held->time() : 0.0;
    });
}

double stf_julian_date(const stf_simulation* simulation) {
    return guarded(0.0, [&] {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? held->julian_date() : 0.0;
    });
}

size_t stf_state(const stf_simulation* simulation, double* positions, double* velocities, size_t capacity) {
    return guarded<std::size_t>(0, [&]() -> std::size_t {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        const std::size_t count = held->body_count();
        if (capacity < count) {
            return count;
        }
        const stf::State& state = held->state();
        for (std::size_t body = 0; body < count; ++body) {
            if (positions != nullptr) {
                write(positions + 3 * body, state.position[body]);
            }
            if (velocities != nullptr) {
                write(velocities + 3 * body, state.velocity[body]);
            }
        }
        return count;
    });
}

int stf_state_between_steps(const stf_simulation* simulation, double time, double* positions, double* velocities,
                            size_t capacity) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        const std::size_t count = held->body_count();
        if (capacity < count) {
            return fail(0, std::format("room for {} bodies was given, and the simulation has {}", capacity, count));
        }
        const double local = time - simulation->before;
        const double from = std::min(held->previous_time(), held->time());
        const double to = std::max(held->previous_time(), held->time());
        if (!(local >= from && local <= to)) {
            return fail(0, std::format("the time {} s is not between the latest two steps, which are at {} s and {} s",
                                       time, simulation->before + from, simulation->before + to));
        }
        stf::State state(count);
        held->interpolate(local, state);
        for (std::size_t body = 0; body < count; ++body) {
            if (positions != nullptr) {
                write(positions + 3 * body, state.position[body]);
            }
            if (velocities != nullptr) {
                write(velocities + 3 * body, state.velocity[body]);
            }
        }
        return 1;
    });
}

// --- Moving on --------------------------------------------------------------------------------

double stf_step_size(const stf_simulation* simulation) {
    return guarded(0.0, [&] {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? held->step_size() : 0.0;
    });
}

int stf_set_step_size(stf_simulation* simulation, double seconds) {
    return guarded(0, [&] {
        stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        if (!(seconds > 0.0) || !std::isfinite(seconds)) {
            return fail(0, std::format("a step has to be longer than zero seconds; {} was given", seconds));
        }
        held->set_step_size(seconds);
        return 1;
    });
}

int64_t stf_step(stf_simulation* simulation, int64_t count, int direction) {
    return guarded<std::int64_t>(0, [&]() -> std::int64_t {
        stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        if (direction != 1 && direction != -1) {
            return fail<std::int64_t>(
                0, std::format("the direction is 1 (forwards) or -1 (backwards); {} was given", direction));
        }
        std::int64_t taken = 0;
        while (taken < count) {
            if (!held->step(direction).converged) {
                last_error() = held->impact().has_value() ? "two bodies have met: the simulation stops where they touch"
                                                          : "the step did not converge: it is too long for this system";
                break;
            }
            ++taken;
        }
        return taken;
    });
}

int64_t stf_steps_taken(const stf_simulation* simulation) {
    return guarded<std::int64_t>(0, [&]() -> std::int64_t {
        const stf::Simulation* held = engine(simulation);
        return held != nullptr ? simulation->steps_before + held->steps_taken() : 0;
    });
}

int stf_impact(const stf_simulation* simulation, size_t* first, size_t* second, double* time, double* distance) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr || !held->impact().has_value()) {
            return 0;
        }
        const stf::Impact& impact = *held->impact();
        if (first != nullptr) {
            *first = impact.first;
        }
        if (second != nullptr) {
            *second = impact.second;
        }
        if (time != nullptr) {
            *time = simulation->before + impact.time;
        }
        if (distance != nullptr) {
            *distance = impact.distance;
        }
        return 1;
    });
}

void stf_reset(stf_simulation* simulation) {
    guarded(0, [&] {
        if (stf::Simulation* held = engine(simulation)) {
            held->reset();
        }
        return 0;
    });
}

// --- The law of gravity -----------------------------------------------------------------------

int stf_model(const stf_simulation* simulation) {
    return guarded(-1, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return -1;
        }
        return held->model() == stf::GravityModel::newtonian ? int{STF_NEWTON} : int{STF_RELATIVITY};
    });
}

int stf_set_model(stf_simulation* simulation, int model) {
    return guarded(0, [&] {
        stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        if (model != STF_NEWTON && model != STF_RELATIVITY) {
            return fail(0,
                        std::format("the law of gravity is STF_NEWTON (0) or STF_RELATIVITY (1); {} was given", model));
        }
        held->set_model(model == STF_NEWTON ? stf::GravityModel::newtonian : stf::GravityModel::relativistic);
        return 1;
    });
}

int stf_effect(const stf_simulation* simulation, const char* key) {
    return guarded(-1, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return -1;
        }
        const std::optional<stf::Effect> effect = built_effect(key);
        return effect ? int{held->effects().has(*effect)} : -1;
    });
}

int stf_effect_acting(const stf_simulation* simulation, const char* key) {
    return guarded(-1, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return -1;
        }
        const std::optional<stf::Effect> effect = built_effect(key);
        return effect ? int{held->acting(*effect)} : -1;
    });
}

int stf_set_effect(stf_simulation* simulation, const char* key, int on) {
    return guarded(0, [&] {
        stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        const std::optional<stf::Effect> effect = built_effect(key);
        if (!effect) {
            return 0;
        }
        stf::Effects effects = held->effects();
        effects.set(*effect, on != 0);
        held->set_effects(effects);
        return 1;
    });
}

void stf_ppn(const stf_simulation* simulation, double* beta, double* gamma) {
    guarded(0, [&] {
        if (const stf::Simulation* held = engine(simulation)) {
            if (beta != nullptr) {
                *beta = held->ppn().beta;
            }
            if (gamma != nullptr) {
                *gamma = held->ppn().gamma;
            }
        }
        return 0;
    });
}

int stf_set_ppn(stf_simulation* simulation, double beta, double gamma) {
    return guarded(0, [&] {
        stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        if (!std::isfinite(beta) || !std::isfinite(gamma)) {
            return fail(0, "beta and gamma have to be numbers");
        }
        held->set_ppn({.beta = beta, .gamma = gamma});
        return 1;
    });
}

// --- What is conserved, and the clocks --------------------------------------------------------

int stf_conserved_now(const stf_simulation* simulation, stf_conserved* out) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        if (out == nullptr) {
            return fail(0, "nowhere to write the result was given (a null pointer)");
        }
        const stf::Diagnostics diagnostics = held->diagnostics();
        const stf::Invariants invariants = held->invariants();
        out->energy_error = diagnostics.energy_error;
        out->momentum_error = diagnostics.momentum_error;
        out->angular_momentum_error = diagnostics.angular_momentum_error;
        out->barycenter_drift = diagnostics.barycenter_drift;
        write(out->barycenter, invariants.barycenter());
        write(out->barycenter_velocity, invariants.barycenter_velocity());
        return 1;
    });
}

size_t stf_clocks(const stf_simulation* simulation, double* rates, double* lags, size_t capacity) {
    return guarded<std::size_t>(0, [&]() -> std::size_t {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        const std::size_t count = held->body_count();
        if (capacity < count) {
            return count;
        }
        const std::span<const double> rate = held->clock_rates();
        const std::span<const double> lag = held->clock_lags();
        for (std::size_t body = 0; body < count; ++body) {
            if (rates != nullptr) {
                rates[body] = body < rate.size() ? rate[body] : 0.0;
            }
            if (lags != nullptr) {
                const double before = body < simulation->lags_before.size() ? simulation->lags_before[body] : 0.0;
                lags[body] = before + (body < lag.size() ? lag[body] : 0.0);
            }
        }
        return count;
    });
}

// --- Changing the system ----------------------------------------------------------------------

int stf_set_body_state(stf_simulation* simulation, size_t body, const double position[3], const double velocity[3]) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr || !has_body(*held, body)) {
            return 0;
        }
        if ((position != nullptr && !finite(position)) || (velocity != nullptr && !finite(velocity))) {
            return fail(0, "a position and a velocity have to be three numbers each");
        }
        return change(*simulation,
                      [&](stf::Scenario& scenario) {
                          if (position != nullptr) {
                              scenario.state.position.set(body, vector(position));
                          }
                          if (velocity != nullptr) {
                              scenario.state.velocity.set(body, vector(velocity));
                          }
                          return true;
                      })
                   ? 1
                   : 0;
    });
}

int stf_set_body_gm(stf_simulation* simulation, size_t body, double gm) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr || !has_body(*held, body)) {
            return 0;
        }
        if (!(gm >= 0.0) || !std::isfinite(gm)) {
            return fail(0, std::format("a mass (as GM) is zero or more; {} was given", gm));
        }
        return change(*simulation,
                      [&](stf::Scenario& scenario) {
                          stf::set_gm(scenario, body, gm);
                          return true;
                      })
                   ? 1
                   : 0;
    });
}

int stf_add_body(stf_simulation* simulation, const stf_new_body* body, const double position[3],
                 const double velocity[3]) {
    return guarded(-1, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return -1;
        }
        if (body == nullptr || position == nullptr || velocity == nullptr) {
            return fail(-1, "a body, its position and its velocity have to be given (one is a null pointer)");
        }
        const std::optional<stf::BodyKind> kind = kind_of(body->kind);
        if (!kind) {
            return fail(-1, std::format("there is no kind of body {}: see enum stf_body_kind", body->kind));
        }
        if (!(body->gm >= 0.0) || !std::isfinite(body->gm)) {
            return fail(-1, std::format("a mass (as GM) is zero or more; {} was given", body->gm));
        }
        if (!(body->radius >= 0.0) || !std::isfinite(body->radius)) {
            return fail(-1, std::format("a radius is zero or more; {} was given", body->radius));
        }
        if (!finite(position) || !finite(velocity)) {
            return fail(-1, "a position and a velocity have to be three numbers each");
        }
        for (const float part : body->color) {
            if (!(part >= 0.0F && part <= 1.0F)) {
                return fail(-1, std::format("a colour is three numbers from 0 to 1; {} was given", part));
            }
        }
        stf::BodyInfo info;
        info.key = body->key != nullptr && body->key[0] != '\0' ? body->key : "body";
        info.name = body->name != nullptr && body->name[0] != '\0' ? std::string(body->name) : info.key;
        info.gm = body->gm;
        info.radius =
            *kind == stf::BodyKind::black_hole && body->radius == 0.0 ? stf::horizon_radius(body->gm) : body->radius;
        info.color = {body->color[0], body->color[1], body->color[2]};
        info.kind = *kind;
        int index = -1;
        const bool changed = change(*simulation, [&](stf::Scenario& scenario) {
            index = static_cast<int>(
                stf::add_body(scenario, info, {.position = vector(position), .velocity = vector(velocity)}));
            return true;
        });
        return changed ? index : -1;
    });
}

int stf_remove_body(stf_simulation* simulation, size_t body) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr || !has_body(*held, body)) {
            return 0;
        }
        if (held->body_count() < 2) {
            return fail(0, "the last body cannot be taken out: a simulation has at least one");
        }
        return change(*simulation,
                      [&](stf::Scenario& scenario) {
                          stf::remove_body(scenario, body);
                          return true;
                      })
                   ? 1
                   : 0;
    });
}

} // extern "C"
