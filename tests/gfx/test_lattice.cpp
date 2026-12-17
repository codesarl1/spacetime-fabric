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
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "lattice_support.hpp"

import stf.core;
import stf.gfx;
import stf.spacetime;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::gfx::LatticeColoring;
using stf::gfx::LatticeDescription;
using stf::gfx::LatticeFrame;
using stf::test::LatticeSetup;
using stf::test::LatticeTestBody;
using stf::test::make_lattice;
using Vec3f = Eigen::Vector3f;

namespace {

namespace gm {
constexpr double sun = 1.3271244004127942e20;
constexpr double earth = 3.9860043550702266e14;
constexpr double moon = 4.9028001184575496e12;
} // namespace gm

// A camera looking at `focus` from a thousand megametres away.
stf::gfx::OrbitCamera camera_at(const Vec3& focus) {
    stf::gfx::OrbitCamera camera;
    camera.focus = focus;
    camera.distance = 1.0e9;
    return camera;
}

LatticeFrame frame_of(const LatticeDescription& description) {
    const stf::gfx::OrbitCamera camera = camera_at(description.center);
    stf::gfx::SceneFrame frame;
    stf::gfx::SceneBuilder builder(frame, camera, 640, 480);
    builder.set_lattice(description);
    return frame.lattice;
}

// --- The arithmetic of shaders/lattice.wgsl, in single precision as on the GPU ------------------

float shader_shift(float rho, float a, float radius) {
    if (a <= 0.0F || rho <= 0.0F) {
        return 0.0F;
    }
    if (radius > 0.0F) {
        const float x = rho / radius;
        if (x * x * x < 1.0F + 2.4F * a / radius) {
            const float k = 1.0F + 3.0F * a / radius;
            const float bend = a / (radius * radius * radius);
            const float rho3 = rho * rho * rho;
            float r = std::min(radius, rho / std::pow(1.0F + 2.4F * a / radius, 1.0F / 3.0F));
            for (int i = 0; i < 6; ++i) {
                const float r2 = r * r;
                r -= (r * r2 * (k - 0.6F * bend * r2) - rho3) / (r2 * (3.0F * k - 3.0F * bend * r2));
            }
            return rho - r;
        }
    }
    const float e = 0.6F * (a / rho) * (radius / rho) * (radius / rho);
    const float c = std::pow(1.0F + e, 1.0F / 3.0F);
    const float grow = rho * e / (c * c + c + 1.0F);
    const float q = (rho + grow) / a;
    float nearer = 0.0F;
    if (q > 40.0F) {
        const float i = 1.0F / q;
        nearer = 1.0F - i + (2.0F / 3.0F) * i * i - (2.0F / 3.0F) * i * i * i * i;
    } else {
        const float q3 = q * q * q;
        float t = 0.0F;
        if (q3 > 4.0F) {
            t = q - 1.0F + 1.0F / q;
            for (int i = 0; i < 12; ++i) {
                t = q / std::pow(1.0F + 3.0F / t, 1.0F / 3.0F);
            }
        } else {
            const float p = std::sqrt(q3);
            t = p / std::sqrt(3.0F);
            for (int i = 0; i < 8; ++i) {
                t = p / std::sqrt(3.0F + t);
            }
        }
        nearer = q - t;
    }
    return a * nearer - grow;
}

Vec3f shader_pull(const Vec3f& center, const Vec3f& node, float a, float radius, float center_shift) {
    const Vec3f from_body = center + node;
    const float rho0 = center.norm();
    const float rho1 = from_body.norm();
    const float shift1 = shader_shift(rho1, a, radius);
    const float r0 = rho0 - center_shift;
    const float r1 = rho1 - shift1;
    if (rho0 < 8.0F || r0 <= radius || r1 <= radius) {
        Vec3f moved = Vec3f::Zero();
        if (rho1 > 0.0F) {
            moved -= (shift1 / rho1) * from_body;
        }
        if (rho0 > 0.0F) {
            moved += (center_shift / rho0) * center;
        }
        return moved;
    }
    const Vec3f n0 = center / rho0;
    const float further = (2.0F * center + node).dot(node) / (rho1 + rho0);
    const float numerator = shift1 * (rho1 + r1 + rho0) + center_shift * (rho0 + r0 + r1) - 3.0F * a * (r1 + r0);
    const float pulled_more = further * numerator / (r1 * r1 + r1 * r0 + r0 * r0 + 3.0F * a * (r1 + r0));
    return pulled_more * (from_body / rho1) - center_shift * (node - n0 * further) / rho1;
}

// Where the node at `flat` is drawn, both relative to the centre in units of the radius.
Vec3f shader_node(const LatticeFrame& lattice, const Vec3f& flat) {
    Vec3f node = flat;
    for (std::uint32_t i = 0; i < lattice.source_count; ++i) {
        const LatticeFrame::Source& source = lattice.sources[i];
        if (source.amplitude > 0.0F) {
            node += shader_pull(Vec3f(source.center_offset.data()), node, source.amplitude, source.radius,
                                source.center_shift);
        }
    }
    return node;
}

float shader_brightness(const LatticeFrame& lattice, const Vec3f& place) {
    float slowing = 0.0F;
    Vec3f diagonal = Vec3f::Zero();
    Vec3f rest = Vec3f::Zero();
    for (std::uint32_t i = 0; i < lattice.source_count; ++i) {
        const LatticeFrame::Source& source = lattice.sources[i];
        const Vec3f offset = place - Vec3f(source.place.data());
        const float weight = source.weight;
        const float radius = source.radius;
        const float r = offset.norm();
        if (r < radius) {
            slowing += weight * (3.0F * radius * radius - r * r) / (2.0F * radius * radius * radius);
            diagonal += Vec3f::Constant(weight / radius / radius / radius);
        } else if (r > 0.0F) {
            const Vec3f n = offset / r;
            slowing += weight / r;
            const float strength = weight / r / r / r;
            diagonal += strength * (Vec3f::Ones() - 3.0F * n.cwiseProduct(n));
            rest -= 3.0F * strength * Vec3f(n.x() * n.y(), n.x() * n.z(), n.y() * n.z());
        } else {
            return 1.0F;
        }
    }
    float value = slowing;
    if (lattice.coloring == LatticeColoring::curvature) {
        value = std::sqrt(diagonal.dot(diagonal) + 2.0F * rest.dot(rest));
    }
    return std::clamp(std::log(1.0F + std::max(value - lattice.color_floor, 0.0F) / lattice.color_reference) *
                          lattice.color_scale,
                      0.0F, 1.0F);
}

// The largest distance, in units of the lattice's radius, between where single precision
// draws a node and where it belongs, over nodes all through the ball.
double worst_miss(const LatticeSetup& setup, const LatticeFrame& frame) {
    const double radius = setup.description.radius;
    const Vec3 center = setup.description.center;
    double worst = 0.0;
    for (int i = -6; i <= 6; ++i) {
        for (int j = -6; j <= 6; ++j) {
            for (int k = -6; k <= 6; ++k) {
                const Vec3 flat = Vec3(i + 0.013, j - 0.007, k + 0.004) / 6.2; // out to the edge and a little beyond
                const Vec3f drawn = shader_node(frame, flat.cast<float>());
                const Vec3 expected = (setup.drawn(radius * flat.cast<float>().cast<double>()) - center) / radius;
                worst = std::max(worst, (drawn.cast<double>() - expected).norm());
            }
        }
    }
    return worst;
}

} // namespace

