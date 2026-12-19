// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "renderer_under_test.hpp"

import stf.core;
import stf.gfx;
import stf.renderers;

using stf::Vec3;
using stf::gfx::Color;
using stf::gfx::Image;
using stf::gfx::OrbitCamera;
using stf::gfx::Renderer;
using stf::gfx::SceneBuilder;
using stf::gfx::SceneFrame;

namespace {

constexpr Color red{0.9F, 0.1F, 0.1F, 1.0F};
constexpr Color blue{0.1F, 0.2F, 0.9F, 1.0F};
constexpr Color white{1.0F, 1.0F, 1.0F, 1.0F};
constexpr Color black{0.0F, 0.0F, 0.0F, 1.0F};

std::unique_ptr<Renderer> make_renderer() {
    auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr);
    INFO((renderer ? std::string() : renderer.error()));
    REQUIRE(renderer.has_value());
    return std::move(*renderer);
}

// A camera looking along -x at the origin from 1000 km, with north up.
OrbitCamera simple_camera() {
    OrbitCamera camera;
    camera.focus = Vec3::Zero();
    camera.distance = 1.0e6;
    camera.yaw = 0.0;
    camera.pitch = 0.0;
    camera.vertical_fov = 0.5;
    return camera;
}

Image draw(Renderer& renderer, const SceneFrame& frame) {
    renderer.render_scene(frame);
    auto image = renderer.read_scene();
    INFO((image ? std::string() : image.error()));
    REQUIRE(image.has_value());
    REQUIRE(image->width == frame.width);
    REQUIRE(image->height == frame.height);
    return std::move(*image);
}

// True if the pixel is within `tolerance` (of 255) of the colour in every channel.
bool is_color(std::span<const std::uint8_t, 4> pixel, Color color, int tolerance = 3) {
    const std::array<float, 3> wanted = {color.r, color.g, color.b};
    for (std::size_t i = 0; i < 3; ++i) {
        if (std::abs(int{pixel[i]} - static_cast<int>(std::lround(wanted[i] * 255.0F))) > tolerance) {
            return false;
        }
    }
    return true;
}

int brightness(std::span<const std::uint8_t, 4> pixel) {
    return int{pixel[0]} + int{pixel[1]} + int{pixel[2]};
}

// Radius in pixels of the outline of a sphere of radius `radius` centred `range` in front of
// the camera: the outline is where lines of sight touch the sphere, at the angle asin(R/d).
double outline_radius(const OrbitCamera& camera, double radius, double range, double viewport_height) {
    const double angle = std::asin(radius / range);
    return std::tan(angle) / std::tan(0.5 * camera.vertical_fov) * 0.5 * viewport_height;
}

} // namespace

TEST_CASE("an adapter is found and a renderer starts without a window", STF_RENDERER_TAG "[gpu]") {
    const auto adapters = stf::gfx::list_adapters(STF_TEST_RENDERER);
    REQUIRE_FALSE(adapters.empty());
    for (const auto& adapter : adapters) {
        CHECK(adapter.api != stf::gfx::GpuApi::automatic);
        CHECK_FALSE(adapter.device.empty());
    }

    const std::unique_ptr<Renderer> renderer = make_renderer();
    CHECK(renderer->name() == STF_TEST_RENDERER);
    CHECK(renderer->adapter().api == adapters.front().api);
    CHECK(renderer->adapter().device == adapters.front().device);
    CHECK(renderer->error_count() == 0);

    // Nothing has been drawn, and there is no window.
    CHECK_FALSE(renderer->read_scene().has_value());
    CHECK_FALSE(renderer->begin_frame(640, 480));
    CHECK_FALSE(renderer->read_window().has_value());
    renderer->begin_ui(); // harmless without a window
    renderer->show_scene(0.0F, 0.0F, 1.0F, 1.0F);
    renderer->end_frame();
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("asking for an API that is not compiled in or not present finds nothing", STF_RENDERER_TAG "[gpu]") {
    // No machine offers all of these.
    int found = 0;
    for (const stf::gfx::GpuApi api : stf::gfx::all_gpu_apis()) {
        const auto adapters = stf::gfx::list_adapters(STF_TEST_RENDERER, {.api = api});
        for (const auto& adapter : adapters) {
            CHECK(adapter.api == api);
        }
        if (adapters.empty()) {
            const auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr, {.api = api});
            REQUIRE_FALSE(renderer.has_value());
            CHECK(renderer.error().contains(stf::gfx::to_string(api)));
        } else {
            ++found;
        }
    }
    CHECK(found >= 1);
    CHECK(found < 6);
}

