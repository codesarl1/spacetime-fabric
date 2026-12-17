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
#include <optional>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::view::Session;

namespace {

Session session_of(std::string_view key) {
    return Session(*stf::make_scenario(key));
}

// A corner of a line as the frame holds it: relative to the eye, in floats.
Vec3 as_vec3(const std::array<float, 3>& point) {
    return {double{point[0]}, double{point[1]}, double{point[2]}};
}

constexpr double hour = 3600.0;

} // namespace

TEST_CASE("a session starts at the scenario's epoch, looking at all of it", "[view][session]") {
    Session session = session_of("sun-earth-moon");
    CHECK(session.simulation().body_count() == 3);
    CHECK(session.display_time() == 0.0);
    CHECK(session.display_julian_date() == stf::constants::jd_j2000);
    CHECK(session.shown().position[1] == session.simulation().scenario().state.position[1]);
    CHECK(session.settings().focus_body == 0); // the Sun
    CHECK(session.camera().focus == session.shown().position[0]);

    const stf::gfx::SceneFrame& frame = session.compose(1280, 720);
    CHECK(frame.width == 1280);
    CHECK(frame.spheres.size() == 3);
    REQUIRE(session.markers().size() == 3);
    for (const stf::view::BodyMarker& marker : session.markers()) {
        CHECK(marker.in_front);
        CHECK(marker.screen.x > 0.0);
        CHECK(marker.screen.x < 1280.0);
    }
}

TEST_CASE("updating a session moves the simulation, the display and the camera together", "[view][session]") {
    Session session = session_of("earth-moon");
    session.settings().focus_body = 1; // follow the Moon
    const Vec3 moon_at_start = session.shown().position[1];

    // One real second at the default day per second.
    const stf::Pacer::Result result = session.update(1.0);
    CHECK(result.steps == 24);
    CHECK(session.last_update().steps == 24);
    CHECK(session.display_time() == 24.0 * hour);
    CHECK(session.display_julian_date() == stf::constants::jd_j2000 + 1.0);
    CHECK(session.simulation().time() == 24.0 * hour);
    // On a step boundary the state shown is the state computed.
    CHECK(session.shown().position[1] == session.simulation().state().position[1]);
    // The Moon covers about 88 000 km a day; the camera went with it.
    CHECK((session.shown().position[1] - moon_at_start).norm() > 5.0e7);
    CHECK(session.camera().focus == session.shown().position[1]);

    // A frame that ends between two steps shows a state between them.
    session.update(0.5 / 24.0); // half an hour of simulated time
    CHECK_THAT(session.display_time(), WithinRel(24.5 * hour, 1e-12));
    CHECK(session.simulation().time() == 25.0 * hour);
    const Vec3 shown = session.shown().position[1];
    const Vec3 before = session.simulation().previous_state().position[1];
    const Vec3 after = session.simulation().state().position[1];
    const double whole = (after - before).norm();
    CHECK_THAT((shown - before).norm(), WithinRel(0.5 * whole, 1e-3));
    CHECK_THAT((after - shown).norm(), WithinRel(0.5 * whole, 1e-3));
    CHECK(session.camera().focus == shown);
}

TEST_CASE("a paused session only moves when asked to step", "[view][session]") {
    Session session = session_of("earth-moon");
    session.pacer().set_paused(true);
    CHECK(session.update(3.0).steps == 0);
    CHECK(session.display_time() == 0.0);

    session.pacer().request_steps(1);
    CHECK(session.update(0.016).steps == 1);
    CHECK(session.display_time() == hour);
    CHECK(session.shown().position[1] == session.simulation().state().position[1]);
}

