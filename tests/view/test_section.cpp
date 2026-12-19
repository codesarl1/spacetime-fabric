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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.spacetime;
import stf.view;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::gfx::OrbitCamera;
using stf::view::cut_sheet;
using stf::view::SheetSection;

namespace {

constexpr std::uint32_t height = 800;
constexpr int sun = 0;
constexpr int earth = 1;
constexpr int moon = 2;

// The Sun, the Earth and the Moon, seen with the Earth in the middle from 2 million km.
struct EarthView {
    stf::Scenario scenario = *stf::make_scenario("sun-earth-moon");
    OrbitCamera camera;
    stf::view::ViewSettings settings;

    EarthView() {
        settings.focus_body = earth;
        camera.focus = scenario.state.position[1];
        camera.distance = 2.0e9;
    }
    [[nodiscard]] stf::view::SheetPlan plan() const {
        return stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
    }
    [[nodiscard]] SheetSection cut(int a, int b, int without = -1) const {
        return cut_sheet(plan(), scenario.state, {.shown = true, .body_a = a, .body_b = b, .without = without});
    }
};

// What a cut has at a distance along it, between its samples: as a plot of it would show.
double value_at(const SheetSection& section, const std::vector<double>& values, double along) {
    const auto next = std::ranges::lower_bound(section.along, along);
    REQUIRE(next != section.along.begin());
    REQUIRE(next != section.along.end());
    const auto i = static_cast<std::size_t>(next - section.along.begin());
    const double part = (along - section.along[i - 1]) / (section.along[i] - section.along[i - 1]);
    return values[i - 1] + part * (values[i] - values[i - 1]);
}
double depth_at(const SheetSection& section, double along) {
    return value_at(section, section.depth, along);
}

} // namespace

TEST_CASE("a cut runs through the feet of its two bodies, and a third of the way beyond each", "[view][section]") {
    const EarthView view;
    const stf::view::SheetPlan plan = view.plan();
    const stf::gfx::SheetDescription sheet = plan.description();
    const SheetSection section = view.cut(earth, moon);

    const Vec3 from_earth = view.scenario.state.position[2] - view.scenario.state.position[1];
    const Vec3 in_plane = from_earth - from_earth.dot(sheet.normal) * sheet.normal;
    const double apart = in_plane.norm();
    CHECK(section.through_a == earth);
    CHECK(section.through_b == moon);
    CHECK(section.without == -1);
    CHECK(section.depth_without.empty());
    // It starts at the foot of the Earth and points at the foot of the Moon, in the plane.
    CHECK(std::abs((section.start - view.scenario.state.position[1]).dot(sheet.axis_u)) < 1.0e-3);
    CHECK(std::abs((section.start - view.scenario.state.position[1]).dot(sheet.axis_v)) < 1.0e-3);
    CHECK(std::abs((section.start - sheet.origin).dot(sheet.normal)) < 1.0e-3);
    CHECK((section.direction - in_plane / apart).norm() < 1.0e-12);
    CHECK_THAT(section.direction.norm(), WithinRel(1.0, 1e-12));
    CHECK_THAT(section.along.front(), WithinRel(-apart / 3.0, 1e-12));
    CHECK_THAT(section.along.back(), WithinRel(apart * 4.0 / 3.0, 1e-12));

    // Samples in order, none twice, and what is given at each is what the sheet has there.
    REQUIRE(section.along.size() == section.level.size());
    REQUIRE(section.along.size() == section.depth.size());
    for (std::size_t i = 0; i < section.along.size(); ++i) {
        if (i > 0) {
            REQUIRE(section.along[i] > section.along[i - 1]);
        }
        const Vec3 point = section.point(section.along[i]);
        REQUIRE(section.level[i] == stf::gfx::sheet_level(sheet, point));
        REQUIRE(section.depth[i] == stf::gfx::sheet_depth(sheet, section.level[i]));
    }

    // The two bodies are marked where they are, at the bottoms of their wells.
    REQUIRE(section.marks.size() == 2);
    CHECK(section.marks[0].body == 1);
    CHECK(std::abs(section.marks[0].along) < 1.0e-3);
    CHECK(std::abs(section.marks[0].aside) < 1.0e-3);
    CHECK(section.marks[1].body == 2);
    CHECK_THAT(section.marks[1].along, WithinRel(apart, 1e-12));
    CHECK(section.marks[1].aside < 1.0e-6 * apart);
    for (const stf::view::SectionMark& mark : section.marks) {
        // The deepest sample within a tenth of the way to the other body is the one at the body.
        double deepest_nearby = 0.0;
        for (std::size_t i = 0; i < section.along.size(); ++i) {
            if (std::abs(section.along[i] - mark.along) < 0.1 * apart) {
                deepest_nearby = std::max(deepest_nearby, section.depth[i]);
            }
        }
        CHECK(mark.depth == deepest_nearby);
        CHECK(mark.depth == stf::gfx::sheet_depth(sheet, mark.level));
    }
    // The Earth's well is the deeper of the two, and the deepest thing on the cut.
    CHECK(section.marks[0].depth > section.marks[1].depth);
    CHECK(section.marks[0].depth == *std::ranges::max_element(section.depth));
    CHECK(section.marks[1].depth > 0.0);

    // The other way round, the cut starts from the Moon, which is not in the plane of the
    // sheet: from its foot there, where the sheet shows it, and it stays in the plane.
    const SheetSection back = view.cut(moon, earth);
    const Vec3 moon_at = view.scenario.state.position[2];
    REQUIRE(std::abs((moon_at - sheet.origin).dot(sheet.normal)) > 1.0e6); // thousands of km off the ecliptic
    CHECK(back.through_a == moon);
    CHECK(back.through_b == earth);
    CHECK(std::abs((back.start - sheet.origin).dot(sheet.normal)) < 1.0e-3);
    CHECK(std::abs((back.start - moon_at).dot(sheet.axis_u)) < 1.0e-3);
    CHECK(std::abs((back.start - moon_at).dot(sheet.axis_v)) < 1.0e-3);
    CHECK((back.direction + section.direction).norm() < 1.0e-12);
    CHECK_THAT(back.along.front(), WithinRel(-apart / 3.0, 1e-12));
    CHECK_THAT(back.along.back(), WithinRel(apart * 4.0 / 3.0, 1e-12));
    for (const double along : back.along) {
        REQUIRE(std::abs((back.point(along) - sheet.origin).dot(sheet.normal)) < 1.0e-3);
    }
}

