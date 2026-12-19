// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

import stf.icon;

namespace {

struct Pixel {
    int r = 0;
    int g = 0;
    int b = 0;
    int a = 0;
};

Pixel pixel(const stf::icon::Image& image, int x, int y) {
    const auto at =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.size) + static_cast<std::size_t>(x)) * 4;
    return {image.rgba[at], image.rgba[at + 1], image.rgba[at + 2], image.rgba[at + 3]};
}

std::size_t read16(std::span<const std::uint8_t> bytes, std::size_t at) {
    return static_cast<std::size_t>(bytes[at]) | (static_cast<std::size_t>(bytes[at + 1]) << 8U);
}

std::size_t read32(std::span<const std::uint8_t> bytes, std::size_t at) {
    return read16(bytes, at) | (read16(bytes, at + 2) << 16U);
}

bool is_png(std::span<const std::uint8_t> bytes) {
    constexpr std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    return bytes.size() > signature.size() && std::equal(signature.begin(), signature.end(), bytes.begin());
}

} // namespace

TEST_CASE("the icon is clear around its rounded square and opaque inside it") {
    const stf::icon::Image icon = stf::icon::draw(128);
    REQUIRE(icon.size == 128);
    REQUIRE(icon.rgba.size() == std::size_t{128 * 128 * 4});
    CHECK(pixel(icon, 0, 0).a == 0);     // outside the rounded corner
    CHECK(pixel(icon, 64, 64).a == 255); // the body
    CHECK(pixel(icon, 10, 64).a == 255); // the square, near its edge

    // On macOS it keeps to Apple's grid: a tenth of the width is left clear on each side.
    const stf::icon::Image for_macos = stf::icon::draw(256, stf::icon::Fit::macos);
    CHECK(pixel(for_macos, 20, 128).a == 0);
    CHECK(pixel(for_macos, 30, 128).a == 255);
}

TEST_CASE("the body at the icon's centre is warm, at every size") {
    for (const int size : {16, 24, 32, 48, 64, 256}) {
        const stf::icon::Image icon = stf::icon::draw(size);
        const Pixel centre = pixel(icon, size / 2, size / 2);
        INFO("size " << size);
        CHECK(centre.a == 255);
        CHECK(centre.r > 200);
        CHECK(centre.r > centre.b + 50);
    }
}

TEST_CASE("the icon is drawn the same every time") {
    CHECK(stf::icon::draw(64).rgba == stf::icon::draw(64).rgba);
}

TEST_CASE("the icon is drawn from 16 to 4096 pixels square") {
    CHECK_THROWS_AS(stf::icon::draw(15), std::invalid_argument);
    CHECK_THROWS_AS(stf::icon::draw(4097), std::invalid_argument);
}

TEST_CASE("a PNG of the icon says its size") {
    const std::vector<std::uint8_t> file = stf::icon::png(stf::icon::draw(24));
    REQUIRE(is_png(file));
    // The first chunk, IHDR, has the width and the height, big-endian.
    CHECK(file[16] == 0);
    CHECK(file[19] == 24);
    CHECK(file[23] == 24);
}

TEST_CASE("an .ico holds each picture as a PNG where its entry says") {
    const std::array<stf::icon::Image, 2> pictures{stf::icon::draw(16), stf::icon::draw(256)};
    const std::vector<std::uint8_t> file = stf::icon::ico(pictures);
    REQUIRE(file.size() > 6 + 2 * 16);
    CHECK(read16(file, 0) == 0); // reserved
    CHECK(read16(file, 2) == 1); // an icon
    CHECK(read16(file, 4) == 2); // two pictures
    CHECK(file[6] == 16);        // the first 16 pixels wide
    CHECK(file[6 + 16] == 0);    // the second 256 (written 0)
    for (std::size_t entry = 0; entry < 2; ++entry) {
        const std::size_t size = read32(file, 6 + 16 * entry + 8);
        const std::size_t offset = read32(file, 6 + 16 * entry + 12);
        REQUIRE(offset + size <= file.size());
        CHECK(is_png(std::span(file).subspan(offset, size)));
    }
    CHECK(read32(file, 6 + 16 + 12) + read32(file, 6 + 16 + 8) == file.size());

    const std::array<stf::icon::Image, 1> too_large{stf::icon::draw(512)};
    CHECK_THROWS_AS(stf::icon::ico(too_large), std::invalid_argument);
}

TEST_CASE("the drawing in the documentation is the icon's") {
    // docs/icon.svg is written by the program that draws the icon. When the icon changes, write
    // it again: build stf_write_icons and copy its spacetime-fabric.svg over docs/icon.svg.
    std::ifstream file(STF_ICON_DRAWING, std::ios::binary);
    REQUIRE(file);
    std::ostringstream text;
    text << file.rdbuf();
    CHECK(text.str() == stf::icon::svg());
}