TEST_CASE("the lattice has as many lines as it takes to fill its ball", "[gfx][lattice]") {
    LatticeDescription lattice;
    lattice.radius = 10.0;
    lattice.spacing = 2.5;
    lattice.subdivisions = 8;
    stf::gfx::LatticeCounts counts = stf::gfx::lattice_counts(lattice);
    CHECK(counts.lines_each_side == 4);
    CHECK(counts.pieces == 64);               // eight spacings long, eight pieces each
    CHECK(counts.instances() == 3 * 81 * 64); // three directions, 9 x 9 lines in each

    lattice.spacing = 2.4; // the fifth line each side is within the ball, just
    CHECK(stf::gfx::lattice_counts(lattice).lines_each_side == 5);
    lattice.spacing = 100.0; // wider than the ball: the lines through the centre and one each side
    CHECK(stf::gfx::lattice_counts(lattice).lines_each_side == 1);
    lattice.subdivisions = 0;
    CHECK(stf::gfx::lattice_counts(lattice).pieces == 2);

    // Whatever is asked for, the number of lines stays within bounds.
    lattice.spacing = 1.0e-9;
    lattice.subdivisions = 1000;
    counts = stf::gfx::lattice_counts(lattice);
    CHECK(counts.lines_each_side == 16);
    CHECK(counts.pieces == 2 * 16 * 32);
    CHECK(counts.instances() < 4'000'000);

    lattice.spacing = 0.0;
    CHECK(stf::gfx::lattice_counts(lattice).instances() == 0);
    lattice.spacing = 1.0;
    lattice.radius = 0.0;
    CHECK(stf::gfx::lattice_counts(lattice).instances() == 0);
}