TEST_CASE("a cut is sampled finely enough to show every well it crosses", "[view][section]") {
    // From the Sun to the Earth the Earth's well is a 23 000th of the cut wide, the Moon's a
    // 90 000th: evenly spaced samples would step over both.
    EarthView view;
    view.settings.focus_body = sun;
    view.camera.focus = view.scenario.state.position[0];
    view.camera.distance = 4.0e11;
    const stf::view::SheetPlan plan = view.plan();
    const stf::gfx::SheetDescription sheet = plan.description();
    const SheetSection section = view.cut(sun, earth);
    CHECK(section.along.size() < 1200); // and not by brute force

    const auto resolved = [&](int body, double radius) {
        // Inside the body and for ten radii around it, a straight line between neighbouring
        // samples is never far from the sheet itself: a hundredth of the depth of its well.
        const auto mark =
            std::ranges::find(section.marks, static_cast<std::size_t>(body), &stf::view::SectionMark::body);
        REQUIRE(mark != section.marks.end());
        const double rim =
            stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, section.point(mark->along + 10.0 * radius)));
        const double well = mark->depth - rim;
        REQUIRE(well > 0.0);
        double worst = 0.0;
        for (int i = -1000; i <= 1000; ++i) {
            const double along = mark->along + 10.0 * radius * i / 1000.0;
            const double exact = stf::gfx::sheet_depth(sheet, stf::gfx::sheet_level(sheet, section.point(along)));
            worst = std::max(worst, std::abs(depth_at(section, along) - exact));
        }
        CAPTURE(body, well, worst);
        CHECK(worst < 0.01 * well);
    };
    resolved(sun, view.scenario.bodies[0].radius);
    resolved(earth, view.scenario.bodies[1].radius);
    // The Moon is not one of the two, but near the cut when it is near new or full; whether
    // it is marked depends on that. Here it is a few lunar distances at most from the line.
    for (const stf::view::SectionMark& mark : section.marks) {
        CHECK(mark.aside <= 0.02 * (section.along.back() - section.along.front()));
    }
}

