// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::view::trail_value;
using stf::view::TrailColor;

namespace {

// A massless body on a circular orbit of radius r around a body of the Earth's GM at the
// origin: every quantity is known in closed form.
constexpr double gm_earth = 3.986004418e14;
constexpr double r = 4.0e8;

struct Circular {
    std::array<double, 2> gm{gm_earth, 0.0};
    std::array<Vec3, 2> position{Vec3::Zero(), Vec3(r, 0.0, 0.0)};
    std::array<Vec3, 2> velocity{Vec3::Zero(), Vec3(0.0, std::sqrt(gm_earth / r), 0.0)};

    [[nodiscard]] double of(TrailColor color, int from) const {
        return trail_value(color, gm, position, velocity, 1, from);
    }
};

} // namespace

TEST_CASE("each quantity trails can be coloured by has a key, a name and a meaning", "[view][trails]") {
    std::set<std::string_view> keys;
    for (const stf::view::TrailQuantity& quantity : stf::view::trail_quantities()) {
        CHECK_FALSE(quantity.name.empty());
        CHECK_FALSE(quantity.meaning.empty());
        CHECK(keys.insert(quantity.key).second);
        CHECK(stf::view::trail_quantity(quantity.color).key == quantity.key);
        REQUIRE(stf::view::trail_quantity(quantity.key) != nullptr);
        CHECK(stf::view::trail_quantity(quantity.key)->color == quantity.color);
    }
    CHECK(stf::view::trail_quantities().front().color == TrailColor::body);
    CHECK(stf::view::trail_quantity("colour") == nullptr);
    CHECK(stf::view::trail_quantity(TrailColor::radial_speed).two_sided);
    CHECK_FALSE(stf::view::trail_quantity(TrailColor::clock_slowing).from_a_body);
}

TEST_CASE("the quantities of a circular orbit are those of the textbook", "[view][trails]") {
    const Circular orbit;
    const double v = std::sqrt(gm_earth / r);
    for (const int from : {0, stf::view::barycenter}) { // the Earth is at the barycentre
        INFO("measured from " << from);
        CHECK_THAT(orbit.of(TrailColor::distance, from), WithinRel(r, 1e-15));
        CHECK_THAT(orbit.of(TrailColor::speed, from), WithinRel(v, 1e-15));
        CHECK_THAT(orbit.of(TrailColor::radial_speed, from), WithinAbs(0.0, 1e-12));
        CHECK_THAT(orbit.of(TrailColor::acceleration, from), WithinRel(gm_earth / (r * r), 1e-14));
        CHECK_THAT(orbit.of(TrailColor::kinetic_energy, from), WithinRel(0.5 * v * v, 1e-15));
        CHECK_THAT(orbit.of(TrailColor::potential_energy, from), WithinRel(-gm_earth / r, 1e-15));
        // Kinetic plus potential: half the potential, as the virial theorem has it.
        CHECK_THAT(orbit.of(TrailColor::orbital_energy, from), WithinRel(-0.5 * gm_earth / r, 1e-14));
    }
    // Clock slowing: v^2/2 + GM/r over c^2, as clock_rate_offsets has it.
    stf::State state(2);
    state.position.set(0, orbit.position[0]);
    state.position.set(1, orbit.position[1]);
    state.velocity.set(0, orbit.velocity[0]);
    state.velocity.set(1, orbit.velocity[1]);
    std::array<double, 2> offsets{};
    stf::clock_rate_offsets(orbit.gm, state, offsets);
    CHECK_THAT(orbit.of(TrailColor::clock_slowing, 0), WithinRel(offsets[1], 1e-14));
    CHECK_THAT(orbit.of(TrailColor::clock_slowing, 0), WithinRel(1.5 * gm_earth / (r * stf::constants::c2), 1e-14));
}

TEST_CASE("a trail's quantities are measured from the body chosen", "[view][trails]") {
    Circular orbit;
    // Moving straight away, or straight closer.
    orbit.velocity[1] = Vec3(1000.0, 0.0, 0.0);
    CHECK_THAT(orbit.of(TrailColor::radial_speed, 0), WithinRel(1000.0, 1e-15));
    orbit.velocity[1] = Vec3(-1000.0, 0.0, 0.0);
    CHECK_THAT(orbit.of(TrailColor::radial_speed, 0), WithinRel(-1000.0, 1e-15));
    // Speed relative to a body that moves along with it is nothing.
    orbit.velocity[0] = orbit.velocity[1];
    CHECK_THAT(orbit.of(TrailColor::speed, 0), WithinAbs(0.0, 1e-12));
    CHECK_THAT(orbit.of(TrailColor::speed, stf::view::barycenter), WithinRel(1000.0, 1e-15));
    // Nothing is measured from the body itself, and the body's own colour is no quantity.
    CHECK(std::isnan(trail_value(TrailColor::distance, orbit.gm, orbit.position, orbit.velocity, 0, 0)));
    CHECK(std::isnan(orbit.of(TrailColor::body, 0)));
    // The orbital energy of two bodies about each other counts both masses.
    orbit.gm[1] = gm_earth;
    orbit.velocity = {Vec3::Zero(), Vec3::Zero()};
    CHECK_THAT(orbit.of(TrailColor::orbital_energy, 0), WithinRel(-2.0 * gm_earth / r, 1e-15));
    CHECK_THAT(orbit.of(TrailColor::potential_energy, 0), WithinRel(-gm_earth / r, 1e-15));
}