TEST_CASE("shaders left to the GPU's own arithmetic draw the same simple scene", STF_RENDERER_TAG "[gpu]") {
    // Exact arithmetic is asked for unless the options say otherwise. Without it the GPU may
    // round as it likes, which a body and a line near the origin do not show: what it costs
    // is far from the centre of the sheet (see the tests of the sheet).
    const OrbitCamera camera = simple_camera();
    stf::Vec3Array across(2);
    across.set(0, camera.focus - 0.3e6 * camera.right() + 0.2e6 * camera.up());
    across.set(1, camera.focus + 0.3e6 * camera.right() + 0.25e6 * camera.up());
    SceneFrame frame;
    frame.background = black;
    frame.line_width = 3.0F;
    SceneBuilder builder(frame, camera, 160, 120);
    builder.add_sphere(camera.focus, 1.0e5, red, false);
    builder.add_polyline(across.view(), 2, Vec3::Zero(), Color{0.2F, 0.8F, 0.4F, 1.0F});

    std::vector<Image> pictures;
    for (const stf::gfx::ShaderMath math : stf::gfx::all_shader_math()) {
        CAPTURE(stf::gfx::to_string(math));
        auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr, {.shader_math = math});
        INFO((renderer ? std::string() : renderer.error()));
        REQUIRE(renderer.has_value());
        // What it does is what was asked for where the GPU API lets it be chosen (Metal); bgfx's
        // shaders for Direct3D are exact whatever is asked, and Vulkan and OpenGL leave it to
        // the driver.
        const stf::gfx::GpuApi api = (*renderer)->adapter().api;
        const std::string_view library = STF_TEST_RENDERER;
        if (api == stf::gfx::GpuApi::metal) {
            CHECK((*renderer)->shader_math() == math);
        } else if (library == "bgfx" && (api == stf::gfx::GpuApi::d3d11 || api == stf::gfx::GpuApi::d3d12)) {
            CHECK((*renderer)->shader_math() == stf::gfx::ShaderMath::exact);
        } else if (api == stf::gfx::GpuApi::vulkan || api == stf::gfx::GpuApi::opengl ||
                   api == stf::gfx::GpuApi::opengles) {
            CHECK((*renderer)->shader_math() == stf::gfx::ShaderMath::fast);
        }
        pictures.push_back(draw(**renderer, frame));
        CHECK((*renderer)->error_count() == 0);
    } // one renderer at a time: bgfx has no more

    REQUIRE(pictures.size() == 3); // exact first, then what is less so
    int lit = 0;
    for (std::size_t i = 0; i < pictures[0].rgba.size(); ++i) {
        lit += (i % 4 != 3 && pictures[0].rgba[i] > 100) ? 1 : 0;
    }
    CHECK(lit > 1000); // the body and the line are there
    for (std::size_t other = 1; other < pictures.size(); ++other) {
        CAPTURE(other);
        REQUIRE(pictures[0].rgba.size() == pictures[other].rgba.size());
        int most = 0;
        for (std::size_t i = 0; i < pictures[0].rgba.size(); ++i) {
            most = std::max(most, std::abs(int{pictures[0].rgba[i]} - int{pictures[other].rgba[i]}));
        }
        CHECK(most <= 2);
    }
}

