// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Scenario;
using stf::Simulation;
using stf::Vec3;
using stf::gfx::LatticeDescription;
using stf::gfx::LatticeSource;
using stf::gfx::OrbitCamera;
using stf::gfx::SceneFrame;
using stf::view::FabricForm;
using stf::view::FieldFrame;
using stf::view::LatticeColor;
using stf::view::LatticePlan;
using stf::view::SceneComposer;
using stf::view::ViewSettings;

namespace {

constexpr std::uint32_t width = 1280;
constexpr std::uint32_t height = 720;

// Sun 0, Earth 1, Moon 2.
struct EarthView {
    Scenario scenario = *stf::make_scenario("sun-earth-moon");
    OrbitCamera camera;
    ViewSettings view;

    explicit EarthView(double distance = 2.0e9) {
        camera.focus = scenario.state.position[1];
        camera.distance = distance;
        view.focus_body = 1;
        view.fabric.form = FabricForm::lattice;
    }
    [[nodiscard]] LatticePlan plan(double gamma = 1.0) const {
        return stf::view::plan_lattice(view, scenario.bodies, scenario.gm, scenario.state, camera, height, gamma);
    }
    [[nodiscard]] double real_pull(std::size_t body) const { return stf::lattice_amplitude(scenario.gm[body], 1.0); }
    [[nodiscard]] double away(std::size_t body) const { return (scenario.state.position[body] - camera.focus).norm(); }
};

// The source of the plan that is the given body: found by where it is.
const LatticeSource& source_of(const LatticePlan& plan, const Scenario& scenario, std::size_t body) {
    for (const LatticeSource& source : plan.sources) {
        if (source.position == scenario.state.position[body]) {
            return source;
        }
    }
    FAIL("the plan has no source for body " << body);
    return plan.sources.front();
}

// Where the plan draws the node at `flat` from the centre node [m]: by the rule the renderer
// is given (see LatticeSource), in double precision.
Vec3 drawn(const LatticePlan& plan, const Vec3& flat) {
    Vec3 from_center = flat;
    for (const LatticeSource& source : plan.sources) {
        if (!(source.amplitude > 0.0)) {
            continue;
        }
        const Vec3 node = source.center_offset + from_center; // from the place pulled towards
        const double rho = node.norm();
        const double rho0 = source.center_offset.norm();
        const Vec3 pulled =
            rho > 0.0 ? Vec3(node * (1.0 - stf::lattice_shift(rho, source.amplitude, source.radius) / rho)) : node;
        const Vec3 center =
            rho0 > 0.0 ? Vec3(source.center_offset * (1.0 - source.center_shift / rho0)) : source.center_offset;
        from_center = pulled - center;
    }
    return plan.layout.center + from_center;
}

} // namespace

TEST_CASE("the lattice is as large as the view and its lines a power of two apart", "[view][lattice]") {
    EarthView earth;
    double last_spacing = 0.0;
    double last_fine = 0.0;
    for (int step = 0; step <= 400; ++step) {
        // From 1000 km to 100 au, in steps of 4 %: 0.06 of a doubling.
        earth.camera.distance = 1.0e6 * std::pow(1.5e7, step / 400.0);
        CAPTURE(earth.camera.distance);
        const LatticePlan plan = earth.plan();
        const LatticeDescription lattice = plan.description();

        CHECK(lattice.center == earth.camera.focus);
        CHECK_THAT(lattice.radius, WithinRel(0.5 * earth.camera.distance, 1e-12));
        // Between two and a half and five lines from the centre to the edge.
        CHECK(lattice.radius / lattice.spacing >= 2.5 * (1.0 - 1e-12));
        CHECK(lattice.radius / lattice.spacing < 5.0);
        CHECK(std::exp2(std::round(std::log2(lattice.spacing))) == lattice.spacing); // 2^n metres, exactly
        CHECK(lattice.fine_strength > 0.0);
        CHECK(lattice.fine_strength <= 1.0);
        CHECK(plan.legend.spacing == lattice.spacing);
        CHECK(plan.legend.radius == lattice.radius);

        // Zooming out, lines never jump: every other line fades, and when it has gone the
        // spacing doubles.
        if (step > 0) {
            if (lattice.spacing == last_spacing) {
                CHECK(lattice.fine_strength < last_fine);
                CHECK(lattice.fine_strength > last_fine - 0.07);
            } else {
                CHECK(lattice.spacing == 2.0 * last_spacing);
                CHECK(last_fine < 0.07);             // the lines that went had all but faded,
                CHECK(lattice.fine_strength > 0.93); // and those that stay were, and are, at full strength
            }
        }
        last_spacing = lattice.spacing;
        last_fine = lattice.fine_strength;
    }
}