TEST_CASE("the bodies' parts add up to the sheet, and a cut without a body lacks that body's part", "[view][section]") {
    const auto frame = GENERATE(stf::view::FieldFrame::local, stf::view::FieldFrame::barycentric);
    CAPTURE(frame == stf::view::FieldFrame::local);
    EarthView view;
    view.settings.fabric.frame = frame;
    const stf::view::SheetPlan plan = view.plan();
    const stf::gfx::SheetDescription sheet = plan.description();
    REQUIRE(plan.sources.size() == 3);
    REQUIRE(plan.bodies == std::vector<std::size_t>{0, 1, 2});

    const Vec3 moon_from_earth = view.scenario.state.position[2] - view.scenario.state.position[1];
    const Vec3 earth_from_sun = view.scenario.state.position[1] - view.scenario.state.position[0];
    for (const double part : {-0.4, 0.013, 0.3, 0.999, 1.6}) {
        const Vec3 point = view.scenario.state.position[1] + part * moon_from_earth + Vec3(2.0e6, -3.0e6, 0.0);
        const double level = stf::gfx::sheet_level(sheet, point);
        const double sum = stf::view::sheet_share(plan, 0, point) + stf::view::sheet_share(plan, 1, point) +
                           stf::view::sheet_share(plan, 2, point);
        // To the rounding of the largest thing added: the Sun's slowing, 1e-8.
        CHECK_THAT(sum, WithinAbs(level, 1.0e-8 * 1.0e-13));
    }

    // The Earth's part is its whole slowing: nothing is taken off the body the field is local to.
    const Vec3 near_earth = view.scenario.state.position[1] + Vec3(0.0, 4.0e7, 0.0);
    const Vec3 at = near_earth - (near_earth - sheet.origin).dot(sheet.normal) * sheet.normal;
    CHECK_THAT(stf::view::sheet_share(plan, 1, at),
               WithinRel(view.scenario.gm[1] / stf::constants::c2 / (at - plan.sources[1].position).norm(), 1e-12));
    // The Sun's: its whole slowing in the frame of the barycentre. Falling with the Earth,
    // only its tide: (GM / c^2) x^2 (3 cos^2 - 1) / (2 d^3) to first order, which is positive
    // towards the Sun and away from it and negative across.
    const double d = earth_from_sun.norm();
    const double sun_gm = view.scenario.gm[0] / stf::constants::c2;
    const Vec3 to_sun = -(plan.sources[0].position - plan.sources[1].position).normalized();
    const Vec3 across = sheet.normal.cross(to_sun);
    const double x = 1.0e9;
    const double towards = stf::view::sheet_share(plan, 0, plan.sources[1].position - x * to_sun);
    const double sideways = stf::view::sheet_share(plan, 0, plan.sources[1].position + x * across);
    if (frame == stf::view::FieldFrame::local) {
        CHECK_THAT(towards, WithinRel(sun_gm * x * x / (d * d * d), 0.03));
        CHECK_THAT(sideways, WithinRel(-0.5 * sun_gm * x * x / (d * d * d), 0.03));
    } else {
        CHECK_THAT(towards, WithinRel(sun_gm / (d - x), 1e-9));
        CHECK_THAT(sideways, WithinRel(sun_gm / std::hypot(d, x), 1e-9));
    }
    CHECK(stf::view::sheet_share(plan, 7, at) == 0.0); // there is no such mass

    // Cut without the Moon: the same samples; no Moon's well; elsewhere almost the same sheet.
    const SheetSection whole = view.cut(earth, moon);
    const SheetSection less = view.cut(earth, moon, moon);
    CHECK(less.without == moon);
    REQUIRE(less.depth_without.size() == less.along.size());
    CHECK(less.along == whole.along);
    CHECK(less.depth == whole.depth);
    for (std::size_t i = 0; i < less.along.size(); ++i) {
        const Vec3 point = less.point(less.along[i]);
        REQUIRE(less.depth_without[i] ==
                stf::gfx::sheet_depth(sheet, less.level[i] - stf::view::sheet_share(plan, 2, point)));
    }
    const auto moon_mark = std::ranges::find(less.marks, std::size_t{2}, &stf::view::SectionMark::body);
    REQUIRE(moon_mark != less.marks.end());
    // With the Moon the sheet has a well where the Moon is. Without it the sheet is
    // shallower there and has no well: it goes on sloping as it does on either side (up,
    // away from the Earth, as found falling with the Earth; towards the Sun or away from it
    // in the whole field, where the Sun's slope is the larger).
    const double moon_at = moon_mark->along;
    const double beside = 0.05 * moon_at;
    CHECK(depth_at(less, moon_at) > depth_at(less, moon_at - beside));
    CHECK(depth_at(less, moon_at) > depth_at(less, moon_at + beside));
    const double before = value_at(less, less.depth_without, moon_at - beside);
    const double there = value_at(less, less.depth_without, moon_at);
    const double after = value_at(less, less.depth_without, moon_at + beside);
    CHECK((there - before) * (after - there) > 0.0);
    CHECK(there < depth_at(less, moon_at));
    if (frame == stf::view::FieldFrame::local) {
        CHECK(before > there);
        CHECK(there < 0.8 * depth_at(less, moon_at));
    }
    // The Earth's well is as it was.
    const auto at_earth = static_cast<std::size_t>(std::ranges::lower_bound(less.along, 0.0) - less.along.begin());
    CHECK_THAT(less.depth_without[at_earth], WithinRel(less.depth[at_earth], 1e-3));
    // Without a body that is not there, nothing is left out.
    CHECK(view.cut(earth, moon, 9).depth_without.empty());
    CHECK(view.cut(earth, moon, 9).without == -1);

    // A reading of the cut at one place: the sheet there, and each body's part of it with
    // the largest first. Just outside the Moon, that is the Moon's.
    const double place = moon_at + 2.0e6;
    const stf::view::SectionReading reading = stf::view::read_section(plan, whole, place);
    CHECK(reading.along == place);
    CHECK(reading.level == stf::gfx::sheet_level(sheet, whole.point(place)));
    CHECK(reading.depth == stf::gfx::sheet_depth(sheet, reading.level));
    REQUIRE(reading.shares.size() == 3);
    double sum = 0.0;
    for (std::size_t i = 0; i < reading.shares.size(); ++i) {
        const stf::view::SectionShare& share = reading.shares[i];
        CHECK(share.share == stf::view::sheet_share(plan, share.body, whole.point(place)));
        sum += share.share;
        if (i > 0) {
            CHECK(std::abs(share.share) <= std::abs(reading.shares[i - 1].share));
        }
    }
    CHECK_THAT(sum, WithinAbs(reading.level, 1.0e-8 * 1.0e-13));
    if (frame == stf::view::FieldFrame::local) {
        CHECK(reading.shares[0].body == 2); // the Moon's well; then the Earth's; the Sun's tide last
        CHECK(reading.shares[1].body == 1);
        CHECK(reading.shares[2].body == 0);
    } else {
        CHECK(reading.shares[0].body == 0); // in the whole field the Sun's slowing is the largest everywhere here
    }
}

