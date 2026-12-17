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
#include <Eigen/LU>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "support.hpp"

import stf.core;
import stf.spacetime;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::LatticeBody;
using stf::LatticeMap;
using stf::Mat3;
using stf::Vec3;
using stf::test::Bodies;

namespace {

// How much the lattice as drawn is squeezed at the node `flat`: the volume of a small cell
// there as drawn over its volume in the flat lattice.
double squeeze(const LatticeMap& map, const Vec3& flat, double step) {
    Mat3 gradient;
    for (int axis = 0; axis < 3; ++axis) {
        const Vec3 h = step * Vec3::Unit(axis);
        gradient.col(axis) = (map.drawn(flat + h) - map.drawn(flat - h)) / (2.0 * step);
    }
    return gradient.determinant();
}

} // namespace

TEST_CASE("the amplitude of a body's pull on the lattice", "[spacetime][fabric][lattice]") {
    using namespace stf::constants;
    // For the Sun, 2.2 km: three quarters of its Schwarzschild radius.
    CHECK_THAT(stf::lattice_amplitude(de440::gm_sun, 1.0), WithinRel(1.5 * de440::gm_sun / c2, 1e-15));
    CHECK_THAT(stf::lattice_amplitude(de440::gm_sun, 1.0), WithinAbs(2215.0, 1.0));
    CHECK_THAT(stf::lattice_amplitude(de440::gm_sun, 1.0e6),
               WithinRel(1.0e6 * stf::lattice_amplitude(de440::gm_sun, 1.0), 1e-15));
    // Without curvature of space (gamma = 0) there is none.
    CHECK(stf::lattice_amplitude(de440::gm_sun, 1.0, {.beta = 1.0, .gamma = 0.0}) == 0.0);
    CHECK_THAT(stf::lattice_amplitude(2.0, 7.0, {.beta = 1.0, .gamma = 0.6}, 1.0e-2),
               WithinRel(7.0 * 1.5 * 0.6 * 2.0e-2, 1e-15));
}

// The definition: the ball around the body out to where a node is drawn holds as much space
// as the ball out to the node holds in flat space.
TEST_CASE("nodes of the lattice are drawn where the balls around a body hold equal space",
          "[spacetime][fabric][lattice]") {
    const double amplitude = GENERATE(1.0e-9, 1.0e-3, 0.03, 1.0, 40.0, 1.0e5);
    const double radius = GENERATE(0.0, 0.5, 2.0);
    CAPTURE(amplitude, radius);

    // Going by where nodes are drawn, since from there the node is known in closed form.
    double previous = 0.0;
    for (double r = 1.0e-6; r < 1.0e6; r *= 1.37) {
        CAPTURE(r);
        // How much more space the ball out to r holds than a ball of that radius in flat
        // space, over 4 pi / 3; and so the node that is drawn at r.
        const double more = r < radius
                                ? 3.0 * amplitude * (r * r * r / radius - std::pow(r, 5) / (5.0 * std::pow(radius, 3)))
                                : 3.0 * amplitude * (r * r - radius * radius / 5.0);
        const double rho = std::cbrt(r * r * r + more);
        REQUIRE(rho > previous); // in the order they are drawn in: none passes another
        previous = rho;

        // rho - r, from rho^3 - r^3 = (rho - r) (rho^2 + rho r + r^2): right also where it is
        // a tiny part of the distance (far away) and where it is nearly all of it (close in).
        const double expected = more / (rho * rho + rho * r + r * r);
        const double shift = stf::lattice_shift(rho, amplitude, radius);
        CHECK_THAT(shift, WithinRel(expected, 1e-12));
        CHECK_THAT(stf::lattice_shift_at(r, amplitude, radius), WithinRel(expected, 1e-14));
        CHECK(shift > 0.0);
        CHECK(shift < amplitude); // never more than the amplitude
        CHECK(shift < rho);       // and never through the body and out the other side
    }
}

