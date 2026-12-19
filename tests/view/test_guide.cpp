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

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::view::Guide;
using stf::view::GuideFacts;
using stf::view::Session;

namespace {

constexpr std::uint32_t width = 1200;
constexpr std::uint32_t height = 800;

Session session_of(std::string_view scenario) {
    return Session(*stf::make_scenario(scenario));
}

} // namespace

TEST_CASE("the guide has six steps, each with a title and a text", "[view][guide]") {
    const std::span<const stf::view::GuideStep> steps = stf::view::guide_steps();
    REQUIRE(steps.size() == 6);
    CHECK(stf::view::guide_introduction().size() > 100);
    const Session session = session_of("earth-moon");
    const GuideFacts facts = stf::view::guide_facts(session);
    for (const stf::view::GuideStep& step : steps) {
        CAPTURE(step.title);
        CHECK_FALSE(step.title.empty());
        CHECK(step.text.size() > 300);
        // Every word in braces is one that is filled in: none is left over, in text or title.
        for (const std::string& filled : {stf::view::fill(step.text, facts), stf::view::fill(step.title, facts)}) {
            CHECK(filled.find('{') == std::string::npos);
            CHECK(filled.find('}') == std::string::npos);
        }
        // Paragraphs are separated by one blank line, and nothing ends in a space.
        CHECK(step.text.find("\n\n\n") == std::string_view::npos);
        CHECK(step.text.find(" \n") == std::string_view::npos);
        CHECK(step.text.back() == '.');
    }
    // The steps that need them quote the numbers of the scene.
    CHECK(steps[0].text.contains("{distance}"));
    CHECK(steps[1].text.contains("{lost}"));
    // The second says what is drawn there, and points on to the slice of the third.
    CHECK(steps[1].text.contains("spheres"));
    CHECK(steps[1].text.contains("bright ring"));
    CHECK(steps[2].text.contains("bright rings of the last step"));
    CHECK(steps[4].text.contains("{energy}"));
    CHECK(steps[4].text.contains("{escape}"));
    CHECK(steps[4].text.contains("{speed}"));
    CHECK(steps[4].text.contains("{share}"));
    CHECK(steps[5].text.contains("{distance}"));
}

