// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The lattice as the GPU draws it, against the same thing worked out on the CPU in double
// precision. Offscreen pictures, read back.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "lattice_support.hpp"
#include "renderer_under_test.hpp"

import stf.core;
import stf.gfx;
import stf.renderers;
import stf.spacetime;

using stf::Vec3;
using stf::gfx::Color;
using stf::gfx::Image;
using stf::gfx::LatticeColoring;
using stf::gfx::LatticeDescription;
using stf::gfx::OrbitCamera;
using stf::gfx::Renderer;
using stf::gfx::SceneBuilder;
using stf::gfx::SceneFrame;
using stf::test::LatticeSetup;
using stf::test::LatticeTestBody;
using stf::test::make_lattice;

namespace {

constexpr Color black{0.0F, 0.0F, 0.0F, 1.0F};
constexpr Color red{0.9F, 0.1F, 0.1F, 1.0F};
constexpr std::uint32_t size = 400;

namespace gm {
constexpr double sun = 1.3271244004127942e20;
constexpr double earth = 3.9860043550702266e14;
constexpr double moon = 4.9028001184575496e12;
} // namespace gm

std::unique_ptr<Renderer> make_renderer() {
    auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr);
    INFO((renderer ? std::string() : renderer.error()));
    REQUIRE(renderer.has_value());
    return std::move(*renderer);
}

Image draw(Renderer& renderer, const SceneFrame& frame) {
    renderer.render_scene(frame);
    auto image = renderer.read_scene();
    INFO((image ? std::string() : image.error()));
    REQUIRE(image.has_value());
    return std::move(*image);
}

Image draw_lattice(Renderer& renderer, const OrbitCamera& camera, const LatticeDescription& lattice) {
    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, size, size);
    builder.set_lattice(lattice);
    return draw(renderer, frame);
}

int brightness(std::span<const std::uint8_t, 4> pixel) {
    return int{pixel[0]} + int{pixel[1]} + int{pixel[2]};
}

// The brightest pixel within `reach` pixels of where `world` appears, if that is in the picture.
std::optional<int> brightest_near(const Image& image, const OrbitCamera& camera, const Vec3& world, int reach = 1) {
    const auto at = stf::gfx::project_to_screen(camera, world, image.width, image.height);
    if (!at) {
        return std::nullopt;
    }
    const int x = static_cast<int>(std::floor(at->x));
    const int y = static_cast<int>(std::floor(at->y));
    if (x < reach || y < reach || x + reach >= static_cast<int>(image.width) ||
        y + reach >= static_cast<int>(image.height)) {
        return std::nullopt;
    }
    int most = 0;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            most = std::max(
                most, brightness(image.pixel(static_cast<std::uint32_t>(x + dx), static_cast<std::uint32_t>(y + dy))));
        }
    }
    return most;
}

// The colour of a line where spacetime is flat.
const Vec3 quiet(0.40, 0.56, 0.95);

// The colour the shader gives a point of a line: `flat` is where it is in the flat lattice,
// relative to the centre and in units of the radius; `strength` that of its line.
std::array<double, 4> line_color(const LatticeSetup& setup, const LatticeDescription& lattice,
                                 const OrbitCamera& camera, const Vec3& flat, double strength) {
    const Vec3 place = setup.drawn(lattice.radius * flat);
    const double t = stf::gfx::lattice_brightness(lattice, stf::gfx::lattice_field(lattice, place));
    // Fainter towards the edge of the ball,
    const double distance = flat.norm();
    const double s = std::clamp((distance - 0.55) / 0.45, 0.0, 1.0);
    const double fade = 1.0 - s * s * (3.0 - 2.0 * s);
    // and on its far side: from full strength where the ball is nearest the eye to four tenths.
    const Vec3 eye = camera.eye();
    const double behind =
        std::clamp(((place - eye).norm() - (lattice.center - eye).norm()) / lattice.radius, -1.0, 1.0);
    const double depth = 0.7 - 0.3 * behind;
    const Vec3 strong(1.0, 0.86, 0.55);
    const Vec3 color = quiet + t * (strong - quiet);
    return {color.x(), color.y(), color.z(), lattice.opacity * strength * fade * depth * (0.7 + 0.3 * t)};
}