TEST_CASE("restarting returns to the start and keeps the view", "[view][session]") {
    Session session = session_of("earth-moon");
    const Vec3 moon_at_start = session.shown().position[1];
    session.camera().orbit(0.7, -0.2);
    session.camera().zoom(0.5);
    session.settings().body_scale = 20.0;
    const double yaw = session.camera().yaw;
    const double distance = session.camera().distance;
    session.update(2.0);
    session.pacer().request_steps(3);

    session.restart();
    CHECK(session.display_time() == 0.0);
    CHECK(session.simulation().time() == 0.0);
    CHECK(session.shown().position[1] == moon_at_start);
    CHECK(session.last_update().steps == 0);
    CHECK(session.camera().yaw == yaw);
    CHECK(session.camera().distance == distance);
    CHECK(session.settings().body_scale == 20.0);
    session.pacer().set_paused(true);
    CHECK(session.update(1.0).steps == 0); // the pending steps were dropped
}

TEST_CASE("loading another scenario starts afresh with its default view", "[view][session]") {
    Session session = session_of("earth-moon");
    session.pacer().set_time_warp(12'345.0);
    session.settings().body_scale = 20.0;
    session.settings().focus_body = 1;
    session.update(2.0);

    session.load(*stf::make_scenario("solar-system"));
    CHECK(session.simulation().body_count() == 11);
    CHECK(session.simulation().time() == 0.0);
    CHECK(session.display_time() == 0.0);
    CHECK(session.shown().size() == 11);
    CHECK(session.settings().body_scale == 1.0);
    CHECK(session.simulation().bodies()[static_cast<std::size_t>(session.settings().focus_body)].key == "sun");
    CHECK(session.pacer().time_warp() == 12'345.0); // the pace is the user's choice
    // Wide enough for Pluto, 40 times the Earth's distance from the Sun.
    CHECK(session.camera().distance > 40.0 * stf::constants::au);

    session.compose(800, 600);
    CHECK(session.markers().size() == 11);
}

TEST_CASE("the pace follows the scenario: an orbit takes as long to watch in each", "[view][session][pace]") {
    // A session starts at the pace that suits its scenario.
    CHECK(session_of("earth-moon").pacer().time_warp() == 86'400.0);
    CHECK(session_of("double-pulsar").pacer().time_warp() == 300.0);
    CHECK(session_of("sgr-a-star").pacer().time_warp() == 365.25 * 86'400.0);

    // Set to twice that, it is at twice what suits the next one.
    Session session = session_of("earth-moon");
    session.pacer().set_time_warp(2.0 * 86'400.0);
    session.load(*stf::make_scenario("double-pulsar"));
    CHECK(session.pacer().time_warp() == 600.0);
    session.load(*stf::make_scenario("oj-287"));
    CHECK(session.pacer().time_warp() == 200.0 * 86'400.0);
    session.load(*stf::make_scenario("solar-system"));
    CHECK(session.pacer().time_warp() == 2.0 * 86'400.0);
    // Between two that the same pace suits, it stays as it is to the last digit.
    session.pacer().set_time_warp(12'345.0);
    session.load(*stf::make_scenario("inner-planets"));
    CHECK(session.pacer().time_warp() == 12'345.0);
    // Paused stays paused.
    session.pacer().set_paused(true);
    session.load(*stf::make_scenario("hulse-taylor"));
    CHECK(session.pacer().paused());
    CHECK_THAT(session.pacer().time_warp(), WithinRel(12'345.0 * 1800.0 / 86'400.0, 1e-12));

    // A what-if of the same scenario keeps the pace: it is the same system.
    Session moon = session_of("earth-moon");
    moon.pacer().set_time_warp(5000.0);
    REQUIRE(stf::view::apply(moon, {.body = 1, .around = 0, .speed = 1.2}));
    CHECK(moon.pacer().time_warp() == 5000.0);
    moon.revert();
    CHECK(moon.pacer().time_warp() == 5000.0);
}

TEST_CASE("the camera can be pointed at any body or at the barycentre", "[view][session]") {
    Session session = session_of("sun-earth-moon");
    const double distance = session.camera().distance;
    const double yaw = session.camera().yaw;

    session.focus_on(2);
    CHECK(session.settings().focus_body == 2);
    CHECK(session.camera().focus == session.shown().position[2]);
    CHECK(session.camera().distance == distance);
    CHECK(session.camera().yaw == yaw);

    session.focus_on(stf::view::barycenter);
    CHECK(session.camera().focus == Vec3::Zero());
    session.focus_on(17); // no such body
    CHECK(session.settings().focus_body == stf::view::barycenter);

    // Zoomed in on the Moon, "frame all" backs out to show everything around it.
    session.focus_on(2);
    session.camera().distance = 1.0e7;
    session.camera().orbit(1.0, 0.0);
    const double turned = session.camera().yaw;
    session.frame_all();
    CHECK(session.camera().distance > stf::constants::au);
    CHECK(session.camera().yaw == turned);
    session.compose(800, 600);
    for (const stf::view::BodyMarker& marker : session.markers()) {
        CHECK(marker.in_front);
    }
}

TEST_CASE("a panned view goes on following its body, and is recentred on request", "[view][session]") {
    Session session = session_of("sun-earth-moon");
    session.focus_on(1);
    session.camera().distance = 2.0e9;
    session.settings().fabric.depth = 0.0; // a level sheet: things are drawn where they are
    session.compose(1200, 800);            // the sheet of this picture is the plane the view slides along
    REQUIRE(session.legend().shown);

    session.pan(120.0, -40.0, 800.0);
    const Vec3 offset = session.settings().focus_offset;
    CHECK(offset.norm() > 1.0e8);
    CHECK_THAT(offset.dot(session.legend().normal), WithinAbs(0.0, 1.0)); // along the sheet's plane
    CHECK((session.camera().focus - (session.shown().position[1] + offset)).norm() < 1.0);
    // The Earth is now where the mouse dragged it: to the right of and above the middle.
    session.compose(1200, 800);
    CHECK(session.markers()[1].screen.x > 600.0 + 100.0);
    CHECK(session.markers()[1].screen.y < 400.0 - 30.0);
    // A second drag adds to the first.
    session.pan(-120.0, 40.0, 800.0);
    CHECK(session.settings().focus_offset.norm() < 1.0);
    session.pan(120.0, -40.0, 800.0);

    // Time passes: the camera stays beside the Earth as the Earth moves on.
    session.pacer().set_time_warp(86'400.0);
    session.pacer().set_paused(false);
    const Vec3 earth_before = session.shown().position[1];
    session.update(0.5);
    CHECK((session.shown().position[1] - earth_before).norm() > 1.0e8);
    CHECK((session.settings().focus_offset - offset).norm() < 1.0);
    CHECK((session.camera().focus - (session.shown().position[1] + offset)).norm() < 1.0);

    // Without a sheet the view moves across itself instead.
    session.settings().fabric.form = stf::view::FabricForm::none;
    session.compose(1200, 800);
    session.recentre();
    session.pan(0.0, 50.0, 800.0);
    const Vec3 across = session.settings().focus_offset;
    CHECK_THAT(across.dot(session.camera().forward()), WithinAbs(0.0, 1.0));
    CHECK_THAT(across.dot(session.camera().up()), WithinRel(across.norm(), 1e-9));

    // Looking straight at the body again: on request, on following another, on framing all.
    session.recentre();
    CHECK(session.settings().focus_offset == Vec3::Zero());
    CHECK(session.camera().focus == session.shown().position[1]);
    session.pan(30.0, 30.0, 800.0);
    session.focus_on(2);
    CHECK(session.settings().focus_offset == Vec3::Zero());
    CHECK(session.camera().focus == session.shown().position[2]);
    session.pan(30.0, 30.0, 800.0);
    session.frame_all();
    CHECK(session.settings().focus_offset == Vec3::Zero());
    CHECK(session.camera().focus == session.shown().position[2]);
    // And a new scenario starts unpanned.
    session.pan(30.0, 30.0, 800.0);
    session.load(*stf::make_scenario("earth-moon"));
    CHECK(session.settings().focus_offset == Vec3::Zero());
}

TEST_CASE("a session's camera can be turned to the standard views", "[view][session]") {
    Session session = session_of("earth-moon");
    const Vec3 focus = session.camera().focus;
    const double distance = session.camera().distance;
    session.look_from(stf::view::Outlook::above);
    CHECK(session.camera().orthographic);
    CHECK_THAT(session.camera().pitch, WithinAbs(1.5707963267948966, 1e-15));
    session.look_from(stf::view::Outlook::isometric);
    CHECK(session.camera().orthographic);
    session.look_from(stf::view::Outlook::oblique);
    CHECK_FALSE(session.camera().orthographic);
    CHECK(session.camera().focus == focus);
    CHECK(session.camera().distance == distance);
    // Every body is still in the picture in each of them.
    for (const auto outlook : {stf::view::Outlook::above, stf::view::Outlook::side, stf::view::Outlook::isometric}) {
        session.look_from(outlook);
        session.compose(800, 600);
        for (const stf::view::BodyMarker& marker : session.markers()) {
            CHECK(marker.in_front);
            CHECK(marker.screen.x > 0.0);
            CHECK(marker.screen.x < 800.0);
            CHECK(marker.screen.y > 0.0);
            CHECK(marker.screen.y < 600.0);
        }
    }
}

TEST_CASE("bodies can be picked in the picture", "[view][session]") {
    Session session = session_of("earth-moon");
    session.compose(1280, 720);
    const stf::view::BodyMarker earth = session.markers()[0];
    const stf::view::BodyMarker moon = session.markers()[1];

    CHECK(session.body_at(earth.screen.x, earth.screen.y) == std::optional<std::size_t>(0));
    CHECK(session.body_at(moon.screen.x + 2.0, moon.screen.y - 1.0) == std::optional<std::size_t>(1));
    // Just outside the Moon's marker, within reach.
    CHECK(session.body_at(moon.screen.x + moon.radius_pixels + 5.0, moon.screen.y) == std::optional<std::size_t>(1));
    // Too far from anything.
    CHECK_FALSE(session.body_at(moon.screen.x + moon.radius_pixels + 30.0, moon.screen.y - 40.0).has_value());
    CHECK_FALSE(session.body_at(3.0, 3.0).has_value());

    // Two bodies in reach: the nearer wins.
    session.focus_on(1);
    session.camera().distance = 1.0e12; // from so far that both markers overlap
    session.compose(1280, 720);
    const stf::view::BodyMarker far_moon = session.markers()[1];
    CHECK(session.body_at(far_moon.screen.x, far_moon.screen.y) == std::optional<std::size_t>(1));
}

TEST_CASE("the camera stands on the sheet, however the sheet lies", "[view][session]") {
    Session session = session_of("earth-moon");
    session.pacer().set_time_warp(86'400.0);
    stf::view::FabricSettings& fabric = session.settings().fabric;
    fabric.plane = stf::view::SheetPlane::across_two_bodies;
    fabric.plane_body_a = 0;
    fabric.plane_body_b = 1;
    fabric.flatten = false;

    // Seen from above, the camera looks straight down the line from the Moon to the Earth:
    // the Moon is in front of the Earth, in the middle of the picture. And it stays there as
    // the Moon goes round, a quarter of its orbit in a week.
    session.look_from(stf::view::Outlook::above);
    Vec3 first_direction = Vec3::Zero();
    for (int day = 0; day <= 7; ++day) {
        CAPTURE(day);
        session.update(day == 0 ? 0.0 : 1.0);
        session.compose(800, 600);
        const Vec3 to_moon = (session.shown().position[1] - session.shown().position[0]).normalized();
        CHECK((session.camera().ground.col(2) - to_moon).norm() < 1e-12);
        CHECK((session.camera().forward() + to_moon).norm() < 1e-12);
        const stf::view::BodyMarker& earth = session.markers()[0];
        const stf::view::BodyMarker& moon = session.markers()[1];
        REQUIRE((earth.in_front && moon.in_front));
        CHECK(std::abs(moon.screen.x - earth.screen.x) < 0.01);
        CHECK(std::abs(moon.screen.y - earth.screen.y) < 0.01);
        CHECK(moon.screen.range < earth.screen.range);
        if (day == 0) {
            first_direction = to_moon;
        }
    }
    CHECK(first_direction.dot((session.shown().position[1] - session.shown().position[0]).normalized()) < 0.3);

    // Changing the plane takes effect with the next picture, without waiting for an update.
    fabric.plane = stf::view::SheetPlane::ecliptic;
    session.compose(800, 600);
    CHECK(session.camera().ground == stf::Mat3::Identity());
    fabric.plane = stf::view::SheetPlane::across_two_bodies;
    session.refocus();
    CHECK(session.camera().ground != stf::Mat3::Identity());
    // Without a sheet the ground is the ecliptic again.
    fabric.form = stf::view::FabricForm::lattice;
    session.update(0.0);
    CHECK(session.camera().ground == stf::Mat3::Identity());
}

TEST_CASE("a session works out the cut through its sheet when asked to, and draws its line", "[view][session]") {
    Session session = session_of("sun-earth-moon");
    session.settings().show_trails = false;
    // By default: not asked for. The cut would run from the heaviest body through the next heaviest.
    CHECK_FALSE(session.settings().section.shown);
    CHECK(session.settings().section.body_a == 0);
    CHECK(session.settings().section.body_b == 1);
    CHECK(session.settings().section.without == -1);
    const stf::gfx::SceneFrame& without = session.compose(800, 600);
    CHECK_FALSE(session.section().has_value());
    CHECK(without.line_strips.empty());

    session.settings().section.shown = true;
    const stf::gfx::SceneFrame& frame = session.compose(800, 600);
    REQUIRE(session.section().has_value());
    const stf::view::SheetSection& section = *session.section();
    CHECK(section.through_a == 0);
    CHECK(section.through_b == 1);
    REQUIRE(session.sheet().has_value());
    const stf::view::SheetSection again =
        stf::view::cut_sheet(*session.sheet(), session.shown(), session.settings().section);
    CHECK(section.along == again.along);
    CHECK(section.depth == again.depth);

    // Its line is one strip on the sheet: the samples of the cut, in order, in the plane
    // (the renderer moves them onto the surface), relative to the eye.
    REQUIRE(frame.line_strips.size() == 1);
    const stf::gfx::LineStrip& strip = frame.line_strips[0];
    CHECK(strip.on_sheet);
    REQUIRE(strip.count == section.along.size()); // the whole cut is within the sheet here
    const Vec3 eye = session.drawn_camera().eye();
    for (const std::size_t i : {std::size_t{0}, std::size_t{strip.count / 2}, std::size_t{strip.count - 1}}) {
        const Vec3 expected = section.point(section.along[i]) - eye;
        CHECK((as_vec3(frame.line_points[strip.first + i].position) - expected).norm() < 1.0e-6 * expected.norm());
    }
    CHECK((frame.line_points[strip.first].color >> 24U) > 200); // nearly opaque from end to end

    // Where the sheet does not reach, the line is not drawn; the cut itself is whole.
    session.focus_on(1);
    session.camera().distance = 2.0e9; // the sheet is 6 million km in radius, the cut 200 million long
    const stf::gfx::SceneFrame& near_earth = session.compose(800, 600);
    REQUIRE(session.section().has_value());
    CHECK(session.section()->along.front() < -4.0e10);
    REQUIRE(near_earth.line_strips.size() == 1);
    CHECK(near_earth.line_strips[0].count < session.section()->along.size());
    CHECK(near_earth.line_strips[0].count > 10);
    const double reach = session.sheet()->layout.radius;
    const Vec3 drawn_eye = session.drawn_camera().eye();
    for (std::uint32_t i = 0; i < near_earth.line_strips[0].count; ++i) {
        const Vec3 world = as_vec3(near_earth.line_points[near_earth.line_strips[0].first + i].position) + drawn_eye;
        REQUIRE((world - session.sheet()->layout.origin).norm() < reach);
    }

    // With no sheet there is nothing to cut.
    session.settings().fabric.form = stf::view::FabricForm::lattice;
    session.compose(800, 600);
    CHECK_FALSE(session.section().has_value());
    session.settings().fabric.form = stf::view::FabricForm::none;
    CHECK(session.compose(800, 600).line_strips.empty());
    CHECK_FALSE(session.section().has_value());
}