TEST_CASE("a cut can be laid with one body or with none", "[view][section]") {
    const EarthView view;
    const stf::view::SheetPlan plan = view.plan();
    const stf::gfx::SheetDescription sheet = plan.description();

    const auto along_the_first_axis = [&](const SheetSection& section, const Vec3& through) {
        CHECK((section.direction - sheet.axis_u).norm() < 1.0e-12);
        CHECK((section.start - through).norm() < 1.0e-3);
        CHECK_THAT(section.along.front(), WithinRel(-0.5 * sheet.radius, 1e-12));
        CHECK_THAT(section.along.back(), WithinRel(0.5 * sheet.radius, 1e-12));
        CHECK(section.through_b == -1);
        CHECK(section.along.size() == section.depth.size());
    };
    const Vec3 earth_foot = view.scenario.state.position[1] -
                            (view.scenario.state.position[1] - sheet.origin).dot(sheet.normal) * sheet.normal;
    SECTION("one body") {
        const SheetSection section = view.cut(earth, -1);
        along_the_first_axis(section, earth_foot);
        CHECK(section.through_a == earth);
        REQUIRE_FALSE(section.marks.empty());
        CHECK(
            std::ranges::any_of(section.marks, [](const auto& mark) { return mark.body == 1 && mark.aside < 1.0e-3; }));
    }
    SECTION("the same body twice") {
        const SheetSection section = view.cut(earth, earth);
        along_the_first_axis(section, earth_foot);
        CHECK(section.through_a == earth);
    }
    SECTION("no body, or bodies that do not exist") {
        along_the_first_axis(view.cut(-1, -1), sheet.origin);
        along_the_first_axis(view.cut(17, 23), sheet.origin);
        CHECK(view.cut(17, 23).through_a == -1);
    }
    SECTION("a second body without a first") {
        const SheetSection section = view.cut(-1, moon);
        along_the_first_axis(section, sheet.origin);
    }
}

