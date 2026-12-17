// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: the field, and the shells.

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

TEST_CASE("the field through the C interface is the engine's", "[capi]") {
    const SimulationPtr simulation = create("sun-earth-moon");
    REQUIRE(stf_step(simulation.get(), 3, 1) == 3);
    stf::Simulation engine(*stf::make_scenario("sun-earth-moon"));
    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine.step(1).converged);
    }
    std::vector<double> radii;
    for (const stf::BodyInfo& body : engine.bodies()) {
        radii.push_back(body.radius);
    }
    const stf::FieldSources sources = {
        .gm = engine.gm(), .position = engine.state().position.view(), .velocity = {}, .radius = radii};

    // Places near each body, inside one, and far away.
    const Vec3 earth = engine.state().position[1];
    const std::vector<Vec3> places = {earth + Vec3(7.0e6, 0.0, 0.0), earth + Vec3(1.0e6, 2.0e6, -3.0e6),
                                      engine.state().position[2] + Vec3(0.0, 2.0e6, 0.0),
                                      engine.state().position[0] + Vec3(1.0e9, 1.0e9, 0.0),
                                      Vec3(4.0e12, -1.0e12, 2.0e11)};
    std::vector<double> flat;
    stf::Vec3Array points;
    for (const Vec3& place : places) {
        flat.insert(flat.end(), {place.x(), place.y(), place.z()});
        points.push_back(place);
    }
    const std::size_t count = places.size();

    std::vector<double> slowing(count);
    REQUIRE(stf_clock_slowing(simulation.get(), flat.data(), count, slowing.data()) == 1);
    std::vector<double> potential(count);
    stf::evaluate_potential(sources, std::as_const(points).view(), potential);
    std::vector<double> pull(3 * count);
    REQUIRE(stf_pull(simulation.get(), flat.data(), count, pull.data()) == 1);
    stf::Vec3Array gradient(count);
    stf::evaluate_gradient(sources, std::as_const(points).view(), gradient.view());
    std::vector<double> tide(6 * count);
    REQUIRE(stf_tide(simulation.get(), flat.data(), count, tide.data()) == 1);
    stf::SymTensorArray tidal(count);
    stf::evaluate_tidal(sources, std::as_const(points).view(), tidal.view());
    for (std::size_t i = 0; i < count; ++i) {
        CAPTURE(i);
        CHECK(slowing[i] == potential[i] / stf::constants::c2);
        CHECK(at(pull, i) == gradient[i]);
        CHECK(tide[6 * i + 0] == tidal.xx[i]);
        CHECK(tide[6 * i + 1] == tidal.xy[i]);
        CHECK(tide[6 * i + 2] == tidal.xz[i]);
        CHECK(tide[6 * i + 3] == tidal.yy[i]);
        CHECK(tide[6 * i + 4] == tidal.yz[i]);
        CHECK(tide[6 * i + 5] == tidal.zz[i]);
    }
    // The lattice: by the simulation's own gamma, and as many times over as asked.
    for (const double gamma : {1.0, 0.5}) {
        REQUIRE(stf_set_ppn(simulation.get(), 1.0, gamma) == 1);
        const stf::PpnParameters ppn = {.beta = 1.0, .gamma = gamma};
        for (const double exaggeration : {1.0, 2.5e7, 0.0}) {
            CAPTURE(gamma, exaggeration);
            std::vector<double> moved(3 * count, -1.0);
            REQUIRE(stf_lattice_displacement(simulation.get(), flat.data(), count, exaggeration, moved.data()) == 1);
            for (std::size_t i = 0; i < count; ++i) {
                CAPTURE(i);
                CHECK(at(moved, i) == stf::lattice_displacement(sources, places[i], exaggeration, ppn));
            }
            // In truth every node is nearer the Sun by 2.2 km (1.5 GM / c^2, at any distance
            // from it; what is seen is how that differs from node to node), and the one 600 km
            // above the Earth nearer the Earth by 6.6 mm besides.
            if (gamma == 1.0 && exaggeration == 1.0) {
                const Vec3 to_sun = (engine.state().position[0] - places[0]).normalized();
                CHECK_THAT(at(moved, 0).dot(to_sun), WithinRel(2215.0, 0.001));
                CHECK_THAT(at(moved, 0).norm(), WithinRel(2215.0, 0.001));
            }
            if (exaggeration == 0.0) {
                CHECK(std::ranges::all_of(moved, [](double value) { return value == 0.0; }));
            }
        }
    }
    REQUIRE(stf_set_ppn(simulation.get(), 1.0, 1.0) == 1);
    {
        std::vector<double> kept(3 * count, -1.0);
        CHECK(stf_lattice_displacement(simulation.get(), flat.data(), count, -1.0, kept.data()) == 0);
        CHECK_THAT(error(), ContainsSubstring("exaggeration"));
        CHECK(stf_lattice_displacement(simulation.get(), flat.data(), count, not_a_number, kept.data()) == 0);
        CHECK(stf_lattice_displacement(simulation.get(), flat.data(), count, std::numeric_limits<double>::infinity(),
                                       kept.data()) == 0);
        CHECK_THAT(error(), ContainsSubstring("exaggeration"));
        CHECK(stf_lattice_displacement(simulation.get(), flat.data(), count, 1.0, nullptr) == 0);
        CHECK(stf_lattice_displacement(simulation.get(), nullptr, count, 1.0, kept.data()) == 0);
        CHECK(stf_lattice_displacement(nullptr, flat.data(), count, 1.0, kept.data()) == 0);
        CHECK(stf_lattice_displacement(simulation.get(), nullptr, 0, 1.0, nullptr) == 1);
        CHECK(std::ranges::all_of(kept, [](double value) { return value == -1.0; }));
    }

    // In numbers one knows: clocks 600 km up run slow by the Sun's 1e-8 and the Earth's 6e-10,
    // and things there fall towards the Earth at more than 8 m/s^2.
    CHECK(slowing[0] > 1.04e-8);
    CHECK(slowing[0] < 1.07e-8);
    CHECK(pull[0] < -8.0);
    // Inside the Earth the field is that of a ball of even density, which has no cusp: the
    // slowing there is less than a point's would be.
    CHECK(slowing[1] < slowing[0] + 4.0e-10);

    // No points: nothing to do, and nothing wrong. What is not a place is refused.
    CHECK(stf_clock_slowing(simulation.get(), nullptr, 0, nullptr) == 1);
    CHECK(stf_pull(simulation.get(), flat.data(), 0, nullptr) == 1);
    CHECK(stf_tide(simulation.get(), nullptr, 0, nullptr) == 1);
    std::vector<double> bad = flat;
    bad[4] = not_a_number;
    std::vector<double> untouched(6 * count, -1.0);
    CHECK(stf_clock_slowing(simulation.get(), bad.data(), count, untouched.data()) == 0);
    CHECK_THAT(error(), ContainsSubstring("point 1"));
    CHECK(stf_pull(simulation.get(), bad.data(), count, untouched.data()) == 0);
    CHECK(stf_tide(simulation.get(), bad.data(), count, untouched.data()) == 0);
    CHECK(std::ranges::all_of(untouched, [](double value) { return value == -1.0; }));
    CHECK(stf_clock_slowing(simulation.get(), nullptr, count, untouched.data()) == 0);
    CHECK(stf_clock_slowing(simulation.get(), flat.data(), count, nullptr) == 0);
    CHECK(stf_pull(simulation.get(), flat.data(), count, nullptr) == 0);
    CHECK(stf_tide(simulation.get(), flat.data(), count, nullptr) == 0);
    CHECK(stf_clock_slowing(nullptr, flat.data(), count, untouched.data()) == 0);
    CHECK(stf_pull(nullptr, flat.data(), count, untouched.data()) == 0);
    CHECK(stf_tide(nullptr, flat.data(), count, untouched.data()) == 0);

    // What one falling with the Earth does not notice: the Sun's and the Moon's field there.
    stf_trend trend{};
    REQUIRE(stf_trend_at_body(simulation.get(), 1, &trend) == 1);
    const std::array<double, 2> other_gm = {engine.gm()[0], engine.gm()[2]};
    const std::array<double, 2> other_radii = {radii[0], radii[2]};
    stf::Vec3Array other_position;
    other_position.push_back(engine.state().position[0]);
    other_position.push_back(engine.state().position[2]);
    const stf::SlowingField others = {.sources = {.gm = other_gm,
                                                  .position = std::as_const(other_position).view(),
                                                  .velocity = {},
                                                  .radius = other_radii},
                                      .trend = {}};
    CHECK(Vec3(trend.about[0], trend.about[1], trend.about[2]) == earth);
    CHECK(trend.value == others.at(earth));
    CHECK(Vec3(trend.gradient[0], trend.gradient[1], trend.gradient[2]) == others.gradient(earth));
    CHECK_THAT(trend.value, WithinRel(1.0e-8, 0.05)); // the Sun's, nearly all of it
    CHECK(stf_trend_at_body(simulation.get(), 3, &trend) == 0);
    CHECK(stf_trend_at_body(simulation.get(), 1, nullptr) == 0);
    CHECK(stf_trend_at_body(nullptr, 1, &trend) == 0);
}