TEST_CASE("the lattice's size and the smoothness of its lines can be chosen", "[view][lattice]") {
    EarthView earth;
    std::uint32_t last = 0;
    for (const int detail : {0, 1, 2}) {
        earth.view.fabric.detail = detail;
        const LatticePlan plan = earth.plan();
        CHECK(plan.layout.subdivisions > last);
        last = plan.layout.subdivisions;
        // Only the smoothness changes.
        CHECK(plan.layout.spacing == EarthView().plan().layout.spacing);
    }
    earth.view.fabric.lattice_opacity = 0.35;
    CHECK(earth.plan().layout.opacity == 0.35);

    // A smaller lattice in the same view has finer lines: as many of them from the centre to the edge.
    earth.view.fabric.lattice_extent = 0.25;
    CHECK_THAT(earth.plan().layout.radius, WithinRel(0.25 * earth.camera.distance, 1e-12));
    CHECK(earth.plan().layout.spacing == 0.5 * EarthView().plan().layout.spacing);
    CHECK_THAT(earth.plan().layout.fine_strength, WithinAbs(EarthView().plan().layout.fine_strength, 1e-9));
}

TEST_CASE("the body followed draws the lattice in by three tenths of its size", "[view][lattice]") {
    // From 1 to 6 million km away: the Moon is within reach of these lattices, the Sun far outside.
    const double distance = GENERATE(1.0e9, 2.0e9, 6.0e9);
    const EarthView earth(distance);
    const LatticePlan plan = earth.plan();
    const double radius = plan.layout.radius;

    REQUIRE(plan.sources.size() == 3);
    const LatticeSource& earth_source = source_of(plan, earth.scenario, 1);
    const LatticeSource& moon_source = source_of(plan, earth.scenario, 2);
    const LatticeSource& sun_source = source_of(plan, earth.scenario, 0);
    CHECK_THAT(earth_source.amplitude, WithinRel(0.3 * radius, 1e-12));
    // One factor for all bodies: the Moon pulls as much less than the Earth as it does in truth.
    CHECK_THAT(moon_source.amplitude / earth_source.amplitude,
               WithinRel(earth.scenario.gm[2] / earth.scenario.gm[1], 1e-12));
    // The Sun pulls all of this lattice in almost alike, and is left out.
    CHECK(sun_source.amplitude == 0.0);
    CHECK(plan.legend.left_out == 1);

    // What the legend says.
    CHECK(plan.legend.shown);
    CHECK(plan.legend.strongest == 1);
    CHECK_THAT(plan.legend.drawn_pull, WithinRel(0.3 * radius, 1e-12));
    CHECK_THAT(plan.legend.real_pull, WithinRel(earth.real_pull(1), 1e-12));
    CHECK_THAT(plan.legend.real_pull, WithinRel(6.65e-3, 2e-3)); // 3 GM / (2 c^2): 6.65 mm for the Earth
    CHECK_THAT(plan.legend.exaggeration, WithinRel(0.3 * radius / earth.real_pull(1), 1e-12));
    CHECK(plan.legend.gamma == 1.0);

    // The bodies' sizes are their own.
    CHECK(earth_source.radius == earth.scenario.bodies[1].radius);
    CHECK_THAT(earth_source.gm_over_c2, WithinRel(earth.scenario.gm[1] / stf::constants::c2, 1e-15));
}

TEST_CASE("close to the Earth the Moon is one of the far bodies", "[view][lattice]") {
    // From 100 000 km: a lattice 50 000 km in radius, the Moon nearly eight of those away.
    const EarthView earth(1.0e8);
    const LatticePlan plan = earth.plan();
    CHECK_THAT(source_of(plan, earth.scenario, 1).amplitude, WithinRel(0.3 * plan.layout.radius, 1e-12));
    const double whole = plan.legend.exaggeration * earth.real_pull(2);
    CHECK(source_of(plan, earth.scenario, 2).amplitude > 0.1 * whole);
    CHECK(source_of(plan, earth.scenario, 2).amplitude < 0.9 * whole);
    CHECK(source_of(plan, earth.scenario, 0).amplitude == 0.0);
    CHECK(plan.legend.left_out == 2);
}