TEST_CASE("the lattice is coloured by curvature or by clock slowing", "[gfx][lattice]") {
    using stf::constants::c2;
    LatticeSetup setup = make_lattice({{.position = Vec3(1.0e8, 0.0, 0.0), .gm = gm::earth, .radius = 6.4e6}},
                                      Vec3::Zero(), 5.0e8, 1.0e8, 1.0);
    LatticeDescription lattice = described(setup);

    SECTION("curvature: the size of the tidal field") {
        lattice.coloring = LatticeColoring::curvature;
        // Outside one body, sqrt(6) GM / r^3 whatever the direction.
        CHECK_THAT(stf::gfx::lattice_field(lattice, Vec3(1.0e8, 3.0e7, 0.0)),
                   WithinRel(std::sqrt(6.0) * gm::earth / 2.7e22, 1e-14));
        CHECK_THAT(stf::gfx::lattice_field(lattice, Vec3(1.0e8, 0.0, -3.0e7)),
                   WithinRel(std::sqrt(6.0) * gm::earth / 2.7e22, 1e-14));
        // At the Earth's surface 3.8e-6 /s^2: a curvature of 4.2e-23 /m^2, a radius of an astronomical unit.
        const double surface = stf::gfx::lattice_field(lattice, Vec3(1.0e8 + 6.4e6, 0.0, 0.0));
        CHECK_THAT(surface, WithinRel(3.72e-6, 0.01));
        CHECK_THAT(std::sqrt(c2 / surface), WithinRel(1.5545e11, 0.01));
        // Inside, as within a uniform sphere: the same in every direction, sqrt(3) GM / R^3.
        CHECK_THAT(stf::gfx::lattice_field(lattice, Vec3(1.0e8 + 1.0e6, 2.0e6, 0.0)),
                   WithinRel(std::sqrt(3.0) * gm::earth / std::pow(6.4e6, 3), 1e-14));
    }
    SECTION("clock slowing, as on the sheet") {
        lattice.coloring = LatticeColoring::slowing;
        CHECK_THAT(stf::gfx::lattice_field(lattice, Vec3(1.0e8, 3.0e7, 0.0)), WithinRel(gm::earth / c2 / 3.0e7, 1e-14));
        CHECK_THAT(stf::gfx::lattice_field(lattice, Vec3(1.0e8, 0.0, 0.0)),
                   WithinRel(1.5 * gm::earth / c2 / 6.4e6, 1e-14));
        const std::vector<stf::gfx::SheetSource> same = {
            {.position = Vec3(1.0e8, 0.0, 0.0), .gm_over_c2 = gm::earth / c2, .radius = 6.4e6}};
        for (const Vec3& point : {Vec3(1.0e8 + 2.0e6, 1.0e6, 0.0), Vec3(-3.0e8, 1.0e8, 2.0e8)}) {
            CHECK_THAT(stf::gfx::lattice_field(lattice, point), WithinRel(stf::gfx::sheet_slowing(same, point), 1e-14));
        }
    }
    SECTION("two bodies' tides add as tensors, not as sizes") {
        setup = make_lattice({{.position = Vec3(-1.0e8, 0.0, 0.0), .gm = gm::earth},
                              {.position = Vec3(1.0e8, 0.0, 0.0), .gm = gm::earth}},
                             Vec3::Zero(), 5.0e8, 1.0e8, 1.0);
        lattice = described(setup);
        const double each = std::sqrt(6.0) * gm::earth / 1.0e24;
        // Half way between two equal bodies both stretch along the line joining them.
        CHECK_THAT(stf::gfx::lattice_field(lattice, Vec3::Zero()), WithinRel(2.0 * each, 1e-14));
        // Above the middle each stretches along its own direction: less than the sum.
        CHECK(stf::gfx::lattice_field(lattice, Vec3(0.0, 0.0, 1.0e8)) <
              2.0 * std::sqrt(6.0) * gm::earth / std::pow(2.0e16, 1.5));
    }
    SECTION("brightness is logarithmic between the floor and the top of the scale") {
        lattice.color_floor = 2.0;
        lattice.color_reference = 0.5;
        lattice.color_top = 52.0; // (top - floor) / reference = 100
        CHECK(stf::gfx::lattice_brightness(lattice, 1.0) == 0.0);
        CHECK(stf::gfx::lattice_brightness(lattice, 2.0) == 0.0);
        CHECK_THAT(stf::gfx::lattice_brightness(lattice, 2.5), WithinRel(std::log(2.0) / std::log(101.0), 1e-14));
        CHECK_THAT(stf::gfx::lattice_brightness(lattice, 6.5), WithinRel(std::log(10.0) / std::log(101.0), 1e-14));
        CHECK_THAT(stf::gfx::lattice_brightness(lattice, 52.0), WithinRel(1.0, 1e-14));
        CHECK(stf::gfx::lattice_brightness(lattice, 1.0e9) == 1.0);
        // A scale without a range is dark, not a division by zero.
        lattice.color_top = 2.0;
        CHECK(stf::gfx::lattice_brightness(lattice, 3.0) == 0.0);
    }
}