TEST_CASE("the shells through the C interface are the engine's", "[capi][shells]") {
    const SimulationPtr simulation = create("sun-earth-moon");
    const stf::Scenario scenario = *stf::make_scenario("sun-earth-moon");
    std::vector<double> radii;
    for (const stf::BodyInfo& body : scenario.bodies) {
        radii.push_back(body.radius);
    }
    const Vec3 earth = scenario.state.position[1];
    stf_trend trend{};
    REQUIRE(stf_trend_at_body(simulation.get(), 1, &trend) == 1);

    // Around the Earth as found falling with it, out to past the Moon. The axis is given
    // twice as long as a unit vector: it is its direction that counts.
    const Vec3 axis = Vec3(0.1, 0.2, 1.0).normalized();
    stf_shell_grid grid = {.center = {earth.x(), earth.y(), earth.z()},
                           .axis = {2.0 * axis.x(), 2.0 * axis.y(), 2.0 * axis.z()},
                           .inner_radius = 3.0e6,
                           .outer_radius = 6.0e8,
                           .layers = 40,
                           .parallels = 16,
                           .meridians = 32,
                           .to_center = 1};
    const std::array<double, 3> levels = {2.0e-11, 5.0e-10, 5.0e-11};
    const ShellsPtr shells(stf_shells_find(simulation.get(), &grid, &trend, levels.data(), levels.size()));
    INFO(stf_last_error());
    REQUIRE(shells != nullptr);

    const stf::SlowingField field = {
        .sources = {.gm = scenario.gm, .position = scenario.state.position.view(), .velocity = {}, .radius = radii},
        .trend = {.about = earth,
                  .value = trend.value,
                  .gradient = Vec3(trend.gradient[0], trend.gradient[1], trend.gradient[2])}};
    const stf::ShellGrid engine_grid = {.center = earth,
                                        .axis = 2.0 * axis,
                                        .inner_radius = 3.0e6,
                                        .outer_radius = 6.0e8,
                                        .to_center = true,
                                        .layers = 40,
                                        .parallels = 16,
                                        .meridians = 32};
    const stf::LevelSurfaces expected = stf::level_surfaces(field, engine_grid, levels);
    REQUIRE(expected.positions.size() > 1000);

    REQUIRE(stf_shells_count(shells.get()) == 3);
    REQUIRE(stf_shells_vertex_count(shells.get()) == expected.positions.size());
    REQUIRE(stf_shells_index_count(shells.get()) == expected.triangles.size());
    const std::span<const double> positions(stf_shells_positions(shells.get()), 3 * expected.positions.size());
    const std::span<const double> normals(stf_shells_normals(shells.get()), 3 * expected.positions.size());
    const std::span<const std::uint32_t> indices(stf_shells_indices(shells.get()), expected.triangles.size());
    bool all_same = true;
    for (std::size_t corner = 0; corner < expected.positions.size(); ++corner) {
        for (std::size_t k = 0; k < 3; ++k) {
            all_same = all_same &&
                       positions[3 * corner + k] == expected.positions[corner][static_cast<Eigen::Index>(k)] &&
                       normals[3 * corner + k] == expected.normals[corner][static_cast<Eigen::Index>(k)];
        }
    }
    CHECK(all_same);
    CHECK(std::ranges::equal(indices, expected.triangles));
    for (std::size_t level = 0; level < 3; ++level) {
        stf_shell shell{};
        REQUIRE(stf_shells_get(shells.get(), level, &shell) == 1);
        CHECK(shell.slowing == levels[level]); // in the order asked
        CHECK(shell.first_vertex == expected.surfaces[level].first_vertex);
        CHECK(shell.vertex_count == expected.surfaces[level].vertex_count);
        CHECK(shell.first_index == expected.surfaces[level].first_index);
        CHECK(shell.index_count == expected.surfaces[level].index_count);
        CHECK(shell.vertex_count > 100);
    }
    stf_shell shell{};
    CHECK(stf_shells_get(shells.get(), 3, &shell) == 0);
    CHECK_THAT(error(), ContainsSubstring("there is no shell 3"));
    CHECK(stf_shells_get(shells.get(), 0, nullptr) == 0);
    CHECK(stf_shells_get(nullptr, 0, &shell) == 0);

    // A level that is only found inside the innermost sphere of the grid, deep in the Earth:
    // there the grid reaches when it is told to go to the centre, and not otherwise.
    const std::array<double, 1> deep = {1.0e-9};
    const ShellsPtr closed(stf_shells_find(simulation.get(), &grid, &trend, deep.data(), deep.size()));
    REQUIRE(closed != nullptr);
    const stf::LevelSurfaces expected_closed = stf::level_surfaces(field, engine_grid, deep);
    REQUIRE(expected_closed.positions.size() > 20);
    CHECK(stf_shells_vertex_count(closed.get()) == expected_closed.positions.size());
    CHECK(stf_shells_index_count(closed.get()) == expected_closed.triangles.size());
    stf_shell_grid hollow = grid;
    hollow.to_center = 0;
    const ShellsPtr unclosed(stf_shells_find(simulation.get(), &hollow, &trend, deep.data(), deep.size()));
    REQUIRE(unclosed != nullptr);
    CHECK(stf_shells_vertex_count(unclosed.get()) == 0);

    // Without the trend it is the whole field: other surfaces.
    const ShellsPtr whole(stf_shells_find(simulation.get(), &grid, nullptr, levels.data(), levels.size()));
    REQUIRE(whole != nullptr);
    CHECK(stf_shells_vertex_count(whole.get()) != stf_shells_vertex_count(shells.get()));
    // No levels: nothing found, and nothing wrong. Nothing given: nothing.
    const ShellsPtr none(stf_shells_find(simulation.get(), &grid, nullptr, nullptr, 0));
    REQUIRE(none != nullptr);
    CHECK(stf_shells_count(none.get()) == 0);
    CHECK(stf_shells_vertex_count(none.get()) == 0);
    CHECK(stf_shells_positions(none.get()) == nullptr);
    CHECK(stf_shells_normals(none.get()) == nullptr);
    CHECK(stf_shells_indices(none.get()) == nullptr);
    CHECK(stf_shells_count(nullptr) == 0);
    CHECK(stf_shells_vertex_count(nullptr) == 0);
    CHECK(stf_shells_index_count(nullptr) == 0);
    CHECK(stf_shells_positions(nullptr) == nullptr);
    CHECK(stf_shells_normals(nullptr) == nullptr);
    CHECK(stf_shells_indices(nullptr) == nullptr);
    stf_shells_destroy(nullptr);

    // Grids that are none.
    const auto refused = [&](const stf_shell_grid& bad, std::string_view why) {
        CHECK(stf_shells_find(simulation.get(), &bad, nullptr, levels.data(), levels.size()) == nullptr);
        CHECK_THAT(error(), ContainsSubstring(std::string(why)));
    };
    stf_shell_grid bad = grid;
    bad.inner_radius = 0.0;
    refused(bad, "inner radius");
    bad = grid;
    bad.outer_radius = grid.inner_radius;
    refused(bad, "outer radius");
    bad = grid;
    bad.outer_radius = std::numeric_limits<double>::infinity();
    refused(bad, "outer radius");
    bad = grid;
    bad.layers = 0;
    refused(bad, "at least 1 layer");
    bad = grid;
    bad.parallels = 1;
    refused(bad, "2 parallels");
    bad = grid;
    bad.meridians = 2;
    refused(bad, "3 meridians");
    bad = grid;
    bad.layers = 1U << 31U; // would wrap round in the counts of cells and corners
    refused(bad, "at most 16777216 cells");
    bad = grid;
    bad.layers = bad.parallels = bad.meridians = 4096;
    refused(bad, "at most 16777216 cells");
    bad = grid;
    bad.axis[0] = bad.axis[1] = bad.axis[2] = 0.0;
    refused(bad, "axis a direction");
    bad = grid;
    bad.center[1] = not_a_number;
    refused(bad, "centre has to be a place");
    const std::array<double, 2> bad_levels = {1.0e-10, not_a_number};
    CHECK(stf_shells_find(simulation.get(), &grid, nullptr, bad_levels.data(), 2) == nullptr);
    CHECK_THAT(error(), ContainsSubstring("level 1 is not a number"));
    stf_trend bad_trend = trend;
    bad_trend.value = not_a_number;
    CHECK(stf_shells_find(simulation.get(), &grid, &bad_trend, levels.data(), levels.size()) == nullptr);
    CHECK(stf_shells_find(simulation.get(), nullptr, nullptr, levels.data(), levels.size()) == nullptr);
    CHECK(stf_shells_find(simulation.get(), &grid, nullptr, nullptr, 3) == nullptr);
    CHECK(stf_shells_find(nullptr, &grid, nullptr, levels.data(), levels.size()) == nullptr);
}

TEST_CASE("the C interface gives the round levels the program draws shells at", "[capi][shells]") {
    const std::vector<double> expected = stf::round_levels(3.0e-11, 4.0e-9, 7);
    REQUIRE(expected.size() >= 3);
    std::vector<double> levels(expected.size());
    REQUIRE(stf_round_levels(3.0e-11, 4.0e-9, 7, levels.data(), levels.size()) == expected.size());
    CHECK(levels == expected);
    // How many, without room for them; and none where there are none.
    std::array<double, 2> small = {-1.0, -1.0};
    CHECK(stf_round_levels(3.0e-11, 4.0e-9, 7, small.data(), 2) == expected.size());
    CHECK(small[0] == -1.0);
    CHECK(stf_round_levels(3.0e-11, 4.0e-9, 7, nullptr, 0) == expected.size());
    CHECK(stf_round_levels(4.0e-9, 3.0e-11, 7, levels.data(), levels.size()) == 0);
    CHECK(stf_round_levels(3.0e-11, 4.0e-9, 0, levels.data(), levels.size()) == 0);
}