TEST_CASE("the shift of the lattice at its limits", "[spacetime][fabric][lattice]") {
    // Nothing is shifted at the centre, or without amplitude.
    CHECK(stf::lattice_shift(0.0, 3.0) == 0.0);
    CHECK(stf::lattice_shift(0.0, 3.0, 1.0) == 0.0);
    CHECK(stf::lattice_shift(5.0, 0.0) == 0.0);
    CHECK(stf::lattice_shift(5.0, -1.0, 1.0) == 0.0);
    CHECK(stf::lattice_shift_at(0.0, 3.0) == 0.0);
    CHECK(stf::lattice_shift_at(5.0, 0.0, 1.0) == 0.0);

    SECTION("far away it is the amplitude: the first-order displacement") {
        using namespace stf::constants;
        // The real thing: the Sun, at the Earth's distance. A (1 - A / rho + ...).
        const double a = stf::lattice_amplitude(de440::gm_sun, 1.0);
        CHECK_THAT(stf::lattice_shift(au, a), WithinRel(a * (1.0 - a / au), 1e-13));
        CHECK_THAT(stf::lattice_shift_at(au, a), WithinRel(a * (1.0 - a / au), 1e-13));

        Bodies sun;
        sun.add(de440::gm_sun, Vec3::Zero(), Vec3::Zero(), 6.957e8);
        for (const double distance : {7.0e8, 3.0e9, au, 30.0 * au}) {
            CAPTURE(distance);
            const double first_order = stf::lattice_displacement(sun.sources(), Vec3(distance, 0.0, 0.0), 1.0).norm();
            // They differ by the next order: the shift relative to the distance.
            CHECK_THAT(stf::lattice_shift(distance, a, 6.957e8), WithinRel(first_order, 2.0 * a / distance));
            CHECK(stf::lattice_shift(distance, a, 6.957e8) < first_order);
        }
    }
    SECTION("inside a body with a small pull it is the first-order displacement too") {
        Bodies body;
        body.add(2.0, Vec3::Zero(), Vec3::Zero(), 0.5);
        const double a = stf::lattice_amplitude(2.0, 1.0e-6, {}, 1.0e-2);
        for (const double distance : {0.01, 0.2, 0.4999, 0.5, 0.5001, 0.9}) {
            CAPTURE(distance);
            const double first_order =
                stf::lattice_displacement(body.sources(), Vec3(0.0, distance, 0.0), 1.0e-6, {}, 1.0e-2).norm();
            CHECK_THAT(stf::lattice_shift(distance, a, 0.5), WithinRel(first_order, 1e-6));
        }
    }
    SECTION("close to a strongly pulling point mass the nodes crowd in as the 3/2 power") {
        // r^3 is nothing beside 3 A r^2: r = sqrt(rho^3 / (3 A)).
        const double a = 1.0e6;
        for (const double rho : {1.0e-3, 0.1, 5.0}) {
            CAPTURE(rho);
            const double r = rho - stf::lattice_shift(rho, a);
            CHECK_THAT(r, WithinRel(std::sqrt(rho * rho * rho / (3.0 * a)), 1e-3));
        }
    }
    SECTION("it is continuous across the surface of a body") {
        const double a = 3.0;
        const double radius = 0.7;
        const double edge = std::cbrt(radius * radius * (radius + 2.4 * a)); // the node drawn on the surface
        CHECK_THAT(edge - stf::lattice_shift(edge, a, radius), WithinRel(radius, 1e-13));
        CHECK_THAT(stf::lattice_shift(edge * (1.0 - 1e-10), a, radius),
                   WithinRel(stf::lattice_shift(edge * (1.0 + 1e-10), a, radius), 1e-9));
    }
}

// The same property, found from the map itself: a small cell of the lattice as drawn is
// smaller than in the flat lattice by exactly as much as space there is larger than flat.
TEST_CASE("around one body every cell of the drawn lattice holds the same space", "[spacetime][fabric][lattice]") {
    const double exaggeration = GENERATE(0.01, 7.0, 3000.0);
    const stf::PpnParameters ppn = GENERATE(stf::PpnParameters{1.0, 1.0}, stf::PpnParameters{1.0, 0.6});
    const double inverse_c2 = 1.0e-2;
    const Vec3 center(1.0, -2.0, 0.5);
    const double body_radius = 0.5;
    Bodies body;
    body.add(2.0, center, Vec3::Zero(), body_radius);
    const std::vector<LatticeBody> pulling = {{.position = center,
                                               .amplitude = stf::lattice_amplitude(2.0, exaggeration, ppn, inverse_c2),
                                               .radius = body_radius}};
    const LatticeMap map(pulling);
    REQUIRE(map.pulls().size() == 1);
    CHECK(map.pulls()[0].center == center); // alone, a body pulls towards where it is
    CHECK(map.drawn(center) == center);
    CHECK(map.flat(center) == center);

    // Places outside the body, inside it, and (for strong pulls) deep inside it.
    const Vec3 direction = Vec3(1.0, -2.0, 0.5).normalized();
    const double distance = GENERATE(0.05, 0.3, 0.49, 0.8, 3.0, 40.0);
    CAPTURE(exaggeration, ppn.gamma, distance);
    const Vec3 position = center + distance * direction;
    const Vec3 flat = map.flat(position);
    CHECK((map.drawn(flat) - position).norm() < 1e-12 * distance);

    const double w = stf::local_field(body.sources(), position).potential;
    // the fraction by which space exceeds flat space
    const double more_space = exaggeration * 3.0 * ppn.gamma * w * inverse_c2;
    const double step = 1.0e-4 * (flat - center).norm();
    CHECK_THAT(squeeze(map, flat, step), WithinRel(1.0 / (1.0 + more_space), 1e-6));
}