TEST_CASE("the strength of the lattice's pull can be chosen, down to none", "[view][lattice]") {
    EarthView earth;
    const double fitted = earth.plan().legend.exaggeration;
    earth.view.fabric.lattice_strength = 2.0;
    CHECK_THAT(earth.plan().legend.exaggeration, WithinRel(2.0 * fitted, 1e-12));
    earth.view.fabric.lattice_strength = 0.25;
    CHECK_THAT(earth.plan().legend.exaggeration, WithinRel(0.25 * fitted, 1e-12));

    earth.view.fabric.lattice_strength = 0.0;
    const LatticePlan flat = earth.plan();
    CHECK(flat.legend.exaggeration == 0.0);
    CHECK(flat.legend.strongest == -1);
    for (const LatticeSource& source : flat.sources) {
        CHECK(source.amplitude == 0.0);
    }
    // A regular grid, then.
    const Vec3 node(1.0e8, -2.0e8, 3.0e8);
    CHECK((drawn(flat, node) - (earth.camera.focus + node)).norm() < 1e-6);
}

TEST_CASE("the centre node of the lattice is drawn at the camera's focus, wherever that is", "[view][lattice]") {
    EarthView earth;
    const int focus = GENERATE(0, 1, 2, -1);
    const FieldFrame frame = GENERATE(FieldFrame::local, FieldFrame::barycentric);
    CAPTURE(focus, static_cast<int>(frame));
    earth.view.fabric.frame = frame;
    earth.camera.focus = focus >= 0 ? earth.scenario.state.position[static_cast<std::size_t>(focus)]
                                    : Vec3(2.0e10, -1.0e10, 3.0e9); // nowhere in particular
    earth.camera.distance = focus == 0 ? 4.0e11 : 2.0e9;
    const LatticePlan plan = earth.plan();

    // What the renderer is told about each pull is consistent: how far the pull moves the
    // centre node goes with where the centre is when the pull's turn comes.
    for (const LatticeSource& source : plan.sources) {
        CHECK_THAT(source.center_shift,
                   WithinRel(stf::lattice_shift(source.center_offset.norm(), source.amplitude, source.radius), 1e-12) ||
                       WithinAbs(0.0, 1e-9));
    }
    // The pull applied last is that of the body that pulls hardest, towards where it is:
    // after it, the centre node is at the camera's focus.
    const LatticeSource& last = plan.sources.back();
    if (last.amplitude > 0.0) {
        const double rho0 = last.center_offset.norm();
        const Vec3 after =
            rho0 > 0.0 ? Vec3(last.center_offset * (1.0 - last.center_shift / rho0)) : last.center_offset;
        CHECK((last.position + after - earth.camera.focus).norm() <= 1e-9 * plan.layout.radius);
    }

    // And the whole of it agrees with stf.spacetime's map of the same pulls.
    std::vector<stf::LatticeBody> bodies;
    for (std::size_t i = 0; i < 3; ++i) {
        bodies.push_back({.position = earth.scenario.state.position[i],
                          .amplitude = source_of(plan, earth.scenario, i).amplitude,
                          .radius = earth.scenario.bodies[i].radius});
    }
    const stf::LatticeMap map(bodies);
    const Vec3 flat_center = map.flat(earth.camera.focus);
    for (const Vec3& node : {Vec3(0.0, 0.0, 0.0), Vec3(0.4, 0.0, 0.0), Vec3(-0.3, 0.5, 0.2), Vec3(0.0, -0.9, 0.1)}) {
        const Vec3 flat = plan.layout.radius * node;
        CHECK((drawn(plan, flat) - map.drawn(flat_center + flat)).norm() <= 1e-9 * plan.layout.radius);
    }
}