TEST_CASE("the lattice reaches the GPU relative to its centre and in units of its radius", "[gfx][lattice]") {
    using stf::constants::c2;
    const Vec3 center(1.5e11, 2.0e10, -3.0e9);
    LatticeSetup setup =
        make_lattice({{.position = center + Vec3(1.0e8, -2.0e8, 5.0e7), .gm = gm::moon, .radius = 1.7374e6},
                      {.position = center, .gm = gm::earth, .radius = 6.3781e6}},
                     center, 5.0e8, 1.25e8, 2.0e10);
    LatticeDescription lattice = described(setup);
    lattice.fine_strength = 0.25;
    lattice.opacity = 0.6;
    lattice.line_width = 1.5;
    lattice.coloring = LatticeColoring::slowing;
    lattice.color_floor = 1.0e-12;
    lattice.color_reference = 5.0e-13;
    lattice.color_top = 6.0e-10;

    const LatticeFrame frame = frame_of(lattice);
    REQUIRE(frame.enabled);
    // Its centre relative to the eye: made relative in double precision, where the 150
    // million kilometres to the origin of the coordinates cost nothing.
    const Vec3 from_eye = center - camera_at(center).eye();
    CHECK_THAT(from_eye.norm(), WithinRel(1.0e9, 1e-12));
    for (std::size_t axis = 0; axis < 3; ++axis) {
        CHECK_THAT(double{frame.center[axis]}, WithinAbs(from_eye[static_cast<Eigen::Index>(axis)], 100.0));
    }
    CHECK(frame.radius == 5.0e8F);
    CHECK(frame.spacing == 0.25F);
    CHECK(frame.fine_strength == 0.25F);
    CHECK(frame.opacity == 0.6F);
    CHECK(frame.line_width == 1.5F);
    CHECK(frame.counts.lines_each_side == 4);
    CHECK(frame.counts.pieces == 64);
    CHECK(frame.coloring == LatticeColoring::slowing);
    CHECK_THAT(double{frame.color_floor}, WithinRel(1.0e-12 / 6.0e-10, 1e-6));
    CHECK_THAT(double{frame.color_reference}, WithinRel(5.0e-13 / 6.0e-10, 1e-6));
    CHECK_THAT(double{frame.color_scale}, WithinRel(1.0 / std::log1p(599.0e-12 / 5.0e-13), 1e-6));

    // The sources in the order in which they pull: the Moon first.
    REQUIRE(frame.source_count == 2);
    const LatticeFrame::Source& moon = frame.sources[0];
    const LatticeFrame::Source& earth = frame.sources[1];
    CHECK_THAT(double{earth.amplitude}, WithinRel(stf::lattice_amplitude(gm::earth, 2.0e10) / 5.0e8, 1e-6));
    CHECK_THAT(double{earth.radius}, WithinRel(6.3781e6 / 5.0e8, 1e-6));
    CHECK(Vec3f(earth.center_offset.data()).norm() == 0.0F); // the centre of the lattice is the Earth's own
    CHECK(earth.center_shift == 0.0F);
    CHECK(Vec3f(earth.place.data()).norm() == 0.0F);
    CHECK_THAT(double{earth.weight}, WithinRel(gm::earth / c2 / 5.0e8 / 6.0e-10, 1e-6));
    CHECK_THAT(double{moon.amplitude}, WithinRel(stf::lattice_amplitude(gm::moon, 2.0e10) / 5.0e8, 1e-6));
    CHECK_THAT(double{moon.place[0]}, WithinRel(0.2, 1e-6));
    CHECK_THAT(double{moon.place[1]}, WithinRel(-0.4, 1e-6));
    CHECK_THAT(double{moon.place[2]}, WithinRel(0.1, 1e-6));
    // The Moon pulls first, about its own place in the flat lattice, which is further from
    // the Earth than the Moon is drawn: the Earth pulls it in afterwards.
    CHECK(Vec3f(moon.center_offset.data()).norm() > Vec3f(moon.place.data()).norm());
    CHECK(moon.center_shift > 0.0F);
    CHECK(moon.center_shift < moon.amplitude);

    SECTION("coloured by curvature, bodies weigh in by GM / radius^3") {
        lattice.coloring = LatticeColoring::curvature;
        lattice.color_floor = 0.0;
        lattice.color_reference = 1.0e-12;
        lattice.color_top = 4.0e-6;
        const LatticeFrame curved = frame_of(lattice);
        CHECK(curved.coloring == LatticeColoring::curvature);
        CHECK_THAT(double{curved.sources[1].weight}, WithinRel(gm::earth / std::pow(5.0e8, 3) / 4.0e-6, 1e-6));
        CHECK(curved.color_floor == 0.0F);
        CHECK_THAT(double{curved.color_reference}, WithinRel(2.5e-7, 1e-6));
    }
    SECTION("what cannot be drawn is not") {
        lattice.spacing = 0.0;
        CHECK_FALSE(frame_of(lattice).enabled);
        lattice.spacing = 1.0e8;
        lattice.radius = -1.0;
        CHECK_FALSE(frame_of(lattice).enabled);
    }
    SECTION("a new frame starts without a lattice") {
        stf::gfx::OrbitCamera camera;
        stf::gfx::SceneFrame scene;
        stf::gfx::SceneBuilder(scene, camera, 64, 64).set_lattice(lattice);
        REQUIRE(scene.lattice.enabled);
        const stf::gfx::SceneBuilder next(scene, camera, 64, 64);
        CHECK_FALSE(scene.lattice.enabled);
    }
    SECTION("with more bodies than there is room for, the heaviest are kept, in their order") {
        std::vector<LatticeTestBody> many;
        for (int i = 0; i < 20; ++i) {
            many.push_back(
                {.position = center + Vec3(1.0e8 * (i + 1), 0.0, 0.0), .gm = gm::moon * (1.0 + ((i * 7) % 20))});
        }
        const LatticeSetup crowd = make_lattice(many, center, 5.0e8, 1.25e8, 1.0e9);
        const LatticeFrame crowded = frame_of(described(crowd));
        REQUIRE(crowded.source_count == stf::gfx::max_lattice_sources);
        for (std::uint32_t i = 1; i < crowded.source_count; ++i) {
            CHECK(crowded.sources[i].amplitude > crowded.sources[i - 1].amplitude); // lightest first
        }
        CHECK_THAT(double{crowded.sources[0].amplitude},
                   WithinRel(stf::lattice_amplitude(5.0 * gm::moon, 1.0e9) / 5.0e8, 1e-6));
    }
}