TEST_CASE("the roundest number in a range has the fewest digits", "[view][section]") {
    using stf::view::roundest_between;
    CHECK_THAT(roundest_between(0.8, 1.3), WithinRel(1.0, 1e-12));
    CHECK_THAT(roundest_between(3.0, 7.0), WithinRel(5.0, 1e-12));
    CHECK_THAT(roundest_between(1.2, 2.9), WithinRel(2.0, 1e-12));
    CHECK_THAT(roundest_between(2.1, 2.9), WithinRel(2.5, 1e-12)); // none of one digit: of two, the middle one
    CHECK_THAT(roundest_between(6.2e-10, 7.4e-10), WithinRel(7.0e-10, 1e-12));
    CHECK_THAT(roundest_between(852.3e-11, 852.9e-11), WithinRel(852.6e-11, 1e-12));
    CHECK_THAT(roundest_between(40.0, 2000.0), WithinRel(1000.0, 1e-12)); // of 40, 50, ... 900, 1000, 2000
    CHECK_THAT(roundest_between(97.0, 104.0), WithinRel(100.0, 1e-12));
    CHECK_THAT(roundest_between(0.0991, 0.1004), WithinRel(0.1, 1e-12));
    CHECK_THAT(roundest_between(3.0, 3.0), WithinRel(3.0, 1e-12));
    CHECK_THAT(roundest_between(3.14159, 3.14159), WithinRel(3.14159, 1e-12));
    CHECK(roundest_between(0.0, 5.0) == 0.0); // nothing is rounder than nothing
    CHECK(roundest_between(-3.0e-9, 4.0e-7) == 0.0);
    CHECK(roundest_between(-5.0, 0.0) == 0.0);
    CHECK_THAT(roundest_between(-2.9, -1.2), WithinRel(-2.0, 1e-12)); // below nothing: as above it
    CHECK_THAT(roundest_between(-7.4e-10, -6.2e-10), WithinRel(-7.0e-10, 1e-12));
    CHECK(roundest_between(7.0, 5.0) == 7.0); // not a range
    // Always within the range, whatever it is.
    for (double low = 1.3e-12; low < 1.0e3; low *= 3.7) {
        for (const double width : {1.0, 1.0001, 1.05, 1.5, 4.0, 250.0}) {
            const double value = roundest_between(low, low * width);
            CAPTURE(low, width, value);
            CHECK(value >= low * (1.0 - 1e-12));
            CHECK(value <= low * width * (1.0 + 1e-12));
        }
    }
}