TEST_CASE("a body far outside the lattice is left out, and comes in gradually as the view widens", "[view][lattice]") {
    // The Sun, seen from the Earth: 1 au away.
    EarthView earth;
    const double sun_away = earth.away(0);
    double last_share = 0.0;
    bool seen_partial = false;
    for (int step = 0; step <= 300; ++step) {
        // The lattice's radius from a hundredth of the Sun's distance to all of it.
        const double radius = sun_away * std::pow(100.0, step / 300.0 - 1.0);
        earth.camera.distance = 2.0 * radius;
        CAPTURE(radius / sun_away);
        const LatticePlan plan = earth.plan();
        const LatticeSource& sun = source_of(plan, earth.scenario, 0);
        // The share of the Sun's pull that is applied: its pull against what it would be
        // with the factor that goes for all bodies.
        const double share = sun.amplitude / (plan.legend.exaggeration * earth.real_pull(0));

        if (sun_away >= 16.0 * radius) {
            CHECK(sun.amplitude == 0.0);
        } else if (sun_away <= 4.0 * radius) {
            CHECK_THAT(share, WithinRel(1.0, 1e-12));
        } else {
            CHECK(share > 0.0);
            CHECK(share < 1.0);
            seen_partial = true;
        }
        CHECK(share >= last_share);       // more and more
        CHECK(share - last_share < 0.05); // and never suddenly
        last_share = share;
        CHECK(plan.legend.left_out == (share < 1.0 ? 1 : 0));

        // However much of it is applied, no body pulls in more than half of its distance
        // from the centre, nor the body followed more than three tenths of the lattice.
        CHECK(sun.amplitude <= 0.5 * sun_away * (1.0 + 1e-12));
        CHECK(source_of(plan, earth.scenario, 1).amplitude <= 0.3 * radius * (1.0 + 1e-12));
        CHECK(source_of(plan, earth.scenario, 2).amplitude <=
              0.5 * std::max(earth.away(2), 0.6 * radius) * (1.0 + 1e-12));
    }
    CHECK(seen_partial);
    CHECK(last_share == 1.0);
}

TEST_CASE("the whole field leaves no body out", "[view][lattice]") {
    EarthView earth;
    earth.view.fabric.frame = FieldFrame::barycentric;
    const LatticePlan plan = earth.plan();
    CHECK(plan.legend.left_out == 0);
    // The Sun pulls hardest by far: by half of its distance, and the others by the same factor.
    CHECK(plan.legend.strongest == 0);
    CHECK_THAT(source_of(plan, earth.scenario, 0).amplitude, WithinRel(0.5 * earth.away(0), 1e-12));
    CHECK_THAT(plan.legend.exaggeration, WithinRel(0.5 * earth.away(0) / earth.real_pull(0), 1e-12));
    CHECK_THAT(source_of(plan, earth.scenario, 1).amplitude,
               WithinRel(plan.legend.exaggeration * earth.real_pull(1), 1e-12));
    CHECK_THAT(plan.legend.real_pull, WithinRel(2.215e3, 1e-3)); // 3 GM / (2 c^2): 2.2 km for the Sun

    // Out here the Sun squeezes the lattice almost evenly: a cell at the Earth is smaller
    // than in flat space, more so across the direction to the Sun than along it.
    const Vec3 to_sun = (earth.scenario.state.position[0] - earth.camera.focus).normalized();
    const Vec3 across = to_sun.cross(Vec3::UnitZ()).normalized();
    const double cell = plan.layout.spacing;
    const double along_length = (drawn(plan, cell * to_sun) - drawn(plan, Vec3::Zero())).norm();
    const double across_length = (drawn(plan, cell * across) - drawn(plan, Vec3::Zero())).norm();
    CHECK(along_length < cell);
    CHECK(across_length < along_length);
    // With an amplitude of half the distance: rho^3 = 2.5 r^3 there.
    CHECK_THAT(across_length / cell, WithinRel(std::cbrt(1.0 / 2.5), 1e-3));
}

TEST_CASE("in Newton's gravity space is flat: nothing draws the lattice in", "[view][lattice]") {
    const EarthView earth;
    const LatticePlan plan = earth.plan(0.0);
    CHECK(plan.legend.shown);
    CHECK(plan.legend.gamma == 0.0);
    CHECK(plan.legend.exaggeration == 0.0);
    CHECK(plan.legend.strongest == -1);
    for (const LatticeSource& source : plan.sources) {
        CHECK(source.amplitude == 0.0);
    }
    // It is still coloured by the bodies' fields: the tides are Newton's too.
    CHECK(plan.sources.size() == 3);
    CHECK(plan.layout.color_top > 0.0);

    // The pull goes by gamma: half of it, half the pull for the same picture.
    const LatticePlan half = earth.plan(0.5);
    CHECK_THAT(half.legend.real_pull, WithinRel(0.5 * earth.real_pull(1), 1e-12));
    CHECK_THAT(half.legend.drawn_pull, WithinRel(earth.plan().legend.drawn_pull, 1e-12));
    CHECK_THAT(half.legend.exaggeration, WithinRel(2.0 * earth.plan().legend.exaggeration, 1e-12));
}