// The reason for the care in the shader: single precision holds seven digits, and the
// lattice may be a millionth of the size of what pulls on it.
TEST_CASE("single precision draws the lattice where it belongs", "[gfx][lattice]") {
    const Vec3 sun(-1.0e8, 3.0e7, 0.0);
    const Vec3 earth(1.2e11, 0.9e11, 1.0e6);
    const Vec3 moon = earth + Vec3(-2.0e8, 3.2e8, 3.0e7);
    const std::vector<LatticeTestBody> system = {{.position = sun, .gm = gm::sun, .radius = 6.957e8},
                                                 {.position = earth, .gm = gm::earth, .radius = 6.3781e6},
                                                 {.position = moon, .gm = gm::moon, .radius = 1.7374e6}};

    SECTION("one body at the centre, pulling gently or hard") {
        // An amplitude of a thousandth of the radius, of a third, and of fifty times it.
        const double amplitude = GENERATE(5.0e5, 1.5e8, 2.5e10);
        const double body_radius = GENERATE(0.0, 6.3781e6);
        CAPTURE(amplitude, body_radius);
        const double exaggeration = amplitude / stf::lattice_amplitude(gm::earth, 1.0);
        const LatticeSetup setup = make_lattice({{.position = earth, .gm = gm::earth, .radius = body_radius}}, earth,
                                                5.0e8, 1.25e8, exaggeration);
        CHECK(worst_miss(setup, frame_of(described(setup))) < 3.0e-6);
    }
    SECTION("the Earth and the Moon, the lattice centred on either or between them") {
        const Vec3 center = GENERATE_COPY(earth, moon, Vec3(0.5 * (earth + moon)));
        const double radius = GENERATE(5.0e8, 4.0e7);
        const std::vector<LatticeTestBody> pair = {system[1], system[2]};
        const LatticeSetup setup = make_lattice(pair, center, radius, 0.25 * radius, 2.0e10);
        CHECK(worst_miss(setup, frame_of(described(setup))) < 3.0e-6);
    }
    SECTION("the Sun far outside the lattice, pulling 150 times the lattice's size") {
        // The whole field at the Earth: the Sun's pull is half its distance.
        const double exaggeration = 0.5 * 1.5e11 / stf::lattice_amplitude(gm::sun, 1.0);
        const LatticeSetup setup = make_lattice(system, earth, 5.0e8, 1.25e8, exaggeration);
        const LatticeFrame frame = frame_of(described(setup));
        REQUIRE(frame.source_count == 3);
        CHECK(frame.sources[2].amplitude > 100.0F); // in units of the lattice's radius
        CHECK(worst_miss(setup, frame) < 3.0e-6);
    }
    SECTION("a lattice a hundred kilometres across beside the Moon, in the whole field") {
        // The Sun is a million and a half lattice radii away and pulls three quarters of a
        // million of them; the Earth 3800 away, pulling two. Worked out directly, each pull
        // would be known to a tenth of the lattice at best.
        const double exaggeration = 0.5 * 1.5e11 / stf::lattice_amplitude(gm::sun, 1.0);
        const Vec3 center = moon + Vec3(1.2e6, -1.5e6, 4.0e5); // 200 km above the surface
        const LatticeSetup setup = make_lattice(system, center, 1.0e5, 2.5e4, exaggeration);
        const LatticeFrame frame = frame_of(described(setup));
        CHECK(frame.sources[2].amplitude > 5.0e5F);
        CHECK(worst_miss(setup, frame) < 1.0e-5);
    }
    SECTION("a far body pulling harder than it is distant") {
        // Not what the view asks for, but nothing breaks: the Sun's pull exaggerated to 200
        // times its distance, as it is when the Earth's own is made visible.
        const LatticeSetup setup = make_lattice(system, earth, 5.0e8, 1.25e8, 1.5e10);
        CHECK(worst_miss(setup, frame_of(described(setup))) < 3.0e-6);
    }
    SECTION("nodes inside a body") {
        // The lattice centred near the Earth's surface, smaller than the Earth.
        const Vec3 center = earth + Vec3(5.0e6, 2.0e6, -1.0e6);
        const double exaggeration = GENERATE(1.0e7, 2.0e10);
        const LatticeSetup setup = make_lattice({system[1], system[2]}, center, 4.0e6, 1.0e6, exaggeration);
        CHECK(worst_miss(setup, frame_of(described(setup))) < 3.0e-6);
    }
    SECTION("a body whose pull is shared out") {
        std::vector<LatticeTestBody> shared = system;
        shared[0].share = 0.3;
        const LatticeSetup setup =
            make_lattice(shared, earth, 5.0e8, 1.25e8, 0.5 * 1.5e11 / stf::lattice_amplitude(gm::sun, 1.0));
        CHECK(worst_miss(setup, frame_of(described(setup))) < 3.0e-6);
    }
}