TEST_CASE("the scale of depth is labelled with round values of the clock slowing", "[view][section]") {
    const stf::DepthTransform transform = GENERATE(stf::DepthTransform::linear, stf::DepthTransform::logarithmic);
    // The level the sheet hangs from: nothing; the Sun's slowing at the Earth; and below
    // nothing, as where a tide raises the sheet.
    const double floor = GENERATE(0.0, 9.87e-9, -2.58e-13);
    // Round as they are, or round as what a clock loses in a day.
    const double per = GENERATE(1.0, 86'400.0);
    CAPTURE(static_cast<int>(transform), floor, per);
    const double deepest_slowing = floor + 6.96e-10;
    const double deepest = 2.5e7;
    const stf::SheetMapping mapping = stf::fit_sheet_mapping(transform, floor, deepest_slowing, deepest);
    const std::vector<stf::view::LevelTick> ticks = stf::view::level_ticks(mapping, deepest, 5, per);

    // The level the sheet hangs from, then five going down, none beyond the deepest.
    REQUIRE(ticks.size() == 6);
    CHECK(ticks[0].level == floor);
    CHECK(ticks[0].depth == 0.0);
    for (std::size_t i = 1; i < ticks.size(); ++i) {
        CAPTURE(i, ticks[i].level, ticks[i].depth);
        CHECK(ticks[i].depth == mapping.depth(ticks[i].level));
        // Each within a third of a step of its even place: no two close together.
        CHECK(std::abs(ticks[i].depth - deepest * static_cast<double>(i) / 5.0) <= deepest / 15.0 * (1.0 + 1e-9));
        CHECK(ticks[i].depth <= deepest * (1.0 + 1e-9));
        CHECK(ticks[i].level > ticks[i - 1].level);
        // Round in the unit asked for: no more digits than it takes to tell it from the
        // neighbouring places, which is three at most where the sheet hangs from nothing or
        // from just below it. (From the Sun's slowing the places differ only in the third
        // digit and beyond.)
        const double shown = ticks[i].level * per;
        if (shown == 0.0) {
            continue;
        }
        const double digits = floor > 1.0e-9 ? 5.0 : 3.0;
        const double scaled =
            std::abs(shown) / std::pow(10.0, std::floor(std::log10(std::abs(shown))) - (digits - 1.0));
        CHECK_THAT(scaled, WithinAbs(std::round(scaled), 1e-6));
    }
    // A place whose room for a round number reaches from below nothing to above it is marked
    // at nothing itself, where clocks run as they do far away.
    const stf::SheetMapping across_nothing =
        stf::fit_sheet_mapping(stf::DepthTransform::linear, -4.0e-10, 6.0e-10, deepest);
    const std::vector<stf::view::LevelTick> around = stf::view::level_ticks(across_nothing, deepest, 2, per);
    REQUIRE(around.size() == 3);
    CHECK(around[0].level == -4.0e-10);
    CHECK(around[1].level == 0.0); // of -2.3e-10 to 2.7e-10
    CHECK_THAT(around[1].depth, WithinRel(0.4 * deepest, 1e-12));
    CHECK(around[2].level > 2.6e-10);
    // Nothing to label: only the level.
    CHECK(stf::view::level_ticks(mapping, 0.0).size() == 1);
    CHECK(stf::view::level_ticks(mapping, deepest, 0).size() == 1);
    CHECK(stf::view::level_ticks(mapping, deepest, 5, 0.0).size() == 1);
}

TEST_CASE("a cut marks the bodies it passes and not those far beside it, and reads the parts by size",
          "[view][section]") {
    // The Sun and its planets, seen from far enough to have the inner ones in view, as found
    // falling with the Sun: the planets then add only their tides, of either sign.
    const stf::Scenario scenario = *stf::make_scenario("solar-system");
    const auto body = [&](std::string_view key) {
        const auto found = std::ranges::find(scenario.bodies, key, &stf::BodyInfo::key);
        REQUIRE(found != scenario.bodies.end());
        return static_cast<int>(found - scenario.bodies.begin());
    };
    const int the_sun = body("sun");
    const int the_earth = body("earth");
    const int the_moon = body("moon");
    stf::view::ViewSettings settings;
    settings.focus_body = the_sun;
    settings.fabric.frame = stf::view::FieldFrame::local;
    OrbitCamera camera;
    camera.focus = scenario.state.position[static_cast<std::size_t>(the_sun)];
    camera.distance = 6.0e11;
    const stf::view::SheetPlan plan =
        stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
    const stf::gfx::SheetDescription sheet = plan.description();
    const SheetSection section =
        cut_sheet(plan, scenario.state, {.shown = true, .body_a = the_sun, .body_b = the_earth, .without = -1});
    const double front = section.along.front();
    const double length = section.along.back() - front;

    // Marked, in order along the cut: the two bodies it runs through, and the Moon, which is
    // beside the Earth by a few thousandths of the cut's length.
    std::vector<int> marked;
    for (const stf::view::SectionMark& mark : section.marks) {
        const int which = static_cast<int>(mark.body);
        CAPTURE(which);
        marked.push_back(which);
        CHECK(mark.along >= front);
        CHECK(mark.along <= section.along.back());
        if (which != the_sun && which != the_earth) {
            CHECK(mark.aside <= 0.02 * length);
        }
    }
    CHECK(std::ranges::is_sorted(section.marks, {}, &stf::view::SectionMark::along));
    REQUIRE_FALSE(marked.empty());
    CHECK(marked.front() == the_sun);
    CHECK(std::ranges::count(marked, the_sun) == 1);
    CHECK(std::ranges::count(marked, the_earth) == 1);
    CHECK(std::ranges::count(marked, the_moon) == 1);
    // Not marked: the planets that are abreast of the cut but far from it. There are some.
    int passed_far_by = 0;
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        CAPTURE(scenario.bodies[i].key);
        const Vec3 offset = scenario.state.position[i] - section.start;
        const double along = offset.dot(section.direction);
        const Vec3 beside = offset - along * section.direction;
        const double aside = (beside - beside.dot(sheet.normal) * sheet.normal).norm();
        if (along > front && along < section.along.back() && aside > 0.05 * length) {
            ++passed_far_by;
            CHECK(std::ranges::count(marked, static_cast<int>(i)) == 0);
        }
    }
    CHECK(passed_far_by >= 1);

    // Read at places along the cut: every body's part, the largest first whatever its sign.
    // Planets that are abeam of a place raise the sheet there, some by more than others
    // lower it: a part with a minus sign then comes before one with a plus.
    int raising_before_lowering = 0;
    for (int i = 1; i < 20; ++i) {
        CAPTURE(i);
        const stf::view::SectionReading reading = stf::view::read_section(plan, section, front + length * i / 20.0);
        REQUIRE(reading.shares.size() == scenario.bodies.size());
        for (std::size_t part = 1; part < reading.shares.size(); ++part) {
            CHECK(std::abs(reading.shares[part].share) <= std::abs(reading.shares[part - 1].share));
            if (reading.shares[part - 1].share < 0.0 && reading.shares[part].share > 0.0) {
                ++raising_before_lowering;
            }
        }
    }
    CHECK(raising_before_lowering > 0);
}