// Every line of the lattice as the CPU draws it, sampled finely: where the samples appear in
// the picture [pixels].
struct DrawnLines {
    std::vector<std::array<double, 2>> samples;

    DrawnLines(const LatticeSetup& setup, const OrbitCamera& camera) {
        const double radius = setup.description.radius;
        const double spacing = setup.description.spacing;
        const int each_side = static_cast<int>(stf::gfx::lattice_counts(setup.description).lines_each_side);
        for (int direction = 0; direction < 3; ++direction) {
            for (int i = -each_side; i <= each_side; ++i) {
                for (int j = -each_side; j <= each_side; ++j) {
                    for (int k = -600; k <= 600; ++k) {
                        Vec3 flat = Vec3::Zero();
                        flat[direction] = radius * k / 600.0;
                        flat[(direction + 1) % 3] = i * spacing;
                        flat[(direction + 2) % 3] = j * spacing;
                        if (flat.norm() >= radius) {
                            continue; // not drawn
                        }
                        if (const auto at = stf::gfx::project_to_screen(camera, setup.drawn(flat), size, size)) {
                            samples.push_back({at->x, at->y});
                        }
                    }
                }
            }
        }
    }

    /// How far [pixels] the place `world` appears from the nearest line.
    [[nodiscard]] double pixels_from(const OrbitCamera& camera, const Vec3& world) const {
        const auto target = stf::gfx::project_to_screen(camera, world, size, size);
        REQUIRE(target.has_value());
        double nearest = 1.0e300;
        for (const std::array<double, 2>& sample : samples) {
            nearest = std::min(nearest, std::hypot(sample[0] - target->x, sample[1] - target->y));
        }
        return nearest;
    }
};

// A camera looking at `focus` from a direction that lines nothing up.
OrbitCamera camera_at(const Vec3& focus, double distance) {
    OrbitCamera camera;
    camera.focus = focus;
    camera.distance = distance;
    camera.yaw = 0.5;
    camera.pitch = 0.4;
    return camera;
}

} // namespace