TEST_CASE("values of the quantities are written with their units", "[view][trails]") {
    using stf::view::describe_trail_value;
    // In the units every value of its measure is in (the Graph panel's axes too).
    CHECK(describe_trail_value(TrailColor::speed, 1022.0) == "1.022 km/s");
    CHECK(describe_trail_value(TrailColor::radial_speed, -12.5) == "-12.5 m/s");
    CHECK(describe_trail_value(TrailColor::acceleration, 0.00272) == "2.72 mm/s\u00b2");
    CHECK(describe_trail_value(TrailColor::orbital_energy, -3.93e5) == "-393 kJ/kg");
    CHECK(describe_trail_value(TrailColor::kinetic_energy, 4.4e8) == "440 MJ/kg");
    CHECK(describe_trail_value(TrailColor::clock_slowing, 1.0e-9) == "86.4 \u00b5s a day");
    CHECK(describe_trail_value(TrailColor::distance, 3.844e8) == "1.282 light-seconds");
    // Small values keep their digits: the pull of the Sun on Voyager 1, and on Proxima from
    // Alpha Centauri.
    CHECK(describe_trail_value(TrailColor::acceleration, 3.0e-7) == "300 nm/s\u00b2");
    CHECK(describe_trail_value(TrailColor::acceleration, 7.0e-11) == "70 pm/s\u00b2");
    CHECK(describe_trail_value(TrailColor::speed, std::nan("")) == "-");
}