TEST_CASE("a cut through a black hole goes no deeper than its horizon", "[view][section]") {
    // Clocks stand still at the horizon, and none is slower: no place in the cut, nor the
    // reading under the mouse, says a clock loses more than a day each day.
    const stf::Scenario scenario = *stf::make_scenario("sgr-a-star");
    const auto hole = static_cast<int>(
        std::ranges::find(scenario.bodies, stf::BodyKind::black_hole, &stf::BodyInfo::kind) - scenario.bodies.begin());
    REQUIRE(hole < static_cast<int>(scenario.bodies.size()));
    const int other = hole == 0 ? 1 : 0;
    stf::view::ViewSettings settings;
    settings.focus_body = hole;
    OrbitCamera camera;
    camera.focus = scenario.state.position[static_cast<std::size_t>(hole)];
    camera.distance = 3.0 * scenario.bodies[static_cast<std::size_t>(hole)].radius;
    const stf::view::SheetPlan plan =
        stf::view::plan_sheet(settings, scenario.bodies, scenario.gm, scenario.state, camera, height);
    const SheetSection section = cut_sheet(plan, scenario.state, {.shown = true, .body_a = hole, .body_b = other});
    const stf::gfx::SheetDescription sheet = plan.description();
    const double at_horizon = stf::gfx::sheet_level(
        sheet, section.start + scenario.bodies[static_cast<std::size_t>(hole)].radius * section.direction);
    REQUIRE(section.along.front() < 0.0); // the cut passes the hole's centre
    const double deepest = *std::ranges::max_element(section.level);
    CHECK(deepest <= at_horizon * (1.0 + 1e-9));
    CHECK(stf::view::read_section(plan, section, 0.0).level <= at_horizon * (1.0 + 1e-9));
}
