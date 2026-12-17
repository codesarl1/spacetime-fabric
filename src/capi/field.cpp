// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: the field at any place, and the shells on which clocks run equally slow.

#include "internal.hpp"

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;

using stf::Vec3;
using namespace stf::capi;

namespace {

// The bodies as the sources of the field, now.
stf::FieldSources sources_of(const stf_simulation& held) {
    const stf::Simulation& simulation = *held.simulation;
    return {.gm = simulation.gm(),
            .position = simulation.state().position.view(),
            .velocity = simulation.state().velocity.view(),
            .radius = held.radii};
}

// Points given as x, y, z of each, as the engine keeps them.
std::optional<stf::Vec3Array> points_of(const double* points, std::size_t count) {
    if (points == nullptr && count > 0) {
        return fail<std::optional<stf::Vec3Array>>(std::nullopt, "no points were given (a null pointer)");
    }
    stf::Vec3Array result(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (!finite(points + 3 * i)) {
            return fail<std::optional<stf::Vec3Array>>(
                std::nullopt, std::format("point {} is not a place: it has a coordinate that is not a number", i));
        }
        result.set(i, vector(points + 3 * i));
    }
    return result;
}

} // namespace

extern "C" {

// --- The field --------------------------------------------------------------------------------

int stf_clock_slowing(const stf_simulation* simulation, const double* points, size_t count, double* slowing) {
    return guarded(0, [&] {
        if (engine(simulation) == nullptr) {
            return 0;
        }
        const std::optional<stf::Vec3Array> places = points_of(points, count);
        if (!places) {
            return 0;
        }
        if (slowing == nullptr && count > 0) {
            return fail(0, "nowhere to write the result was given (a null pointer)");
        }
        const std::span<double> result(slowing, count);
        stf::evaluate_potential(sources_of(*simulation), places->view(), result);
        for (double& value : result) {
            value /= stf::constants::c2;
        }
        return 1;
    });
}

int stf_pull(const stf_simulation* simulation, const double* points, size_t count, double* pull) {
    return guarded(0, [&] {
        if (engine(simulation) == nullptr) {
            return 0;
        }
        const std::optional<stf::Vec3Array> places = points_of(points, count);
        if (!places) {
            return 0;
        }
        if (pull == nullptr && count > 0) {
            return fail(0, "nowhere to write the result was given (a null pointer)");
        }
        stf::Vec3Array result(count);
        stf::evaluate_gradient(sources_of(*simulation), places->view(), result.view());
        for (std::size_t i = 0; i < count; ++i) {
            write(pull + 3 * i, result[i]);
        }
        return 1;
    });
}

int stf_tide(const stf_simulation* simulation, const double* points, size_t count, double* tide) {
    return guarded(0, [&] {
        if (engine(simulation) == nullptr) {
            return 0;
        }
        const std::optional<stf::Vec3Array> places = points_of(points, count);
        if (!places) {
            return 0;
        }
        if (tide == nullptr && count > 0) {
            return fail(0, "nowhere to write the result was given (a null pointer)");
        }
        stf::SymTensorArray result(count);
        stf::evaluate_tidal(sources_of(*simulation), places->view(), result.view());
        for (std::size_t i = 0; i < count; ++i) {
            double* six = tide + 6 * i;
            six[0] = result.xx[i];
            six[1] = result.xy[i];
            six[2] = result.xz[i];
            six[3] = result.yy[i];
            six[4] = result.yz[i];
            six[5] = result.zz[i];
        }
        return 1;
    });
}

int stf_lattice_displacement(const stf_simulation* simulation, const double* points, size_t count, double exaggeration,
                             double* displacement) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr) {
            return 0;
        }
        const std::optional<stf::Vec3Array> places = points_of(points, count);
        if (!places) {
            return 0;
        }
        if (!(std::isfinite(exaggeration) && exaggeration >= 0.0)) {
            return fail(0, std::format("the exaggeration has to be a number, zero or more; got {}", exaggeration));
        }
        if (displacement == nullptr && count > 0) {
            return fail(0, "nowhere to write the result was given (a null pointer)");
        }
        const stf::FieldSources sources = sources_of(*simulation);
        for (std::size_t i = 0; i < count; ++i) {
            const stf::Vec3 moved = stf::lattice_displacement(sources, (*places)[i], exaggeration, held->ppn());
            displacement[3 * i + 0] = moved.x();
            displacement[3 * i + 1] = moved.y();
            displacement[3 * i + 2] = moved.z();
        }
        return 1;
    });
}

int stf_trend_at_body(const stf_simulation* simulation, size_t body, stf_trend* out) {
    return guarded(0, [&] {
        const stf::Simulation* held = engine(simulation);
        if (held == nullptr || !has_body(*held, body)) {
            return 0;
        }
        if (out == nullptr) {
            return fail(0, "nowhere to write the result was given (a null pointer)");
        }
        // The field of the others: all but the body itself.
        std::vector<double> gm;
        std::vector<double> radii;
        stf::Vec3Array position;
        for (std::size_t other = 0; other < held->body_count(); ++other) {
            if (other != body) {
                gm.push_back(held->gm()[other]);
                radii.push_back(simulation->radii[other]);
                position.push_back(held->state().position[other]);
            }
        }
        const stf::SlowingField others = {
            .sources = {.gm = gm, .position = std::as_const(position).view(), .velocity = {}, .radius = radii},
            .trend = {}};
        const Vec3 about = held->state().position[body];
        write(out->about, about);
        out->value = others.at(about);
        write(out->gradient, others.gradient(about));
        return 1;
    });
}