TEST_CASE("the colour scale of the trails", "[view][trails]") {
    using stf::view::trail_scale_color;
    const auto same = [](stf::gfx::Color a, stf::gfx::Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
    // Cool at the bottom, warm at the top, and nothing beyond its ends.
    const stf::gfx::Color low = trail_scale_color(0.0, false);
    const stf::gfx::Color high = trail_scale_color(1.0, false);
    CHECK(low.b > low.r);
    CHECK(high.r > high.b);
    CHECK(same(trail_scale_color(-1.0, false), low));
    CHECK(same(trail_scale_color(2.0, false), high));
    CHECK(same(trail_scale_color(std::nan(""), false), low));
    // Two-sided: blue for coming closer, grey for neither, red for going away.
    const stf::gfx::Color middle = trail_scale_color(0.5, true);
    CHECK(middle.r == middle.g);
    CHECK(middle.g == middle.b);
    CHECK(trail_scale_color(0.0, true).b > trail_scale_color(0.0, true).r);
    CHECK(trail_scale_color(1.0, true).r > trail_scale_color(1.0, true).b);
}

TEST_CASE("a trail coloured by a quantity is drawn on its scale", "[view][trails]") {
    stf::Simulation simulation(*stf::make_scenario("earth-moon"));
    simulation.configure_history(4096, 1);
    for (int i = 0; i < 700; ++i) { // a month of hours: a whole orbit
        simulation.step();
    }
    stf::view::ViewSettings settings = stf::view::default_settings(simulation.scenario());
    settings.fabric.form = stf::view::FabricForm::none;
    settings.trail_fade = 1.0F;
    const stf::gfx::OrbitCamera camera = stf::view::frame_bodies(simulation.state(), settings);
    stf::gfx::SceneFrame frame;
    stf::view::SceneComposer composer;
    const auto compose = [&] {
        composer.compose(simulation, simulation.state(), simulation.time(), camera, settings, 1280, 720, frame);
    };
    const auto colors_of = [&](std::size_t strip) {
        std::set<std::uint32_t> colors;
        const stf::gfx::LineStrip& line = frame.line_strips[strip];
        for (std::uint32_t i = 0; i < line.count; ++i) {
            colors.insert(frame.line_points[line.first + i].color);
        }
        return colors;
    };

    SECTION("in the bodies' colours, there is no scale") {
        compose();
        CHECK_FALSE(composer.trail_legend().shown);
        CHECK(colors_of(1).size() == 1);
    }
    SECTION("the Moon's distance from the Earth goes from perigee to apogee") {
        settings.trail_color = TrailColor::distance;
        settings.trail_measured_from = 0;
        compose();
        const stf::view::TrailLegend& legend = composer.trail_legend();
        REQUIRE(legend.shown);
        CHECK(legend.color == TrailColor::distance);
        CHECK(legend.measured_from == 0);
        CHECK(legend.colored == stf::view::every_body);
        CHECK_FALSE(legend.two_sided);
        INFO("from " << legend.least / 1e3 << " to " << legend.most / 1e3 << " km");
        CHECK(legend.least > 3.5e8); // perigee about 363 000 km
        CHECK(legend.most < 4.1e8);  // apogee about 405 000 km
        CHECK(legend.most - legend.least > 2.0e7);
        CHECK(legend.lowest == legend.least);
        CHECK(legend.highest == legend.most);
        // The Earth's trail keeps its colour (nothing is measured from itself); the Moon's runs
        // through the scale.
        REQUIRE(frame.line_strips.size() == 2);
        CHECK(colors_of(0).size() == 1);
        CHECK(colors_of(1).size() > 20);
        // Its last point is where the Moon is now, in the colour of its distance now.
        const stf::gfx::LineStrip& moon = frame.line_strips[1];
        const double now = (simulation.state().position[1] - simulation.state().position[0]).norm();
        const stf::gfx::Color expected =
            stf::view::trail_scale_color((now - legend.lowest) / (legend.highest - legend.lowest), false);
        CHECK(frame.line_points[moon.first + moon.count - 1].color == expected.packed());
    }
    SECTION("a quantity with a sign is read on a scale with zero in the middle") {
        settings.trail_color = TrailColor::radial_speed;
        settings.trail_measured_from = 0;
        compose();
        const stf::view::TrailLegend& legend = composer.trail_legend();
        REQUIRE(legend.shown);
        CHECK(legend.two_sided);
        CHECK(legend.least < 0.0);
        CHECK(legend.most > 0.0);
        CHECK(legend.lowest == -legend.highest);
        CHECK(legend.highest == std::max(-legend.least, legend.most));
    }
    SECTION("one body's trail alone may be coloured") {
        settings.trail_color = TrailColor::speed;
        settings.trail_colored = 0;
        compose();
        const stf::view::TrailLegend& legend = composer.trail_legend();
        REQUIRE(legend.shown);
        CHECK(legend.colored == 0);
        CHECK(legend.measured_from == stf::view::barycenter);
        CHECK(colors_of(0).size() > 20);
        CHECK(colors_of(1).size() == 1);
    }
    SECTION("nothing to colour, no scale") {
        settings.trail_color = TrailColor::distance;
        settings.trail_measured_from = 1;
        settings.trail_colored = 1; // the Moon, measured from itself
        compose();
        CHECK_FALSE(composer.trail_legend().shown);
    }
    SECTION("no trails, no scale") {
        settings.trail_color = TrailColor::speed;
        settings.show_trails = false;
        compose();
        CHECK_FALSE(composer.trail_legend().shown);
    }
}

TEST_CASE("the eccentricity is that of the orbit through the body's position and velocity", "[view][trails]") {
    Circular orbit;
    CHECK_THAT(orbit.of(TrailColor::eccentricity, 0), WithinAbs(0.0, 1e-12));
    // At periapsis of an ellipse of eccentricity e, v^2 = GM (1 + e) / r.
    for (const double e : {0.0549, 0.5, 0.95}) {
        orbit.velocity[1] = Vec3(0.0, std::sqrt(gm_earth * (1.0 + e) / r), 0.0);
        CHECK_THAT(orbit.of(TrailColor::eccentricity, 0), WithinAbs(e, 1e-12));
        CHECK_THAT(orbit.of(TrailColor::eccentricity, stf::view::barycenter), WithinAbs(e, 1e-12));
    }
    CHECK(stf::view::describe_trail_value(TrailColor::eccentricity, 0.0549) == "0.0549");
}

TEST_CASE("a quantity is had at every recorded instant", "[view][trails]") {
    stf::Simulation simulation(*stf::make_scenario("sun-earth-moon"));
    simulation.configure_history(4096, 1);
    for (int i = 0; i < 100; ++i) {
        simulation.step();
    }
    const stf::History& history = simulation.history();
    std::vector<double> values{1.0, 2.0}; // replaced, whatever was there
    stf::view::quantity_series(history, simulation.gm(), TrailColor::distance, 2, 1, values);
    REQUIRE(values.size() == history.size());
    for (const std::size_t k : {std::size_t{0}, history.size() / 2, history.size() - 1}) {
        CHECK(values[k] == (history.position(k, 2) - history.position(k, 1)).norm());
    }
    // The newest is the simulation as it is.
    CHECK(values.back() == (simulation.state().position[2] - simulation.state().position[1]).norm());
    stf::view::quantity_series(history, simulation.gm(), TrailColor::distance, 1, 1, values);
    CHECK(std::isnan(values.front()));
}