TEST_CASE("single precision colours the lattice as it should be", "[gfx][lattice]") {
    const Vec3 sun(-1.0e8, 3.0e7, 0.0);
    const Vec3 earth(1.2e11, 0.9e11, 1.0e6);
    const Vec3 moon = earth + Vec3(-2.0e8, 3.2e8, 3.0e7);
    const std::vector<LatticeTestBody> system = {{.position = sun, .gm = gm::sun, .radius = 6.957e8},
                                                 {.position = earth, .gm = gm::earth, .radius = 6.3781e6},
                                                 {.position = moon, .gm = gm::moon, .radius = 1.7374e6}};
    const LatticeColoring coloring = GENERATE(LatticeColoring::curvature, LatticeColoring::slowing);
    const double radius = GENERATE(5.0e8, 2.0e7);
    CAPTURE(static_cast<int>(coloring), radius);

    LatticeSetup setup = make_lattice(system, earth, radius, 0.25 * radius, 2.0e10);
    LatticeDescription lattice = described(setup);
    lattice.coloring = coloring;
    // A scale from the edge of the lattice to the Earth's surface.
    const double low = stf::gfx::lattice_field(lattice, earth + Vec3(0.0, 0.0, radius));
    const double high = stf::gfx::lattice_field(lattice, earth + Vec3(0.0, 0.0, 6.3781e6 * 1.0001));
    if (coloring == LatticeColoring::curvature) {
        lattice.color_floor = 0.0;
        lattice.color_reference = low;
    } else {
        lattice.color_floor = low;
        lattice.color_reference = (high - low) / 1000.0;
    }
    lattice.color_top = high;
    const LatticeFrame frame = frame_of(lattice);

    double worst = 0.0;
    for (int i = -5; i <= 5; ++i) {
        for (int j = -5; j <= 5; ++j) {
            for (int k = -5; k <= 5; ++k) {
                const Vec3f place =
                    Vec3f(static_cast<float>(i) + 0.3F, static_cast<float>(j) - 0.2F, static_cast<float>(k) + 0.1F) /
                    5.5F;
                const double expected = stf::gfx::lattice_brightness(
                    lattice, stf::gfx::lattice_field(lattice, earth + radius * place.cast<double>()));
                worst = std::max(worst, std::abs(double{shader_brightness(frame, place)} - expected));
            }
        }
    }
    CHECK(worst < 1.0e-3); // a quarter of one step of an 8-bit colour
    // The ends of the scale are where they were put: the top at the Earth's surface, and at
    // the edge of the lattice the floor (for curvature, whose scale starts from zero, the
    // reference: ln 2 of the way up).
    CHECK_THAT(double{shader_brightness(frame, Vec3f(0.0F, 0.0F, static_cast<float>(6.3781e6 * 1.0001 / radius)))},
               WithinAbs(1.0, 1e-3));
    const double at_the_edge = coloring == LatticeColoring::curvature ? std::log(2.0) / std::log1p(high / low) : 0.0;
    CHECK_THAT(double{shader_brightness(frame, Vec3f(0.0F, 0.0F, 1.0F))}, WithinAbs(at_the_edge, 1e-3));
    // Inside the Earth clocks run slower still; its tides are weaker than at the surface.
    const float inside = shader_brightness(frame, Vec3f(0.0F, 0.0F, 0.0F));
    if (coloring == LatticeColoring::slowing) {
        CHECK(inside == 1.0F);
    } else {
        CHECK_THAT(double{inside}, WithinAbs(std::log1p(high / low / std::sqrt(2.0)) / std::log1p(high / low), 1e-3));
    }
}