TEST_CASE("the guide quotes the simulation's own numbers", "[view][guide]") {
    SECTION("the Moon around the Earth") {
        const Session session = session_of("earth-moon");
        const GuideFacts facts = stf::view::guide_facts(session);
        REQUIRE(facts.big == 0);
        REQUIRE(facts.small == 1);
        CHECK(facts.big_name == "Earth");
        CHECK(facts.small_name == "Moon");
        const stf::State& state = session.shown();
        CHECK(facts.distance == (state.position[1] - state.position[0]).norm());
        CHECK(facts.speed == (state.velocity[1] - state.velocity[0]).norm());
        // What everyone knows of the Moon: 384 400 km away within a tenth, at about 1 km/s.
        CHECK_THAT(facts.distance, WithinRel(3.844e8, 0.1));
        CHECK_THAT(facts.speed, WithinRel(1022.0, 0.1));
        // To leave from there takes the square root of two times the speed of a circular
        // orbit; the Moon's orbit is nearly one, so it has about half the energy.
        const double mu = session.simulation().scenario().gm[0] + session.simulation().scenario().gm[1];
        CHECK_THAT(facts.escape_speed, WithinRel(std::sqrt(2.0 * mu / facts.distance), 1e-14));
        // The energy is that of the two wells together, half the square of the escape speed:
        // the Earth's alone, c^2 times the clock slowing there, and the Moon's 1/81.3 of it.
        CHECK_THAT(facts.energy_to_leave, WithinRel(mu / facts.distance, 1e-14));
        CHECK_THAT(facts.energy_to_leave, WithinRel(0.5 * facts.escape_speed * facts.escape_speed, 1e-14));
        CHECK_THAT(facts.energy_to_leave / (facts.slowing * stf::constants::c2), WithinRel(1.0 + 1.0 / 81.3, 1e-4));
        CHECK_THAT(facts.energy_to_leave, WithinRel(1.04e6, 0.1));
        CHECK_THAT(facts.energy_share, WithinRel(facts.speed * facts.speed / (2.0 * mu / facts.distance), 1e-14));
        CHECK_THAT(facts.energy_share, WithinAbs(0.5, 0.06));
        CHECK(facts.speed < facts.escape_speed);
        // A clock at the Moon's distance from the Earth loses a microsecond a day to it.
        CHECK_THAT(facts.slowing,
                   WithinRel(session.simulation().scenario().gm[0] / (stf::constants::c2 * facts.distance), 1e-14));
        CHECK_THAT(facts.slowing * 86'400.0, WithinRel(1.0e-6, 0.1));
    }
    SECTION("the orbit the diagnostics follow, whichever it is") {
        Session session = session_of("sun-earth-moon");
        GuideFacts facts = stf::view::guide_facts(session);
        CHECK(facts.big_name == "Earth"); // the scenario's own choice: the Moon around the Earth
        CHECK(facts.small_name == "Moon");
        session.settings().orbit_body = 1;
        session.settings().orbit_around = 0;
        facts = stf::view::guide_facts(session);
        CHECK(facts.big_name == "Sun");
        CHECK(facts.small_name == "Earth");
        CHECK_THAT(facts.distance, WithinRel(stf::constants::au, 0.02));
        CHECK_THAT(facts.speed, WithinRel(29.78e3, 0.02));
        CHECK_THAT(facts.escape_speed, WithinRel(42.1e3, 0.02));
    }
    SECTION("with no orbit chosen: the heaviest body and its nearest neighbour") {
        Session session = session_of("sun-earth-moon");
        session.settings().orbit_body = GENERATE(-1, 1, 7);
        session.settings().orbit_around = GENERATE(-1, 1);
        const GuideFacts facts = stf::view::guide_facts(session);
        CHECK(facts.big == 0);
        CHECK(facts.small >= 1); // the Earth or the Moon, whichever is nearer the Sun now
        const stf::State& state = session.shown();
        const double other = (state.position[static_cast<std::size_t>(3 - facts.small)] - state.position[0]).norm();
        CHECK(facts.distance <= other);
    }
}

TEST_CASE("the guide's numbers are worded for reading", "[view][guide]") {
    using stf::view::describe_energy;
    using stf::view::describe_speed;
    using stf::view::describe_time_lost_daily;
    CHECK(describe_speed(1022.4) == "1.02 km/s");
    CHECK(describe_speed(29'784.0) == "29.8 km/s");
    CHECK(describe_speed(617'700.0) == "618 km/s");
    CHECK(describe_speed(410.0) == "410 m/s");
    CHECK(describe_speed(7.251) == "7.25 m/s");
    CHECK(describe_speed(999.6) == "1.00 km/s");
    CHECK(describe_speed(99.97) == "100 m/s"); // rounded first, then written
    CHECK(describe_speed(9.996) == "10.0 m/s");
    CHECK(describe_energy(1.0497e6) == "1.05 MJ");
    CHECK(describe_energy(62.6e3) == "62.6 kJ");
    CHECK(describe_energy(8.87e8) == "887 MJ");
    CHECK(describe_energy(1.9e11) == "190 GJ");
    CHECK(describe_energy(12.0) == "12.0 J");
    CHECK(describe_time_lost_daily(1.15e-11) == "990 ns");
    CHECK(describe_time_lost_daily(1.157e-11) == "1.0 \u00b5s");
    CHECK(describe_time_lost_daily(999.4e-9 / 86'400.0) == "1.0 \u00b5s"); // not "1000 ns"
    CHECK(describe_time_lost_daily(1.2e-10) == "10 \u00b5s");
    CHECK(describe_time_lost_daily(2.55e-8) == "2.2 ms");
    CHECK(describe_time_lost_daily(6.96e-10) == "60 \u00b5s");
    CHECK(describe_time_lost_daily(3.0e-15) == "0.3 ns");
    // Beyond milliseconds, seconds, minutes and hours: the star S2 near Sagittarius A*, and
    // the black holes of OJ 287. Energies likewise beyond gigajoules.
    CHECK(describe_time_lost_daily(3.54e-4) == "31 s");
    CHECK(describe_time_lost_daily(0.0694) == "1.7 h");
    CHECK(describe_time_lost_daily(0.0115) == "17 min");
    CHECK(describe_time_lost_daily(1.1574e-5) == "1.0 s"); // not "1000 ms"
    CHECK(describe_energy(6.3e15) == "6.30 PJ");
    CHECK(describe_energy(-2.4e12) == "-2.40 TJ");
    // (The units an axis is marked in.)
    CHECK(stf::view::axis_unit(6.4e8).name == "thousand km");
    CHECK(stf::view::axis_unit(6.4e8).metres == 1.0e6);
    CHECK(stf::view::axis_unit(2.0e11).name == "au");
    CHECK(stf::view::axis_unit(2.0e11).metres == stf::constants::au);
    CHECK(stf::view::axis_unit(0.04 * stf::constants::au).name == "million km");
    CHECK(stf::view::axis_unit(5.0e6).name == "km");
    CHECK(stf::view::axis_unit(-5.0e6).metres == 1.0e3);
    CHECK(stf::view::axis_unit(900.0).name == "m");
    CHECK(stf::view::axis_unit(0.0).metres == 1.0);

    GuideFacts facts;
    facts.big_name = "Earth";
    facts.small_name = "Moon";
    facts.distance = 3.844e8;
    facts.speed = 1022.0;
    facts.escape_speed = 1449.0;
    facts.energy_to_leave = 1.05e6;
    facts.energy_share = 0.4975;
    facts.slowing = 1.15e-11;
    CHECK(stf::view::fill("{Small} goes round {big}; {Big} holds {small}.", facts) ==
          "The Moon goes round the Earth; The Earth holds the Moon.");
    CHECK(stf::view::fill("{distance}, {speed} of {escape}: {share} percent of {energy}; {lost} a day", facts) ==
          "384 400 km, 1.02 km/s of 1.45 km/s: 50 percent of 1.05 MJ; 990 ns a day");
    CHECK(stf::view::fill("{unknown} and { are left as they are", facts) == "{unknown} and { are left as they are");
    // Names that take no article in English.
    facts.big_name = "Sun";
    facts.small_name = "Mercury";
    CHECK(stf::view::fill("{Small} goes round {big}.", facts) == "Mercury goes round the Sun.");
}

TEST_CASE("the guide's second step has shells to show in every scenario", "[view][guide][shells]") {
    int around_both = 0;
    int each_its_own = 0;
    for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
        CAPTURE(info.key);
        Session session = session_of(info.key);
        session.update(0.0);
        const GuideFacts facts = stf::view::guide_facts(session);
        REQUIRE(facts.big >= 0);
        Guide guide;
        guide.start(session, 1);
        session.compose(width, height);
        const stf::view::ShellLegend& shells = session.shell_legend();
        CHECK(shells.shown);
        CHECK(shells.local_to == facts.big);
        CAPTURE(shells.shells.size());
        REQUIRE(shells.shells.size() >= 3); // an onion has layers
        // The innermost is well inside the small body's distance: on a shell at the distance
        // r from the large one clocks run slow by GM / (c^2 r), which where the small one is,
        // is facts.slowing.
        CHECK(shells.shells.back().slowing > 2.0 * facts.slowing);
        // Around a body far heavier than its companion the outermost has the companion
        // inside it. Of two that are alike each has its own, and the shells around both are
        // not closed in the view of one falling with the first: they are not drawn.
        const stf::Scenario& scenario = session.simulation().scenario();
        const double ratio =
            scenario.gm[static_cast<std::size_t>(facts.small)] / scenario.gm[static_cast<std::size_t>(facts.big)];
        CAPTURE(ratio);
        if (ratio < 0.05) { // the Moon is an eighty-first of the Earth
            CHECK(shells.shells.front().slowing < facts.slowing);
            ++around_both;
        } else {
            CHECK(shells.shells.front().slowing > 0.5 * facts.slowing);
            ++each_its_own;
        }
    }
    CHECK(around_both >= 5);
    CHECK(each_its_own >= 4);
}

TEST_CASE("each step of the guide sets its scene, with both bodies in the picture", "[view][guide]") {
    const std::string_view scenario = GENERATE("earth-moon", "sun-earth-moon", "solar-system");
    CAPTURE(scenario);
    Session session = session_of(scenario);
    session.update(0.0);
    Guide guide;
    CHECK_FALSE(guide.running());
    const GuideFacts facts = stf::view::guide_facts(session);
    REQUIRE(facts.big >= 0);
    const auto big = static_cast<std::size_t>(facts.big);
    const auto small = static_cast<std::size_t>(facts.small);

    for (std::size_t step = 0; step < 6; ++step) {
        CAPTURE(step);
        guide.start(session, step); // the first time it starts; after that it only goes to the step
        session.compose(width, height);
        REQUIRE(guide.running());
        CHECK(guide.step() == step);
        const stf::view::ViewSettings& settings = session.settings();
        const stf::view::FabricSettings& fabric = settings.fabric;
        const stf::gfx::OrbitCamera& camera = session.camera();

        // The camera follows the large body from 3.2 times the distance between the two: from
        // 5 times in the last scene, where the small one is high above the sheet.
        CHECK(settings.focus_body == facts.big);
        CHECK(settings.focus_offset.isZero());
        CHECK(settings.trail_frame == facts.big);
        CHECK_THAT(camera.distance, WithinRel((step == 5 ? 5.0 : 3.2) * facts.distance, 1e-12));
        CHECK((camera.focus - session.shown().position[big]).norm() < 1.0e-6 * facts.distance);

        using stf::view::FabricForm;
        using stf::view::SheetPlane;
        switch (step) {
        case 0:
            CHECK(fabric.form == FabricForm::none);
            CHECK_FALSE(camera.orthographic);
            break;
        case 1: {
            // The surfaces on which the number is the same: around the large body, as found
            // falling with it, whole and with the ring in which each crosses the plane
            // through the two.
            CHECK(fabric.form == FabricForm::shells);
            CHECK(fabric.frame == stf::view::FieldFrame::local);
            CHECK_FALSE(fabric.shell_cut);
            CHECK(fabric.plane == SheetPlane::two_bodies);
            CHECK_FALSE(camera.orthographic);
            const stf::view::ShellLegend& shells = session.shell_legend();
            CHECK(shells.shown);
            CHECK(shells.local_to == facts.big);
            CHECK(shells.shells.size() >= 3); // an onion has layers
            CHECK_FALSE(session.legend().shown);
            CHECK_FALSE(session.lattice_legend().shown);
            // The small body is inside the outermost of them, and the innermost is well
            // inside its distance: on a shell at the distance r clocks run slow by GM / (c^2 r),
            // which where the small one is, is facts.slowing.
            REQUIRE(session.shells().has_value());
            CHECK(shells.shells.front().slowing < facts.slowing);
            CHECK(shells.shells.back().slowing > 2.0 * facts.slowing);
            break;
        }
        case 2:
            CHECK(fabric.form == FabricForm::sheet);
            CHECK(fabric.depth == 0.0); // a flat map
            CHECK_FALSE(fabric.show_flat_grid);
            CHECK(camera.orthographic);
            CHECK(camera.pitch == stf::gfx::OrbitCamera::pitch_limit);
            // The map the right way up: the sheet's first axis to the right, its second up.
            REQUIRE(session.sheet().has_value());
            CHECK((camera.right() - session.sheet()->layout.axis_u).norm() < 1e-12);
            CHECK((camera.up() - session.sheet()->layout.axis_v).norm() < 1e-12);
            break;
        case 3:
            CHECK(fabric.form == FabricForm::sheet);
            CHECK(fabric.depth > 0.1);
            CHECK(fabric.show_flat_grid);
            CHECK(camera.orthographic);
            CHECK_THAT(camera.pitch, WithinAbs(std::atan(std::sqrt(0.5)), 1e-12));
            break;
        case 4:
            CHECK(fabric.form == FabricForm::sheet);
            CHECK(settings.section.shown);
            CHECK(settings.section.body_a == facts.big);
            CHECK(settings.section.body_b == facts.small);
            CHECK_FALSE(camera.orthographic);
            break;
        default:
            CHECK(fabric.form == FabricForm::sheet);
            CHECK(fabric.plane == SheetPlane::across_two_bodies);
            CHECK_FALSE(fabric.flatten);
            CHECK_FALSE(camera.orthographic);
            CHECK_THAT(camera.pitch, WithinAbs(0.35, 1e-12));
            break;
        }
        if (step >= 2) {
            // The slice is laid through the two bodies (or, at the end, across the line between them).
            CHECK(fabric.plane_body_a == facts.big);
            CHECK(fabric.plane_body_b == facts.small);
            CHECK(fabric.frame == stf::view::FieldFrame::local);
            if (step < 5) {
                CHECK(fabric.plane == SheetPlane::two_bodies);
                CHECK(fabric.flatten);
            }
        }
        if (step != 4) {
            CHECK_FALSE(settings.section.shown);
        }

        // Both bodies are in the picture, well inside its edges.
        for (const std::size_t body : {big, small}) {
            CAPTURE(body);
            const stf::view::BodyMarker& marker = session.markers()[body];
            REQUIRE(marker.in_front);
            CHECK(marker.screen.x > 0.05 * width);
            CHECK(marker.screen.x < 0.95 * width);
            CHECK(marker.screen.y > 0.05 * height);
            CHECK(marker.screen.y < 0.95 * height);
        }
        const stf::view::BodyMarker& big_marker = session.markers()[big];
        const stf::view::BodyMarker& small_marker = session.markers()[small];
        const double apart =
            std::hypot(small_marker.screen.x - big_marker.screen.x, small_marker.screen.y - big_marker.screen.y);
        CHECK(apart > 0.1 * height); // and not on top of one another in the picture
        if (step == 5) {
            // In the last scene the small body is straight above the large one: over the
            // middle of its well, and no nearer than it really is.
            CHECK(std::abs(small_marker.screen.x - big_marker.screen.x) < 0.01 * height);
            CHECK(small_marker.screen.y < big_marker.screen.y - 0.1 * height);
            CHECK(small_marker.screen.y > 0.2 * height); // clear of what is written across the top of the picture
            REQUIRE(session.sheet().has_value());
            const stf::gfx::SheetDescription sheet = session.sheet()->description();
            const Vec3 between = session.shown().position[small] - session.shown().position[big];
            CHECK((sheet.normal - between.normalized()).norm() < 1e-12);
            const Vec3 drawn_between = session.drawn_position(session.shown().position[small]) -
                                       session.drawn_position(session.shown().position[big]);
            CHECK((drawn_between - between).norm() < 1.0e-3 * between.norm());
        }
    }
    // Beyond the last step: the last.
    guide.go(session, 99);
    CHECK(guide.step() == 5);
}

TEST_CASE("leaving the guide puts the view back as it was", "[view][guide]") {
    Session session = session_of("sun-earth-moon");
    session.update(0.0);
    session.focus_on(1);
    session.camera().distance = 7.0e9;
    session.camera().yaw = 2.1;
    session.camera().pitch = 0.9;
    session.camera().orthographic = true;
    session.settings().fabric.depth = 0.2;
    session.settings().fabric.plane = stf::view::SheetPlane::ecliptic;
    session.settings().body_scale = 12.0;
    session.settings().show_trails = false;
    session.compose(width, height);
    session.pan(40.0, -25.0, height);
    const stf::view::ViewSettings settings_before = session.settings();
    const stf::gfx::OrbitCamera camera_before = session.camera();

    Guide guide;
    guide.leave(session); // not running: nothing happens
    CHECK(session.camera().yaw == 2.1);
    guide.start(session);
    CHECK(guide.step() == 0);
    CHECK(session.settings().body_scale == 12.0); // the sizes of things are the user's in the guide too
    for (std::size_t step = 0; step < 6; ++step) {
        guide.go(session, step);
        session.update(1.0 / 60.0);
        session.compose(width, height);
        session.camera().orbit(0.3, -0.1); // the user looks around
    }
    guide.start(session, 2); // starting again while it runs does not forget the view to put back
    guide.leave(session);
    CHECK_FALSE(guide.running());

    const stf::view::ViewSettings& settings = session.settings();
    CHECK(settings.focus_body == settings_before.focus_body);
    CHECK(settings.focus_offset == settings_before.focus_offset);
    CHECK(settings.fabric.form == settings_before.fabric.form);
    CHECK(settings.fabric.plane == settings_before.fabric.plane);
    CHECK(settings.fabric.depth == settings_before.fabric.depth);
    CHECK(settings.fabric.flatten == settings_before.fabric.flatten);
    CHECK(settings.fabric.show_flat_grid == settings_before.fabric.show_flat_grid);
    CHECK(settings.fabric.lattice_strength == settings_before.fabric.lattice_strength);
    CHECK(settings.show_trails == settings_before.show_trails);
    CHECK(settings.trail_frame == settings_before.trail_frame);
    CHECK(settings.body_scale == settings_before.body_scale);
    CHECK(settings.section.shown == settings_before.section.shown);
    CHECK(settings.orbit_body == settings_before.orbit_body);
    const stf::gfx::OrbitCamera& camera = session.camera();
    CHECK(camera.yaw == camera_before.yaw);
    CHECK(camera.pitch == camera_before.pitch);
    CHECK(camera.distance == camera_before.distance);
    CHECK(camera.orthographic == camera_before.orthographic);
    // It looks at the body it followed, as far beside it as before: where that body is now.
    CHECK((camera.focus - (session.shown().position[1] + settings_before.focus_offset)).norm() < 1.0);

    SECTION("unless another scenario was loaded meanwhile: then that scenario's view stays") {
        guide.start(session, 3);
        CHECK_FALSE(guide.stale(session));
        session.load(*stf::make_scenario("earth-moon"));
        CHECK(guide.stale(session));
        const stf::view::ViewSettings loaded = session.settings();
        guide.leave(session);
        CHECK_FALSE(guide.running());
        CHECK_FALSE(guide.stale(session));
        CHECK(session.settings().focus_body == loaded.focus_body);
        CHECK(session.settings().fabric.depth == loaded.fabric.depth);
        CHECK(session.simulation().body_count() == 2);
    }
    SECTION("and if the guide goes on in that scenario, it is that scenario's view that is put back") {
        guide.start(session, 3);
        session.load(*stf::make_scenario("earth-moon"));
        session.update(0.0);
        const stf::view::ViewSettings loaded = session.settings();
        const stf::gfx::OrbitCamera loaded_camera = session.camera();
        guide.go(session, 3);
        CHECK_FALSE(guide.stale(session));
        CHECK(guide.step() == 3);
        CHECK(session.settings().fabric.plane == stf::view::SheetPlane::two_bodies); // the scene is set for it
        CHECK(session.camera().orthographic);
        guide.go(session, 5);
        guide.leave(session);
        CHECK(session.settings().fabric.plane == loaded.fabric.plane);
        CHECK(session.settings().fabric.flatten == loaded.fabric.flatten);
        CHECK(session.settings().focus_body == loaded.focus_body);
        CHECK(session.camera().distance == loaded_camera.distance);
        CHECK(session.camera().orthographic == loaded_camera.orthographic);
    }
}