TEST_CASE("the lattice's colours run from the quietest to the strongest place in it", "[view][lattice]") {
    // From 2 million km the Earth is drawn at its size; from 6 million km as a dot larger than it.
    const double distance = GENERATE(2.0e9, 6.0e9);
    EarthView earth(distance);
    const LatticeColor color = GENERATE(LatticeColor::curvature, LatticeColor::clock_slowing);
    earth.view.fabric.lattice_color = color;
    CAPTURE(distance, static_cast<int>(color));
    const LatticePlan plan = earth.plan();
    const LatticeDescription lattice = plan.description();
    CHECK(plan.legend.color == color);
    CHECK(lattice.coloring == (color == LatticeColor::curvature ? stf::gfx::LatticeColoring::curvature
                                                                : stf::gfx::LatticeColoring::slowing));

    // The strongest place is at the Earth, where its dot ends.
    const double pixel = earth.camera.metres_per_pixel(earth.camera.distance, height);
    const double dot = std::max(earth.scenario.bodies[1].radius, earth.view.min_body_pixels * pixel);
    CHECK((dot > 2.0 * earth.scenario.bodies[1].radius) == (distance > 3.0e9));
    const double at_earth = stf::gfx::lattice_field(lattice, earth.camera.focus + 1.001 * dot * Vec3::UnitZ());
    CHECK_THAT(plan.legend.highest, WithinRel(at_earth, 1e-12));
    CHECK_THAT(stf::gfx::lattice_brightness(lattice, plan.legend.highest), WithinRel(1.0, 1e-12));

    // The quietest is far from the Earth and the Moon, at the edge: curvature falls with the
    // cube of the distance, clock slowing with the distance.
    CHECK(plan.legend.lowest > 0.0);
    CHECK(plan.legend.lowest < (color == LatticeColor::curvature ? 1.0e-5 : 2.0e-2) * plan.legend.highest);
    const double at_edge = stf::gfx::lattice_field(lattice, earth.camera.focus + plan.layout.radius * Vec3::UnitZ());
    CHECK(plan.legend.lowest <= at_edge);
    CHECK(plan.legend.lowest > 0.3 * at_edge);

    const double dimmest = stf::gfx::lattice_brightness(lattice, plan.legend.lowest);
    if (color == LatticeColor::curvature) {
        // Curvature falls with the cube of the distance: its scale is logarithmic all the
        // way down, and the quietest place is still told from none.
        CHECK_THAT(dimmest, WithinRel(std::log(2.0) / std::log1p(plan.legend.highest / plan.legend.lowest), 1e-9));
        CHECK(dimmest > 0.02);
        CHECK(dimmest < 0.2);
        // The real thing: sqrt(6) GM / r^3 beside the Earth [1/s^2].
        CHECK_THAT(at_earth, WithinRel(std::sqrt(6.0) * earth.scenario.gm[1] / std::pow(1.001 * dot, 3), 1e-3));
    } else {
        CHECK(dimmest == 0.0);
        // Clock slowing beside the Earth: GM / (c^2 r), with the little the Moon adds.
        CHECK_THAT(at_earth, WithinRel(earth.scenario.gm[1] / stf::constants::c2 / (1.001 * dot), 1e-2));
    }

    // Half way out it is in between.
    const double between = stf::gfx::lattice_brightness(
        lattice, stf::gfx::lattice_field(lattice, earth.camera.focus + 0.5 * plan.layout.radius * Vec3::UnitX()));
    CHECK(between > dimmest);
    CHECK(between < 1.0);
}