TEST_CASE("a renderer says how far it has got preparing to draw, and gets there", STF_RENDERER_TAG "[gpu]") {
    // Dawn compiles its shaders on threads of its own while the program goes on; bgfx's are
    // compiled with the program, and it is ready at once.
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const auto began = std::chrono::steady_clock::now();
    int done = 0;
    while (const std::optional<stf::gfx::Preparation> preparation = renderer->preparing()) {
        CHECK(preparation->total > 0);
        CHECK(preparation->done >= done);
        CHECK(preparation->done < preparation->total);
        CHECK(std::ssize(preparation->waiting) == preparation->total - preparation->done);
        CHECK(preparation->seconds >= 0.0);
        CHECK_FALSE(preparation->kept); // no place to keep them was given
        done = preparation->done;
        REQUIRE(std::chrono::steady_clock::now() - began < std::chrono::minutes(15));
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    renderer->finish_preparing(); // nothing is left to wait for
    CHECK_FALSE(renderer->preparing().has_value());
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("shaders kept at one start draw the same picture at the next", STF_RENDERER_TAG "[gpu]") {
    namespace fs = std::filesystem;
    const fs::path cache = fs::temp_directory_path() /
                           std::format("stf-shader-cache-{}-{:08x}", STF_TEST_RENDERER, std::random_device{}());
    fs::remove_all(cache);
    const OrbitCamera camera = simple_camera();
    stf::Vec3Array across(2);
    across.set(0, camera.focus - 0.3e6 * camera.right() + 0.2e6 * camera.up());
    across.set(1, camera.focus + 0.3e6 * camera.right() + 0.25e6 * camera.up());
    SceneFrame frame;
    frame.background = black;
    frame.line_width = 3.0F;
    SceneBuilder builder(frame, camera, 160, 120);
    builder.add_sphere(camera.focus, 1.0e5, red, false);
    builder.add_polyline(across.view(), 2, Vec3::Zero(), Color{0.2F, 0.8F, 0.4F, 1.0F});

    std::vector<Image> pictures;
    for (int start = 0; start < 2; ++start) {
        CAPTURE(start);
        auto renderer = stf::gfx::create_renderer(STF_TEST_RENDERER, nullptr, {.shader_cache = cache});
        INFO((renderer ? std::string() : renderer.error()));
        REQUIRE(renderer.has_value());
        if (const auto preparation = (*renderer)->preparing()) {
            CHECK(preparation->kept);
        }
        pictures.push_back(draw(**renderer, frame));
        CHECK((*renderer)->error_count() == 0);
    } // one renderer at a time: bgfx has no more
    if (std::string_view(STF_TEST_RENDERER) == "dawn") {
        // Compiled at the first start, and kept: every API Dawn draws through has something
        // to keep.
        std::error_code error;
        CHECK(std::distance(fs::directory_iterator(cache, error), fs::directory_iterator()) > 0);
    }
    REQUIRE(pictures.size() == 2);
    CHECK(pictures[0].rgba == pictures[1].rgba);
    std::error_code ignored;
    fs::remove_all(cache, ignored);
}

TEST_CASE("an empty scene is the background colour, at the size asked for", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    SceneFrame frame;
    const SceneBuilder builder(frame, simple_camera(), 64, 48);
    frame.background = Color{0.2F, 0.4F, 0.6F, 1.0F};

    Image image = draw(*renderer, frame);
    bool uniform = true;
    for (std::uint32_t y = 0; y < image.height; ++y) {
        for (std::uint32_t x = 0; x < image.width; ++x) {
            uniform = uniform && is_color(image.pixel(x, y), frame.background, 1) && image.pixel(x, y)[3] == 255;
        }
    }
    CHECK(uniform);

    // The picture follows the frame's size.
    const SceneBuilder wide(frame, simple_camera(), 100, 30);
    image = draw(*renderer, frame);
    CHECK(image.width == 100);
    CHECK(image.height == 30);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("a sphere appears where and as large as the camera says", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const std::uint32_t size = 201; // odd: the focus is the middle of pixel (100, 100)
    const double radius = 1.0e5;

    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, size, size);
    builder.add_sphere(camera.focus, radius, red, false);
    const Image image = draw(*renderer, frame);

    // Lit from the camera, the middle of the disc shows the colour as authored.
    INFO("centre pixel: " << int{image.pixel(100, 100)[0]} << ", " << int{image.pixel(100, 100)[1]} << ", "
                          << int{image.pixel(100, 100)[2]});
    CHECK(is_color(image.pixel(100, 100), red));

    // The outline: count lit pixels along the middle row and column.
    const double expected = outline_radius(camera, radius, camera.distance, size);
    int across = 0;
    int down = 0;
    for (std::uint32_t i = 0; i < size; ++i) {
        across += brightness(image.pixel(i, 100)) > 20 ? 1 : 0;
        down += brightness(image.pixel(100, i)) > 20 ? 1 : 0;
    }
    INFO("expected outline radius " << expected << " px; lit pixels across " << across << ", down " << down);
    CHECK(std::abs(across - 2.0 * expected) < 2.0);
    CHECK(std::abs(down - 2.0 * expected) < 2.0);

    // Symmetric about the middle, and dark outside the disc.
    const auto r = static_cast<std::uint32_t>(expected);
    CHECK(brightness(image.pixel(100 - r + 3, 100)) > 20);
    CHECK(brightness(image.pixel(100 + r - 3, 100)) > 20);
    CHECK(is_color(image.pixel(100 - r - 3, 100), black));
    CHECK(is_color(image.pixel(100 + r + 3, 100), black));
    CHECK(is_color(image.pixel(0, 0), black));
    // Darker towards the edge of the disc than in the middle (the surface turns away).
    CHECK(brightness(image.pixel(100 + r - 3, 100)) < brightness(image.pixel(100, 100)));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("the picture is the right way up and the right way round", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, 200, 100);
    const double pixel = camera.metres_per_pixel(camera.distance, 100.0);
    builder.add_sphere(camera.focus + 60.0 * pixel * camera.right(), 8.0 * pixel, red, true);
    builder.add_sphere(camera.focus + 30.0 * pixel * camera.up(), 8.0 * pixel, blue, true);
    const Image image = draw(*renderer, frame);

    CHECK(image.pixel(160, 50)[0] > 150);         // red, to the right of the middle (100, 50)
    CHECK(image.pixel(100, 20)[2] > 150);         // blue, above it: row 0 is the top
    CHECK(is_color(image.pixel(40, 50), black));  // nothing on the left
    CHECK(is_color(image.pixel(100, 80), black)); // nothing below
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("a nearer body hides a farther one, whatever the order of drawing", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const Vec3 nearer = camera.focus - 2.0e5 * camera.forward();
    const Vec3 farther = camera.focus + 2.0e5 * camera.forward();

    for (const bool near_first : {true, false}) {
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, 101, 101);
        if (near_first) {
            builder.add_sphere(nearer, 3.0e4, red, true);
            builder.add_sphere(farther, 1.0e5, blue, true);
        } else {
            builder.add_sphere(farther, 1.0e5, blue, true);
            builder.add_sphere(nearer, 3.0e4, red, true);
        }
        const Image image = draw(*renderer, frame);
        CAPTURE(near_first);
        CHECK(image.pixel(50, 50)[0] > 150); // red in the middle
        CHECK(image.pixel(50, 50)[2] < 80);
        CHECK(image.pixel(50, 62)[2] > 100); // blue around it
        CHECK(image.pixel(50, 62)[0] < 80);
    }
    CHECK(renderer->error_count() == 0);
}

// Depth has to work across the range of scales in one picture: a moon 1000 km away in front
// of a planet 400 000 km away in front of a star 150 million km away.
TEST_CASE("depth is resolved from a thousand kilometres to an astronomical unit", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    OrbitCamera camera = simple_camera();
    camera.distance = 1.0e6;
    const Vec3 eye = camera.eye();
    const Vec3 forward = camera.forward();
    const double pixel_at = camera.metres_per_pixel(1.0, 101.0); // metres per pixel per metre of range

    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, 101, 101);
    // Each body twice as large on screen as the one in front of it; farthest drawn first and last.
    builder.add_sphere(eye + 1.5e11 * forward, 40.0 * pixel_at * 1.5e11, white, true);
    builder.add_sphere(eye + 1.0e6 * forward, 10.0 * pixel_at * 1.0e6, red, true);
    builder.add_sphere(eye + 4.0e8 * forward, 20.0 * pixel_at * 4.0e8, blue, true);
    const Image image = draw(*renderer, frame);

    CHECK(image.pixel(50, 50)[0] > 150); // the moon: red
    CHECK(image.pixel(50, 50)[2] < 80);
    CHECK(image.pixel(50, 35)[2] > 100); // the planet around it: blue
    CHECK(image.pixel(50, 35)[0] < 80);
    CHECK(brightness(image.pixel(50, 20)) > 300); // the star around that: white
    CHECK(is_color(image.pixel(2, 2), black));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("a body far from the origin is drawn exactly where it is", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    OrbitCamera camera = simple_camera();
    camera.focus = Vec3(1.4959787e11, -4.0e10, 3.0e9); // an astronomical unit from the origin
    camera.distance = 5.0e4;                           // looking at something 50 km away
    const double radius = 5.0e3;

    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, 201, 201);
    builder.add_sphere(camera.focus, radius, red, true);
    const Image image = draw(*renderer, frame);

    const double expected = outline_radius(camera, radius, camera.distance, 201.0);
    int across = 0;
    int first = -1;
    int last = -1;
    for (int x = 0; x < 201; ++x) {
        if (brightness(image.pixel(static_cast<std::uint32_t>(x), 100)) > 20) {
            ++across;
            first = first < 0 ? x : first;
            last = x;
        }
    }
    INFO("lit pixels from " << first << " to " << last << "; expected radius " << expected);
    CHECK(std::abs(across - 2.0 * expected) < 2.0);
    CHECK(std::abs(0.5 * (first + last) - 100.0) <= 1.0); // centred: no jitter from large coordinates
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("bodies are lit by the light, and stars glow by themselves", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const double radius = 2.0e5;

    const auto picture = [&](const Vec3& light, bool emissive) {
        SceneFrame frame;
        frame.background = black;
        SceneBuilder builder(frame, camera, 101, 101);
        builder.set_light(light);
        builder.add_sphere(camera.focus, radius, white, emissive);
        return draw(*renderer, frame);
    };

    SECTION("lit from the right, the right side is bright and the left dark") {
        const Image image = picture(camera.focus + 1.0e9 * camera.right(), false);
        const int right_side = brightness(image.pixel(75, 50));
        const int left_side = brightness(image.pixel(25, 50));
        INFO("right " << right_side << ", left " << left_side);
        CHECK(right_side > 400);
        CHECK(left_side < 250); // not black: a little ambient light keeps the night side visible
        CHECK(left_side > 20);
    }
    SECTION("lit from behind, the side we see is in the dark") {
        const Image image = picture(camera.focus + 1.0e9 * camera.forward(), false);
        CHECK(brightness(image.pixel(50, 50)) < 250);
    }
    SECTION("a star ignores the light") {
        const Image image = picture(camera.focus + 1.0e9 * camera.forward(), true);
        CHECK(is_color(image.pixel(50, 50), white));
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("lines have the width and colour asked for", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const double pixel = camera.metres_per_pixel(camera.distance, 101.0);

    // A line across the picture through the focus, and one going up from it.
    stf::Vec3Array across(2);
    across.set(0, camera.focus - 40.0 * pixel * camera.right());
    across.set(1, camera.focus + 40.0 * pixel * camera.right());

    for (const float width : {2.0F, 6.0F}) {
        SceneFrame frame;
        frame.background = black;
        frame.line_width = width;
        SceneBuilder builder(frame, camera, 101, 101);
        builder.add_polyline(across.view(), 2, Vec3::Zero(), Color{0.2F, 0.8F, 0.4F, 1.0F});
        const Image image = draw(*renderer, frame);
        CAPTURE(width);

        CHECK(is_color(image.pixel(50, 50), Color{0.2F, 0.8F, 0.4F, 1.0F}));
        // Thickness: the green channel summed down a column, in units of full coverage.
        double thickness = 0.0;
        for (std::uint32_t y = 0; y < 101; ++y) {
            thickness += image.pixel(50, y)[1] / (0.8 * 255.0);
        }
        INFO("measured thickness " << thickness << " px");
        CHECK(std::abs(thickness - static_cast<double>(width)) < 0.6);
        // Length: 80 pixels, from 10 to 90.
        CHECK(image.pixel(15, 50)[1] > 150);
        CHECK(image.pixel(85, 50)[1] > 150);
        CHECK(is_color(image.pixel(5, 50), black));
        CHECK(is_color(image.pixel(95, 50), black));
        CHECK(is_color(image.pixel(50, 30), black));
    }
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("a line is drawn in whatever direction it runs", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const double pixel = camera.metres_per_pixel(camera.distance, 101.0);

    // A closed square around the focus, as one strip of five points.
    stf::Vec3Array square(5);
    const double half = 30.0 * pixel;
    const std::array<std::array<double, 2>, 5> corners = {{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}};
    for (std::size_t i = 0; i < 5; ++i) {
        square.set(i, camera.focus + half * (corners[i][0] * camera.right() + corners[i][1] * camera.up()));
    }
    SceneFrame frame;
    frame.background = black;
    frame.line_width = 3.0F;
    SceneBuilder builder(frame, camera, 101, 101);
    builder.add_polyline(square.view(), 5, Vec3::Zero(), white);
    const Image image = draw(*renderer, frame);

    CHECK(brightness(image.pixel(50, 20)) > 600); // top
    CHECK(brightness(image.pixel(50, 80)) > 600); // bottom
    CHECK(brightness(image.pixel(20, 50)) > 600); // left
    CHECK(brightness(image.pixel(80, 50)) > 600); // right
    CHECK(is_color(image.pixel(50, 50), black));  // hollow
    CHECK(is_color(image.pixel(8, 8), black));
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("translucent lines blend with what is behind them and stay behind bodies", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const double pixel = camera.metres_per_pixel(camera.distance, 101.0);

    stf::Vec3Array line(2);
    line.set(0, camera.focus - 45.0 * pixel * camera.right());
    line.set(1, camera.focus + 45.0 * pixel * camera.right());

    SceneFrame frame;
    frame.background = black;
    frame.line_width = 5.0F;
    SceneBuilder builder(frame, camera, 101, 101);
    // The line passes through the middle of a small sphere: hidden inside it and behind its
    // front, visible on both sides.
    builder.add_sphere(camera.focus, 12.0 * pixel, red, true);
    builder.add_polyline(line.view(), 2, Vec3::Zero(), Color{1.0F, 1.0F, 1.0F, 0.5F});
    const Image image = draw(*renderer, frame);

    CHECK(image.pixel(50, 50)[0] > 150); // the sphere, not the line
    CHECK(image.pixel(50, 50)[1] < 80);
    // Half-opaque white over black: mid grey.
    INFO("blended pixel value " << int{image.pixel(25, 50)[0]});
    CHECK(std::abs(int{image.pixel(25, 50)[0]} - 128) <= 3);
    CHECK(std::abs(int{image.pixel(75, 50)[1]} - 128) <= 3);
    CHECK(image.pixel(25, 50)[3] == 255); // the picture stays opaque

    // A fading line: transparent at its old end, opaque at its new end.
    SceneBuilder fading(frame, camera, 101, 101);
    fading.add_polyline(line.view(), 2, Vec3::Zero(), white, 0.0F);
    const Image faded = draw(*renderer, frame);
    CHECK(faded.pixel(12, 50)[0] < 40);
    CHECK(faded.pixel(88, 50)[0] > 215);
    CHECK(faded.pixel(30, 50)[0] < faded.pixel(70, 50)[0]);
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("a line that runs behind the camera is cut off, not smeared across the picture", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const double pixel = camera.metres_per_pixel(camera.distance, 101.0);

    // From 20 pixels left of the focus to a point behind the camera, on the left as well.
    stf::Vec3Array line(3);
    const Vec3 start = camera.focus - 20.0 * pixel * camera.right();
    line.set(0, start);
    line.set(1, start - 3.0 * camera.distance * camera.forward()); // behind the eye
    line.set(2, start - 5.0 * camera.distance * camera.forward()); // a whole segment behind it

    SceneFrame frame;
    frame.background = black;
    frame.line_width = 3.0F;
    SceneBuilder builder(frame, camera, 101, 101);
    builder.add_polyline(line.view(), 3, Vec3::Zero(), white);
    const Image image = draw(*renderer, frame);

    // The line leaves the picture to the left along the middle row; the right half stays empty.
    CHECK(brightness(image.pixel(28, 50)) > 600);
    CHECK(brightness(image.pixel(5, 50)) > 600);
    int lit_on_the_right = 0;
    int lit = 0;
    for (std::uint32_t y = 0; y < 101; ++y) {
        for (std::uint32_t x = 0; x < 101; ++x) {
            const bool on = brightness(image.pixel(x, y)) > 60;
            lit += on ? 1 : 0;
            lit_on_the_right += (on && x > 35) ? 1 : 0;
        }
    }
    INFO(lit << " pixels lit");
    CHECK(lit_on_the_right == 0);
    CHECK(lit < 200); // about 30 pixels long and 3 wide
    CHECK(renderer->error_count() == 0);
}

TEST_CASE("many bodies and long lines are drawn without trouble", STF_RENDERER_TAG "[gpu]") {
    const std::unique_ptr<Renderer> renderer = make_renderer();
    const OrbitCamera camera = simple_camera();
    const double pixel = camera.metres_per_pixel(camera.distance, 128.0);

    SceneFrame frame;
    frame.background = black;
    SceneBuilder builder(frame, camera, 128, 128);
    // 400 spheres on a grid and a 20 000-point spiral: more than the first buffers hold.
    for (int i = 0; i < 400; ++i) {
        const double x = (i % 20 - 9.5) * 6.0 * pixel;
        const double y = (i / 20 - 9.5) * 6.0 * pixel;
        builder.add_sphere(camera.focus + x * camera.right() + y * camera.up(), 1.5 * pixel, red, true);
    }
    stf::Vec3Array spiral(20'000);
    for (std::size_t i = 0; i < spiral.size(); ++i) {
        const double t = static_cast<double>(i) / 20'000.0;
        const double r = 60.0 * pixel * t;
        spiral.set(i, camera.focus - 1.0e5 * camera.forward() +
                          r * (std::cos(60.0 * t) * camera.right() + std::sin(60.0 * t) * camera.up()));
    }
    builder.add_polyline(spiral.view(), spiral.size(), Vec3::Zero(), blue);
    const Image image = draw(*renderer, frame);

    int reddish = 0;
    int bluish = 0;
    for (std::uint32_t y = 0; y < 128; ++y) {
        for (std::uint32_t x = 0; x < 128; ++x) {
            reddish += image.pixel(x, y)[0] > 150 ? 1 : 0;
            bluish += image.pixel(x, y)[2] > 150 ? 1 : 0;
        }
    }
    INFO(reddish << " red pixels, " << bluish << " blue pixels");
    CHECK(reddish > 400); // every sphere covers a few pixels
    CHECK(bluish > 1000); // the spiral is in front
    // And again with less: buffers are reused, not required to shrink.
    const SceneBuilder empty(frame, camera, 128, 128);
    const Image cleared = draw(*renderer, frame);
    CHECK(is_color(cleared.pixel(64, 64), black));
    CHECK(renderer->error_count() == 0);
}