TEST_CASE("without masses the lattice is a regular grid of straight lines", STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 center(3.0e11, -1.0e11, 2.0e10);
    // So sparse that only the three lines through the centre are inside the ball for any
    // length: what is between them must be empty.
    LatticeSetup setup = make_lattice({}, center, 1.0e9, 0.95e9, 1.0);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 1.0;
    const OrbitCamera camera = camera_at(center, 4.0e9);
    const Image image = draw_lattice(*renderer, camera, lattice);

    // Along each axis through the centre, out to where the fade leaves little.
    for (int axis = 0; axis < 3; ++axis) {
        for (const double along : {-0.7, -0.45, -0.2, 0.0, 0.25, 0.5, 0.72}) {
            CAPTURE(axis, along);
            const auto lit = brightest_near(image, camera, center + along * 1.0e9 * Vec3::Unit(axis));
            REQUIRE(lit.has_value());
            CHECK(*lit > 60);
        }
        // Beyond the ball nothing.
        const auto beyond = brightest_near(image, camera, center + 1.1e9 * Vec3::Unit(axis));
        REQUIRE(beyond.has_value());
        CHECK(*beyond == 0);
    }
    // And nothing off the lines. (The lines one spacing from the centre are inside the ball
    // for a short way, faintly; places near those are left out.)
    const DrawnLines lines(setup, camera);
    int empty_places = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (const double a : {-0.45, -0.2, 0.25, 0.4}) {
            for (const double b : {-0.4, -0.25, 0.2, 0.45}) {
                const Vec3 between = center + 1.0e9 * (a * Vec3::Unit(axis) + b * Vec3::Unit((axis + 1) % 3));
                if (lines.pixels_from(camera, between) > 8.0) {
                    CAPTURE(axis, a, b);
                    const auto empty = brightest_near(image, camera, between);
                    REQUIRE(empty.has_value());
                    CHECK(*empty == 0);
                    ++empty_places;
                }
            }
        }
    }
    CHECK(empty_places >= 20);
    // The colour of a flat place, at the centre of a line three pixels wide: the quiet blue,
    // at the strength that lines have where nothing curves spacetime.
    for (const Vec3& flat : {Vec3(0.0, 0.0, 0.3), Vec3(0.0, 0.0, -0.4), Vec3(0.45, 0.0, 0.0), Vec3(0.0, -0.3, 0.0)}) {
        CAPTURE(flat.transpose());
        const auto at = stf::gfx::project_to_screen(camera, center + 1.0e9 * flat, size, size);
        REQUIRE(at.has_value());
        const auto pixel = image.pixel(static_cast<std::uint32_t>(at->x), static_cast<std::uint32_t>(at->y));
        const std::array<double, 4> expected = line_color(setup, lattice, camera, flat, 1.0);
        CHECK(std::abs(expected[0] - 0.40) < 1e-12); // nothing curves spacetime here
        for (std::size_t channel = 0; channel < 3; ++channel) {
            CAPTURE(channel);
            CHECK(std::abs(static_cast<double>(pixel[channel]) - 255.0 * expected[channel] * expected[3]) <= 5.0);
        }
        CHECK(pixel[3] == 255); // the picture itself stays opaque
    }
    // Lines on the near side of the lattice are drawn stronger than those on the far side.
    const Vec3 towards_eye = (camera.eye() - center).normalized();
    const double side = towards_eye.x() > 0.0 ? 1.0 : -1.0;
    REQUIRE(std::abs(towards_eye.x()) > 0.3); // if not, the two places below are equally far away
    const auto near_side = brightest_near(image, camera, center + side * 0.45e9 * Vec3::UnitX());
    const auto far_side = brightest_near(image, camera, center - side * 0.45e9 * Vec3::UnitX());
    REQUIRE((near_side.has_value() && far_side.has_value()));
    CHECK(*near_side > *far_side + 20);

    // Most of the picture is empty.
    std::size_t lit = 0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            lit += brightness(image.pixel(x, y)) > 0 ? 1 : 0;
        }
    }
    CHECK(lit > 1000);
    CHECK(lit < 12000);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("in an orthographic picture the lattice is sorted into near and far along the line of sight",
          STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 center(3.0e11, -1.0e11, 2.0e10);
    // Only the three lines through the centre, as above.
    LatticeSetup setup = make_lattice({}, center, 1.0e9, 0.95e9, 1.0);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 1.0;

    SECTION("places equally far along the line of sight are drawn equally strong") {
        // Looking along -x from close by, with a picture wide enough to take in the line
        // along y to half the radius. Every point of that line is as far in front of the
        // viewer as the centre, though its distance from the eye grows by a third of the
        // radius along the way: a rule that went by that distance would dim the line by a
        // fourteenth between the two places compared here (17 of the 240 or so it has).
        OrbitCamera camera;
        camera.focus = center;
        camera.distance = 0.6e9;
        camera.yaw = 0.0;
        camera.pitch = 0.0;
        camera.vertical_fov = 1.6;
        camera.orthographic = true;
        const Image image = draw_lattice(*renderer, camera, lattice);
        for (const int axis : {1, 2}) {
            for (const double side : {-1.0, 1.0}) {
                CAPTURE(axis, side);
                const auto near_middle = brightest_near(image, camera, center + side * 0.12e9 * Vec3::Unit(axis));
                const auto far_out = brightest_near(image, camera, center + side * 0.5e9 * Vec3::Unit(axis));
                REQUIRE((near_middle.has_value() && far_out.has_value()));
                CHECK(*near_middle > 200);
                // (Software renderers blend a little differently: llvmpipe is 8 apart.)
                CHECK(std::abs(*near_middle - *far_out) <= 10);
            }
        }
    }
    SECTION("and the near side is drawn stronger than the far side") {
        OrbitCamera camera = camera_at(center, 4.0e9);
        camera.orthographic = true;
        const Image image = draw_lattice(*renderer, camera, lattice);
        const Vec3 towards_eye = -camera.forward();
        for (int axis = 0; axis < 3; ++axis) {
            CAPTURE(axis);
            const double side = towards_eye[axis] > 0.0 ? 1.0 : -1.0;
            REQUIRE(std::abs(towards_eye[axis]) > 0.3);
            const auto near_side = brightest_near(image, camera, center + side * 0.45e9 * Vec3::Unit(axis));
            const auto far_side = brightest_near(image, camera, center - side * 0.45e9 * Vec3::Unit(axis));
            REQUIRE((near_side.has_value() && far_side.has_value()));
            CHECK(*near_side > *far_side + 20);
            // By as much as the two places differ along the line of sight: 0.3 of the full
            // strength for each radius, so 0.27 |towards_eye| here, of a line that is 0.7 of
            // full strength at the centre.
            const auto middle = brightest_near(image, camera, center + side * 0.1e9 * Vec3::Unit(axis));
            REQUIRE(middle.has_value());
            const double expected = 0.27 * std::abs(towards_eye[axis]) / 0.7 * (*middle);
            CHECK(std::abs((*near_side - *far_side) - expected) < 0.15 * expected + 6.0);
        }
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the lattice's lines are spaced as described, the odd ones at their own strength",
          STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 center(1.0e10, 2.0e10, -3.0e10);
    LatticeSetup setup = make_lattice({}, center, 1.0e9, 0.25e9, 1.0);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 1.0;
    lattice.subdivisions = 4;
    const double fine = GENERATE(1.0, 0.4, 0.0);
    lattice.fine_strength = fine;
    CAPTURE(fine);

    // Looking straight along y from far away through a long lens: the lines along y are
    // seen end on, as dots, and those along x and z as a grid, each of its lines being all
    // the lines of the lattice at that place, one behind the other.
    OrbitCamera camera;
    camera.focus = center;
    camera.distance = 4.0e11;
    camera.yaw = -1.5707963267948966;
    camera.pitch = 0.0;
    camera.vertical_fov = 0.006;
    const Image image = draw_lattice(*renderer, camera, lattice);
    REQUIRE((camera.forward() - Vec3(0.0, 1.0, 0.0)).norm() < 1e-9); // if not, this test is looking the wrong way

    // What is seen at (x, z) spacings from the centre, x between two lines: every line along
    // x at that z, blended over one another. Of one colour, so in any order: what shows
    // through all of them is the product of what shows through each.
    const auto expected = [&](double x, int z) {
        double through = 1.0;
        for (int j = -4; j <= 4; ++j) {
            const Vec3 flat = 0.25 * Vec3(x, j, z);
            const bool odd = (j % 2 != 0) || (z % 2 != 0);
            through *= 1.0 - line_color(setup, lattice, camera, flat, odd ? fine : 1.0)[3];
        }
        return quiet.sum() * 255.0 * (1.0 - through);
    };
    const auto seen = [&](double x, double z) {
        const auto lit = brightest_near(image, camera, center + 0.25e9 * Vec3(x, 0.0, z));
        REQUIRE(lit.has_value());
        return *lit;
    };
    for (const int z : {-2, -1, 0, 1, 2, 3}) {
        CAPTURE(z);
        CHECK(std::abs(seen(0.5, z) - expected(0.5, z)) <= 15.0);
    }
    // Lines at odd multiples of the spacing are as strong as they are said to be, those at
    // even ones more so (unless all are equal).
    if (fine == 0.0) {
        CHECK(seen(0.5, 1.0) == 0);
        CHECK(seen(0.5, -1.0) == 0);
    } else {
        CHECK(seen(0.5, 1.0) > 40);
    }
    if (fine < 1.0) {
        CHECK(seen(0.5, 0.0) > seen(0.5, 1.0) + 40);
    }
    // Between the lines, nothing.
    CHECK(seen(0.5, 0.5) == 0);
    CHECK(seen(-1.5, 1.5) == 0);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the lattice is drawn in towards a body as the CPU says", STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    // A body off the centre, pulling with a third of the lattice's radius: a point mass, a
    // small body, and one so large that many of the nodes checked are inside it (where the
    // lattice is drawn in less than around a point mass).
    const double body_radius = GENERATE(0.0, 8.0e7, 3.5e8);
    const Vec3 body = center + Vec3(3.0e8, 2.0e8, 1.5e8);
    const double exaggeration = 3.3e8 / stf::lattice_amplitude(gm::earth, 1.0);
    LatticeSetup setup =
        make_lattice({{.position = body, .gm = gm::earth, .radius = body_radius}}, center, 1.0e9, 0.5e9, exaggeration);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 1.0;
    const OrbitCamera camera = camera_at(center, 3.2e9);
    const Image image = draw_lattice(*renderer, camera, lattice);
    const DrawnLines lines(setup, camera);

    // Points all along the lines through the centre and through the nodes next to it: lit
    // where the CPU draws them. And where they would be without the pull there is nothing
    // now, unless the pull has moved them along their own line or brought another line there.
    int checked = 0;
    int moved = 0;
    for (int direction = 0; direction < 3; ++direction) {
        for (int i = -1; i <= 1; ++i) {
            for (int j = -1; j <= 1; ++j) {
                for (int step = -7; step <= 7; ++step) {
                    Vec3 flat = Vec3::Zero();
                    flat[direction] = 0.09e9 * step + 0.02e9;
                    flat[(direction + 1) % 3] = 0.5e9 * i;
                    flat[(direction + 2) % 3] = 0.5e9 * j;
                    if (flat.norm() > 0.7e9) {
                        continue; // faded
                    }
                    CAPTURE(body_radius, direction, i, j, step);
                    const auto lit = brightest_near(image, camera, setup.drawn(flat));
                    if (!lit) {
                        continue; // out of the picture
                    }
                    CHECK(*lit > 60);
                    ++checked;

                    const Vec3 unpulled = center + flat;
                    if (lines.pixels_from(camera, unpulled) > 8.0) {
                        const auto empty = brightest_near(image, camera, unpulled);
                        REQUIRE(empty.has_value());
                        CHECK(*empty == 0);
                        ++moved;
                    }
                }
            }
        }
    }
    CHECK(checked > 150);
    CHECK(moved >= 15); // the test would say little if nothing had moved
    // The lattice has closed in on the body: the node next to the centre on the body's side
    // is drawn a good deal nearer the body than it is in the flat lattice.
    const Vec3 node = setup.drawn(Vec3(0.5e9, 0.5e9, 0.0));
    CHECK((node - body).norm() < 0.75 * (center + Vec3(0.5e9, 0.5e9, 0.0) - body).norm());
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("lines of the lattice are bright where spacetime is curved", STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    const LatticeColoring coloring = GENERATE(LatticeColoring::curvature, LatticeColoring::slowing);
    CAPTURE(static_cast<int>(coloring));
    // The Earth at the centre, pulling gently, so that the lines stay nearly where they are.
    LatticeSetup setup =
        make_lattice({{.position = center, .gm = gm::earth, .radius = 6.3781e6}}, center, 1.0e9, 0.95e9, 1.0e9);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 0.8;
    lattice.coloring = coloring;
    const double low = stf::gfx::lattice_field(lattice, center + Vec3(0.0, 0.0, 1.0e9));
    const double high = stf::gfx::lattice_field(lattice, center + Vec3(0.0, 0.0, 3.0e7));
    lattice.color_floor = coloring == LatticeColoring::slowing ? low : 0.0;
    lattice.color_reference = coloring == LatticeColoring::slowing ? (high - low) / 1000.0 : low;
    lattice.color_top = high;
    const OrbitCamera camera = camera_at(center, 3.2e9);
    const Image image = draw_lattice(*renderer, camera, lattice);

    // The colour at the centre of a line three pixels wide, over black, is the line's
    // colour times its opacity.
    int warm = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (const double along : {-0.6, -0.35, -0.12, 0.05, 0.2, 0.5}) {
            CAPTURE(axis, along);
            const Vec3 flat = along * Vec3::Unit(axis);
            const std::array<double, 4> expected = line_color(setup, lattice, camera, flat, 1.0);
            const auto at = stf::gfx::project_to_screen(camera, setup.drawn(1.0e9 * flat), size, size);
            REQUIRE(at.has_value());
            const auto pixel = image.pixel(static_cast<std::uint32_t>(at->x), static_cast<std::uint32_t>(at->y));
            // (Close to the Earth the colour changes within a pixel: allow for that.)
            const double allowed = std::abs(along) < 0.15 ? 20.0 : 10.0;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                CAPTURE(channel);
                CHECK(std::abs(static_cast<double>(pixel[channel]) - 255.0 * expected[channel] * expected[3]) <=
                      allowed);
            }
            warm += pixel[0] > pixel[2] ? 1 : 0;
        }
    }
    CHECK(warm >= 3);  // near the Earth
    CHECK(warm <= 12); // and not far from it
    CHECK(renderer->error_count() == 0);
}