TEST_CASE("without pull the lattice is drawn as it is", "[spacetime][fabric][lattice]") {
    const LatticeMap nothing;
    CHECK(nothing.bodies().empty());
    CHECK(nothing.pulls().empty());
    CHECK(nothing.drawn(Vec3(1.0, 2.0, 3.0)) == Vec3(1.0, 2.0, 3.0));
    CHECK(nothing.flat(Vec3(1.0, 2.0, 3.0)) == Vec3(1.0, 2.0, 3.0));

    const std::vector<LatticeBody> massless = {{.position = Vec3(1.0, 0.0, 0.0)},
                                               {.position = Vec3(-4.0, 2.0, 0.0), .radius = 1.0}};
    const LatticeMap flat(massless);
    CHECK(flat.pulls().size() == 2);
    CHECK(flat.drawn(Vec3(1.0, 2.0, 3.0)) == Vec3(1.0, 2.0, 3.0));
    CHECK(flat.drawn(Vec3(1.0, 0.0, 0.0)) == Vec3(1.0, 0.0, 0.0));
    CHECK(flat.flat(Vec3(-4.0, 2.5, 0.0)) == Vec3(-4.0, 2.5, 0.0));

    // A body whose pull is left out altogether is as good as massless.
    const std::vector<LatticeBody> left_out = {
        {.position = Vec3(1.0, 0.0, 0.0), .amplitude = 5.0, .radius = 0.1, .share = 0.0}};
    CHECK(LatticeMap(left_out).drawn(Vec3(1.0, 2.0, 3.0)) == Vec3(1.0, 2.0, 3.0));
}