TEST_CASE("curvature is coloured whole; clock slowing leaves out what far bodies add", "[view][lattice]") {
    EarthView earth;
    // The Sun is left out of this lattice's pull.
    REQUIRE(source_of(earth.plan(), earth.scenario, 0).amplitude == 0.0);
    const double sun = earth.scenario.gm[0] / stf::constants::c2;

    // Its tide is there whoever looks, and is part of the colour: far from the Earth and
    // the Moon it is a good part of what there is.
    earth.view.fabric.lattice_color = LatticeColor::curvature;
    CHECK_THAT(source_of(earth.plan(), earth.scenario, 0).gm_over_c2, WithinRel(sun, 1e-15));

    // Its slowing of clocks is 10^-8 all over this lattice, against the Earth's 10^-10 to
    // 10^-12: it would leave nothing else to see, and is left out with its pull.
    earth.view.fabric.lattice_color = LatticeColor::clock_slowing;
    CHECK(source_of(earth.plan(), earth.scenario, 0).gm_over_c2 == 0.0);
    CHECK_THAT(source_of(earth.plan(), earth.scenario, 1).gm_over_c2,
               WithinRel(earth.scenario.gm[1] / stf::constants::c2, 1e-15));

    // With the whole field asked for it is there.
    earth.view.fabric.frame = FieldFrame::barycentric;
    CHECK_THAT(source_of(earth.plan(), earth.scenario, 0).gm_over_c2, WithinRel(sun, 1e-15));
}

TEST_CASE("every scenario has a lattice, from every body and from the barycentre", "[view][lattice]") {
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        const Scenario scenario = *stf::make_scenario(info.key);
        for (int focus = -1; focus < static_cast<int>(scenario.state.size()); ++focus) {
            for (const FieldFrame frame : {FieldFrame::local, FieldFrame::barycentric}) {
                CAPTURE(std::string(info.key), focus, static_cast<int>(frame));
                ViewSettings view = stf::view::default_settings(scenario);
                view.focus_body = focus;
                view.fabric.form = FabricForm::lattice;
                view.fabric.frame = frame;
                OrbitCamera camera = stf::view::frame_bodies(scenario.state, view);
                const LatticePlan plan =
                    stf::view::plan_lattice(view, scenario.bodies, scenario.gm, scenario.state, camera, height);

                // Every body that has a mass is a source (the stars around the black hole
                // of the Milky Way whose masses are not known have none).
                CHECK(plan.sources.size() ==
                      static_cast<std::size_t>(std::ranges::count_if(scenario.gm, [](double gm) { return gm > 0.0; })));
                CHECK(plan.sources.size() <= stf::gfx::max_lattice_sources);
                CHECK(plan.legend.exaggeration > 0.0);
                CHECK(std::isfinite(plan.legend.exaggeration));
                CHECK(plan.legend.strongest >= 0);
                CHECK(plan.layout.color_top > 0.0);
                CHECK(plan.layout.color_reference > 0.0);
                double strongest = 0.0;
                for (std::size_t i = 0; i + 1 < plan.sources.size(); ++i) {
                    CHECK(plan.sources[i].amplitude <= plan.sources[i + 1].amplitude); // in the order they pull
                }
                for (const LatticeSource& source : plan.sources) {
                    CHECK(source.amplitude >= 0.0);
                    CHECK(std::isfinite(source.center_shift));
                    CHECK(source.center_offset.allFinite());
                    strongest = std::max(strongest, source.amplitude);
                }
                CHECK(plan.legend.drawn_pull == strongest);

                // The lattice is not folded anywhere: nodes along a line stay in their order.
                for (int axis = 0; axis < 3; ++axis) {
                    double last = -1.0e300;
                    for (int step = -20; step <= 20; ++step) {
                        const Vec3 flat = plan.layout.radius * (step / 20.0) * Vec3::Unit(axis) +
                                          0.013 * plan.layout.radius * Vec3::Unit((axis + 1) % 3);
                        const double along = drawn(plan, flat)[axis];
                        CHECK(along > last);
                        last = along;
                    }
                }
            }
        }
    }
}