// The picture is in how the pull differs across the lattice; the pull itself may be a
// million times larger.
TEST_CASE("the GPU draws a small lattice where it belongs in the field of far, heavy bodies",
          STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 sun(-1.0e8, 3.0e7, 0.0);
    const Vec3 earth(1.2e11, 0.9e11, 1.0e6);
    const Vec3 moon = earth + Vec3(-2.0e8, 3.2e8, 3.0e7);
    const std::vector<LatticeTestBody> system = {{.position = sun, .gm = gm::sun, .radius = 6.957e8},
                                                 {.position = earth, .gm = gm::earth, .radius = 6.3781e6},
                                                 {.position = moon, .gm = gm::moon, .radius = 1.7374e6}};
    // The whole field, the Sun pulling half its distance.
    const double exaggeration = 0.5 * 1.5e11 / stf::lattice_amplitude(gm::sun, 1.0);

    const int which = GENERATE(0, 1);
    CAPTURE(which);
    // At the Earth, a lattice the size of the Moon's orbit; and beside the Moon, one a
    // hundred kilometres across, a million and a half of its radii from the Sun.
    const Vec3 center = which == 0 ? earth : Vec3(moon + Vec3(1.2e6, -1.5e6, 4.0e5));
    const double radius = which == 0 ? 5.0e8 : 1.0e5;
    LatticeSetup setup = make_lattice(system, center, radius, 0.95 * radius, exaggeration);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 1.0;
    const OrbitCamera camera = camera_at(center, 3.2 * radius);
    const Image image = draw_lattice(*renderer, camera, lattice);

    for (int axis = 0; axis < 3; ++axis) {
        for (const double along : {-0.6, -0.3, 0.0, 0.2, 0.45, 0.65}) {
            CAPTURE(axis, along);
            const auto lit = brightest_near(image, camera, setup.drawn(along * radius * Vec3::Unit(axis)));
            REQUIRE(lit.has_value());
            CHECK(*lit > 120);
        }
    }
    // And only there: the Sun squeezes the lattice evenly, it does not scatter it.
    const DrawnLines lines(setup, camera);
    int empty_places = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (const double a : {-0.45, -0.2, 0.25, 0.4}) {
            for (const double b : {-0.4, -0.25, 0.2, 0.45}) {
                const Vec3 between = setup.drawn(radius * (a * Vec3::Unit(axis) + b * Vec3::Unit((axis + 1) % 3)));
                if (lines.pixels_from(camera, between) > 8.0) {
                    CAPTURE(axis, a, b);
                    const auto empty = brightest_near(image, camera, between);
                    REQUIRE(empty.has_value());
                    CHECK(*empty == 0);
                    ++empty_places;
                }
            }
        }
    }
    CHECK(empty_places >= 10);
    // The Sun's pull has squeezed the lattice across the direction to it, which is why this
    // is a test: the nodes are not where they would be without it.
    const Vec3 across = (sun - center).cross(Vec3::UnitZ()).normalized();
    const double squeezed = (setup.drawn(0.6 * radius * across) - center).norm();
    CHECK(squeezed < 0.57 * radius);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the lattice is drawn with the bodies and the sheet", STF_RENDERER_TAG "[gpu][lattice]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const Vec3 center(1.2e11, 0.9e11, 1.0e6);
    LatticeSetup setup =
        make_lattice({{.position = center, .gm = gm::earth, .radius = 6.3781e6}}, center, 1.0e9, 0.95e9, 1.0e9);
    LatticeDescription lattice = described(setup);
    lattice.line_width = 3.0;
    lattice.opacity = 1.0;
    const OrbitCamera camera = camera_at(center, 3.2e9);

    SECTION("a body hides the lines behind it and inside it, not those in front") {
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_lattice(lattice);
        builder.add_sphere(center, 1.5e8, red, true);
        const Image image = draw(*renderer, frame);

        const auto middle = image.pixel(size / 2, size / 2);
        CHECK(middle[0] > 200);
        CHECK(middle[2] < 60); // the body, not the line through its centre
        // The line along the viewing direction comes out of the body towards the camera...
        const Vec3 towards = -camera.forward();
        const Vec3 axis = Vec3::Unit(0); // the x line: partly towards the camera
        const double sign = axis.dot(towards) > 0.0 ? 1.0 : -1.0;
        const auto in_front = brightest_near(image, camera, setup.drawn(sign * 0.4e9 * axis));
        const auto behind = brightest_near(image, camera, setup.drawn(-sign * 0.4e9 * axis));
        REQUIRE((in_front.has_value() && behind.has_value()));
        CHECK(*in_front > 150);
        CHECK(*behind > 150); // ...and well away from the body it is seen on the far side too
    }
    SECTION("with a sheet in the frame as well") {
        const std::vector<stf::gfx::SheetSource> sources = {{center, gm::earth / stf::constants::c2, 6.3781e6}};
        stf::gfx::SheetDescription sheet;
        sheet.origin = center;
        sheet.radius = 3.0e9;
        sheet.sources = sources;
        sheet.finest_detail = 1.0e6;
        sheet.floor = stf::gfx::sheet_slowing(sources, center + Vec3(3.0e9, 0.0, 0.0));
        sheet.reference = 1.0e-12;
        sheet.depth_scale = 3.0e7;
        sheet.deepest = 2.0e8;
        sheet.grid_spacing = 1.0e8;
        sheet.opacity = 0.8;

        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        builder.set_sheet(sheet);
        builder.set_lattice(lattice);
        const Image image = draw(*renderer, frame);
        // A line of the lattice above the sheet is drawn on top of it, undimmed.
        const auto above = brightest_near(image, camera, setup.drawn(0.4e9 * Vec3::UnitZ()));
        REQUIRE(above.has_value());
        CHECK(*above > 300);
    }
    SECTION("a frame without a lattice draws none") {
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, size, size);
        const Image image = draw(*renderer, frame);
        for (std::uint32_t y = 0; y < size; y += 7) {
            for (std::uint32_t x = 0; x < size; x += 7) {
                REQUIRE(brightness(image.pixel(x, y)) == 0);
            }
        }
    }
    CHECK(renderer->error_count() == 0);
}