TEST_CASE("among several bodies each is drawn where its own pull converges", "[spacetime][fabric][lattice]") {
    using namespace stf::constants;
    // The Sun, the Earth and the Moon: with the real pull, and with it exaggerated until the
    // Earth's is a quarter of the Moon's distance. The Sun's is then 200 times the Earth's
    // distance from it.
    const double exaggeration = GENERATE(1.0, 1.0e6, 1.5e10);
    CAPTURE(exaggeration);
    const Vec3 earth(1.2e11, 0.9e11, 0.0);
    const std::vector<LatticeBody> bodies = {
        {.position = earth, .amplitude = stf::lattice_amplitude(de440::gm_earth, exaggeration), .radius = 6.3781e6},
        {.position = Vec3(-4.0e5, 1.0e5, 0.0),
         .amplitude = stf::lattice_amplitude(de440::gm_sun, exaggeration),
         .radius = 6.957e8},
        {.position = earth + Vec3(-2.0e8, 3.2e8, 3.0e7),
         .amplitude = stf::lattice_amplitude(de440::gm_moon, exaggeration),
         .radius = 1.7374e6}};
    const LatticeMap map(bodies);

    // The lightest pulls first.
    REQUIRE(map.pulls().size() == 3);
    CHECK(map.pulls()[0].body == 2);
    CHECK(map.pulls()[1].body == 0);
    CHECK(map.pulls()[2].body == 1);
    CHECK(map.pulls()[2].center == bodies[1].position); // the heaviest, last, towards where it is
    CHECK(map.pulls()[1].amplitude == bodies[0].amplitude);
    CHECK(map.pulls()[1].radius == bodies[0].radius);

    const double size = 1.5e11;
    for (std::size_t b = 0; b < bodies.size(); ++b) {
        CAPTURE(b);
        const Vec3 flat = map.flat(bodies[b].position);
        CHECK((map.drawn(flat) - bodies[b].position).norm() <= 1e-13 * size);
        // Around it the lattice closes in on the body itself: nodes a little way off in
        // opposite directions are drawn on opposite sides of it, nearer than they are.
        const double near = 3.0 * bodies[b].radius;
        const Vec3 one = map.drawn(flat + Vec3(near, 0.0, 0.0)) - bodies[b].position;
        const Vec3 other = map.drawn(flat - Vec3(near, 0.0, 0.0)) - bodies[b].position;
        CHECK(one.x() > 0.0);
        CHECK(other.x() < 0.0);
        CHECK(one.norm() < near);
        CHECK(other.norm() < near);
        if (exaggeration == 1.5e10) {
            CHECK(one.norm() < 0.8 * near); // and by a lot
        }
    }
    // In the flat lattice the Earth is further from the Sun than it is drawn: the Sun has
    // pulled it in. With the real pull, by the Sun's 2.2 km.
    const double drawn_apart = (bodies[0].position - bodies[1].position).norm();
    const double flat_apart = (map.flat(bodies[0].position) - map.flat(bodies[1].position)).norm();
    CHECK(flat_apart > drawn_apart);
    if (exaggeration == 1.0) {
        CHECK_THAT(flat_apart - drawn_apart, WithinAbs(2215.0, 1.0));
    } else if (exaggeration == 1.5e10) {
        CHECK(flat_apart > 5.0 * drawn_apart);
    }

    SECTION("a node can be followed through the pulls one at a time") {
        const Vec3 flat = map.flat(earth) + Vec3(2.0e8, -1.0e8, 5.0e7);
        const auto steps = map.steps(flat);
        REQUIRE(steps.size() == 3);
        Vec3 node = flat;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            CAPTURE(i);
            const stf::LatticePull& pull = map.pulls()[i];
            CHECK(steps[i].offset == Vec3(node - pull.center));
            CHECK(steps[i].shift == stf::lattice_shift(steps[i].offset.norm(), pull.amplitude, pull.radius));
            CHECK(steps[i].shift >= 0.0);
            node -= steps[i].shift * steps[i].offset.normalized();
        }
        CHECK((node - map.drawn(flat)).norm() <= 1e-13 * size);
    }
    SECTION("the reverse map finds the node that is drawn at a place") {
        for (const Vec3& place : {Vec3(3.0e10, -2.0e10, 1.0e10), Vec3(earth + Vec3(1.0e8, 0.0, -2.0e8)),
                                  Vec3(earth + Vec3(-2.0e8, 3.2e8, 3.3e7)), Vec3(-5.0e11, 2.0e12, 1.0e11)}) {
            const Vec3 flat = map.flat(place);
            CHECK((map.drawn(flat) - place).norm() <= 1e-13 * place.norm());
            CHECK((map.flat(map.drawn(place)) - place).norm() <= 1e-13 * place.norm());
        }
    }
    SECTION("it does not matter in which order the bodies are given, or where the origin is") {
        const Vec3 moved(3.0e12, -1.0e12, 5.0e11);
        const std::vector<LatticeBody> rearranged = {
            {.position = bodies[2].position + moved, .amplitude = bodies[2].amplitude, .radius = bodies[2].radius},
            {.position = bodies[0].position + moved, .amplitude = bodies[0].amplitude, .radius = bodies[0].radius},
            {.position = bodies[1].position + moved, .amplitude = bodies[1].amplitude, .radius = bodies[1].radius}};
        const LatticeMap again(rearranged);
        // What the picture shows: where nodes are drawn relative to the bodies.
        for (const Vec3& offset : {Vec3(1.0e8, -2.0e8, 5.0e7), Vec3(-3.0e10, 1.0e10, 2.0e10)}) {
            const Vec3 node = map.flat(earth) + offset;
            const Vec3 same_node = again.flat(earth + moved) + offset;
            CHECK((map.drawn(node) + moved - again.drawn(same_node)).norm() <= 1e-10 * size);
        }
    }
    SECTION("a body's share of its pull scales what it does, not when its turn is") {
        std::vector<LatticeBody> shared = bodies;
        shared[1].share = 1.0e-9; // the Sun, all but left out: now the weakest pull, still the last
        const LatticeMap local(shared);
        CHECK(local.pulls()[2].body == 1);
        CHECK_THAT(local.pulls()[2].amplitude, WithinRel(1.0e-9 * bodies[1].amplitude, 1e-15));
        CHECK((local.drawn(local.flat(earth)) - earth).norm() <= 1e-13 * size);
        // The Earth is then hardly nearer the Sun in the picture than in the flat lattice:
        // by what the Earth and the Moon pull the Sun in, no longer by what the Sun pulls.
        const double apart = (local.flat(earth) - local.flat(bodies[1].position)).norm();
        CHECK(apart - drawn_apart > 0.9 * bodies[0].amplitude);
        CHECK(apart - drawn_apart < 1.1 * (bodies[0].amplitude + bodies[2].amplitude) + 1.0e-9 * bodies[1].amplitude);
        CHECK(apart - drawn_apart < 1.0e-4 * (flat_apart - drawn_apart));
    }
}