TEST_CASE("the scene has the lattice or the sheet, as chosen", "[view][lattice]") {
    const Simulation simulation(*stf::make_scenario("sun-earth-moon"));
    ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.focus_body = 1;
    OrbitCamera camera;
    camera.focus = simulation.state().position[1];
    camera.distance = 2.0e9;
    SceneFrame frame;
    SceneComposer composer;

    SECTION("the lattice") {
        settings.fabric.form = FabricForm::lattice;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(frame.lattice.enabled);
        CHECK_FALSE(frame.sheet.enabled);
        CHECK(composer.lattice_legend().shown);
        CHECK_FALSE(composer.legend().shown);
        CHECK(frame.lattice.source_count == 3);
        CHECK_THAT(double{frame.lattice.radius}, WithinRel(1.0e9, 1e-6));
        // Everything is where it is: the camera looks at the Earth itself, not at a place on a sheet.
        CHECK(composer.camera().focus == camera.focus);
        REQUIRE(frame.spheres.size() == 3);
        const Vec3 eye = composer.camera().eye();
        for (std::size_t i = 0; i < 3; ++i) {
            const Vec3 expected = simulation.state().position[i] - eye;
            const Vec3 sphere(double{frame.spheres[i].center[0]}, double{frame.spheres[i].center[1]},
                              double{frame.spheres[i].center[2]});
            CHECK((sphere - expected).norm() <= 1e-6 * expected.norm());
        }
        // The Earth draws the lattice in by three tenths of its radius: in the picture, 0.3.
        float strongest = 0.0F;
        for (std::uint32_t i = 0; i < frame.lattice.source_count; ++i) {
            strongest = std::max(strongest, frame.lattice.sources[i].amplitude);
        }
        CHECK_THAT(double{strongest}, WithinRel(0.3, 1e-6));
    }
    SECTION("the sheet") {
        settings.fabric.form = FabricForm::sheet;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(frame.sheet.enabled);
        CHECK_FALSE(frame.lattice.enabled);
        CHECK(composer.legend().shown);
        CHECK_FALSE(composer.lattice_legend().shown);
    }
    SECTION("neither") {
        settings.fabric.form = FabricForm::none;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK_FALSE(frame.sheet.enabled);
        CHECK_FALSE(frame.lattice.enabled);
        CHECK_FALSE(composer.legend().shown);
        CHECK_FALSE(composer.lattice_legend().shown);
    }
    SECTION("one after the other: nothing of the last picture is left") {
        settings.fabric.form = FabricForm::lattice;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        settings.fabric.form = FabricForm::sheet;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(frame.sheet.enabled);
        CHECK_FALSE(frame.lattice.enabled);
        CHECK_FALSE(composer.lattice_legend().shown);
        settings.fabric.form = FabricForm::lattice;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        CHECK(frame.lattice.enabled);
        CHECK_FALSE(frame.sheet.enabled);
        CHECK_FALSE(composer.legend().shown);
    }
}

TEST_CASE("the scene's lattice goes by the theory of gravity being simulated", "[view][lattice]") {
    ViewSettings settings;
    settings.focus_body = 1;
    settings.fabric.form = FabricForm::lattice;
    OrbitCamera camera;
    SceneFrame frame;
    SceneComposer composer;
    const auto strongest_pull = [&](const Simulation& simulation) {
        camera.focus = simulation.state().position[1];
        camera.distance = 2.0e9;
        composer.compose(simulation, simulation.state(), 0.0, camera, settings, width, height, frame);
        REQUIRE(frame.lattice.enabled);
        float strongest = 0.0F;
        for (std::uint32_t i = 0; i < frame.lattice.source_count; ++i) {
            strongest = std::max(strongest, frame.lattice.sources[i].amplitude);
        }
        return double{strongest};
    };

    const Simulation relativistic(*stf::make_scenario("sun-earth-moon"));
    CHECK_THAT(strongest_pull(relativistic), WithinRel(0.3, 1e-6));
    CHECK(composer.lattice_legend().gamma == 1.0);

    const Simulation newtonian(*stf::make_scenario("sun-earth-moon"), {.model = stf::GravityModel::newtonian});
    CHECK(strongest_pull(newtonian) == 0.0);
    CHECK(composer.lattice_legend().gamma == 0.0);
    CHECK(composer.lattice_legend().exaggeration == 0.0);

    // A theory with half of general relativity's curvature of space: the picture is fitted
    // to the view all the same, by a factor twice as large.
    const Simulation half(*stf::make_scenario("sun-earth-moon"), {.ppn = {.beta = 1.0, .gamma = 0.5}});
    CHECK_THAT(strongest_pull(half), WithinRel(0.3, 1e-6));
    CHECK(composer.lattice_legend().gamma == 0.5);
}