// --- The shells -------------------------------------------------------------------------------

stf_shells* stf_shells_find(const stf_simulation* simulation, const stf_shell_grid* grid, const stf_trend* trend,
                            const double* levels, size_t count) {
    return guarded<stf_shells*>(nullptr, [&]() -> stf_shells* {
        if (engine(simulation) == nullptr) {
            return nullptr;
        }
        if (grid == nullptr || (levels == nullptr && count > 0)) {
            return fail<stf_shells*>(nullptr, "a grid and the levels have to be given (one is a null pointer)");
        }
        const Vec3 axis = vector(grid->axis);
        if (!finite(grid->center) || !finite(grid->axis) || !(axis.norm() > 0.0)) {
            return fail<stf_shells*>(nullptr, "the grid's centre has to be a place and its axis a direction");
        }
        if (!(grid->inner_radius > 0.0) || !(grid->outer_radius > grid->inner_radius) ||
            !std::isfinite(grid->outer_radius)) {
            return fail<stf_shells*>(
                nullptr, std::format("the grid's inner radius has to be more than zero and its outer radius more than "
                                     "that; {} m and {} m were given",
                                     grid->inner_radius, grid->outer_radius));
        }
        if (grid->layers < 1 || grid->parallels < 2 || grid->meridians < 3) {
            return fail<stf_shells*>(
                nullptr,
                std::format("a grid has at least 1 layer, 2 parallels and 3 meridians; {}, {} and {} were given",
                            grid->layers, grid->parallels, grid->meridians));
        }
        // The cells are counted, and their corners numbered, in 32 bits: a grid of more than
        // 2^24 of them (a thousand times the suggested one) is not taken.
        constexpr std::uint64_t most_cells = std::uint64_t{1} << 24U;
        if (std::uint64_t{grid->layers} * grid->parallels * grid->meridians > most_cells) {
            return fail<stf_shells*>(nullptr, std::format("a grid has at most {} cells; {} x {} x {} were given",
                                                          most_cells, grid->layers, grid->parallels, grid->meridians));
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (!std::isfinite(levels[i])) {
                return fail<stf_shells*>(nullptr, std::format("level {} is not a number", i));
            }
        }
        stf::FieldTrend taken_off;
        if (trend != nullptr) {
            if (!finite(trend->about) || !finite(trend->gradient) || !std::isfinite(trend->value)) {
                return fail<stf_shells*>(nullptr, "the trend has to be made of numbers");
            }
            taken_off = {.about = vector(trend->about), .value = trend->value, .gradient = vector(trend->gradient)};
        }
        const stf::SlowingField field = {.sources = sources_of(*simulation), .trend = taken_off};
        const stf::ShellGrid shell_grid = {.center = vector(grid->center),
                                           .axis = axis, // of any length: its direction is taken
                                           .inner_radius = grid->inner_radius,
                                           .outer_radius = grid->outer_radius,
                                           .to_center = grid->to_center != 0,
                                           .layers = grid->layers,
                                           .parallels = grid->parallels,
                                           .meridians = grid->meridians};
        auto result = std::make_unique<stf_shells>();
        result->surfaces = stf::level_surfaces(field, shell_grid, std::span<const double>(levels, count));
        return result.release();
    });
}

void stf_shells_destroy(stf_shells* shells) {
    delete shells;
}

size_t stf_shells_count(const stf_shells* shells) {
    return shells != nullptr ? shells->surfaces.surfaces.size() : 0;
}

int stf_shells_get(const stf_shells* shells, size_t index, stf_shell* out) {
    return guarded(0, [&] {
        if (shells == nullptr || out == nullptr) {
            return fail(0, "shells and somewhere to write have to be given (one is a null pointer)");
        }
        if (index >= shells->surfaces.surfaces.size()) {
            return fail(0, std::format("there is no shell {}: {} were found", index, shells->surfaces.surfaces.size()));
        }
        const stf::LevelSurfaces::Surface& surface = shells->surfaces.surfaces[index];
        out->slowing = surface.level;
        out->first_vertex = surface.first_vertex;
        out->vertex_count = surface.vertex_count;
        out->first_index = surface.first_index;
        out->index_count = surface.index_count;
        return 1;
    });
}

size_t stf_shells_vertex_count(const stf_shells* shells) {
    return shells != nullptr ? shells->surfaces.positions.size() : 0;
}

const double* stf_shells_positions(const stf_shells* shells) {
    return shells != nullptr && !shells->surfaces.positions.empty() ? shells->surfaces.positions.front().data()
                                                                    : nullptr;
}

const double* stf_shells_normals(const stf_shells* shells) {
    return shells != nullptr && !shells->surfaces.normals.empty() ? shells->surfaces.normals.front().data() : nullptr;
}

size_t stf_shells_index_count(const stf_shells* shells) {
    return shells != nullptr ? shells->surfaces.triangles.size() : 0;
}

const uint32_t* stf_shells_indices(const stf_shells* shells) {
    return shells != nullptr && !shells->surfaces.triangles.empty() ? shells->surfaces.triangles.data() : nullptr;
}

size_t stf_round_levels(double lowest, double highest, size_t most, double* levels, size_t capacity) {
    return guarded<std::size_t>(0, [&]() -> std::size_t {
        const std::vector<double> round = stf::round_levels(lowest, highest, most);
        if (levels != nullptr && capacity >= round.size()) {
            std::ranges::copy(round, levels);
        }
        return round.size();
    });
}

} // extern "C"