TEST_CASE("two equal bodies shape the lattice alike, to second order in their pulls", "[spacetime][fabric][lattice]") {
    const double amplitude = GENERATE(1.0e-4, 1.0e-2, 0.25);
    CAPTURE(amplitude);
    const std::vector<LatticeBody> pair = {{.position = Vec3(-1.0, 0.0, 0.0), .amplitude = amplitude, .radius = 0.05},
                                           {.position = Vec3(1.0, 0.0, 0.0), .amplitude = amplitude, .radius = 0.05}};
    const LatticeMap map(pair);
    const Vec3 left = map.flat(pair[0].position);
    const Vec3 right = map.flat(pair[1].position);
    CHECK((right - left).norm() > 2.0); // each has pulled the other in
    CHECK_THAT((right - left).norm() - 2.0, WithinRel(2.0 * amplitude, 0.6 * amplitude + 1e-3));
    CHECK(std::abs(right.y()) < 1e-12);
    CHECK(std::abs(right.z()) < 1e-12);

    // Mirror images of each other, but for the order in which the two pull.
    const Vec3 node(0.3, 0.9, -0.2);
    const Vec3 mirrored(-0.3, 0.9, -0.2);
    const Vec3 middle = 0.5 * (left + right);
    const Vec3 one = map.drawn(middle + node) - map.drawn(middle);
    const Vec3 other = map.drawn(middle + mirrored) - map.drawn(middle);
    CHECK(std::abs(one.x() + other.x()) < 2.0 * amplitude * amplitude);
    CHECK(std::abs(one.y() - other.y()) < 2.0 * amplitude * amplitude);

    // To first order in small pulls, cells shrink by the sum of what each body does alone.
    if (amplitude <= 1.0e-2) {
        const Vec3 place = map.drawn(node);
        const double more_space =
            2.0 * amplitude / (place - pair[0].position).norm() + 2.0 * amplitude / (place - pair[1].position).norm();
        CHECK_THAT(squeeze(map, node, 1.0e-4), WithinRel(1.0 - more_space, 3.0 * more_space * more_space));
    }
}

TEST_CASE("however strong the pulls, the lattice is never folded over", "[spacetime][fabric][lattice]") {
    // Two point masses and a body, each pulling far harder than they are apart. Adding such
    // pulls would turn the lattice between them inside out.
    const std::vector<LatticeBody> strong = {{.position = Vec3(-1.0, 0.0, 0.0), .amplitude = 1000.0},
                                             {.position = Vec3(1.0, 0.2, 0.0), .amplitude = 1500.0},
                                             {.position = Vec3(0.0, 3.0, 1.0), .amplitude = 40.0, .radius = 0.3}};
    const LatticeMap map(strong);
    for (const LatticeBody& body : strong) {
        CHECK((map.drawn(map.flat(body.position)) - body.position).norm() < 1e-12);
    }

    // Cells keep their handedness everywhere, and are never larger than in the flat lattice.
    const Vec3 middle = map.flat(Vec3(0.0, 1.0, 0.3));
    for (int i = -4; i <= 4; ++i) {
        for (int j = -4; j <= 4; ++j) {
            for (int k = -4; k <= 4; ++k) {
                const Vec3 node = middle + 7.3 * Vec3(i + 0.31, j - 0.17, k + 0.23);
                CAPTURE(i, j, k);
                const double volume = squeeze(map, node, 1.0e-3);
                REQUIRE(volume > 0.0);
                REQUIRE(volume < 1.0);
            }
        }
    }
    // No pull stretches anything: two nodes are never drawn further apart than they are.
    for (const Vec3& offset : {Vec3(0.5, 0.0, 0.0), Vec3(-3.0, 8.0, 1.0), Vec3(40.0, 40.0, -90.0)}) {
        const Vec3 a = middle + Vec3(1.0, -2.0, 0.5);
        CHECK((map.drawn(a + offset) - map.drawn(a)).norm() < offset.norm());
    }
    // And along a straight line of the flat lattice through the thick of it, nodes are drawn
    // in the order they have there.
    const Vec3 along = Vec3(1.0, 0.3, -0.2).normalized();
    double previous = -1.0e300;
    for (double t = -60.0; t <= 60.0; t += 0.5) {
        const double place = map.drawn(middle + t * along).dot(along);
        REQUIRE(place > previous);
        previous = place;
    }
}
