// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What is particular to the bgfx renderer.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

import stf.gfx;
import stf.gfx_bgfx;

using stf::gfx::Renderer;

TEST_CASE("bgfx draws for one renderer at a time, and for the next once that one is gone", "[gfx_bgfx][gpu]") {
    auto first = stf::gfx::create_bgfx_renderer(nullptr);
    INFO((first ? std::string() : first.error()));
    REQUIRE(first.has_value());

    // bgfx keeps one state for the whole process: a second renderer is refused, with the reason.
    const auto second = stf::gfx::create_bgfx_renderer(nullptr);
    REQUIRE_FALSE(second.has_value());
    CHECK(second.error().contains("one at a time"));

    // The refusal leaves the first as it was.
    stf::gfx::SceneFrame frame;
    frame.width = 32;
    frame.height = 24;
    frame.background = {0.0F, 1.0F, 0.0F, 1.0F};
    (*first)->render_scene(frame);
    const auto image = (*first)->read_scene();
    REQUIRE(image.has_value());
    CHECK(image->pixel(16, 12)[1] == 255);
    CHECK((*first)->error_count() == 0);

    first->reset();
    auto third = stf::gfx::create_bgfx_renderer(nullptr);
    INFO((third ? std::string() : third.error()));
    REQUIRE(third.has_value());
    CHECK((*third)->name() == "bgfx");
    CHECK((*third)->error_count() == 0);
}

TEST_CASE("bgfx's adapters can be listed while a renderer is drawing", "[gfx_bgfx][gpu]") {
    // bgfx finds out what it can draw with by starting, which it cannot do a second time;
    // the list is made before the first renderer starts and kept.
    const auto renderer = stf::gfx::create_bgfx_renderer(nullptr);
    REQUIRE(renderer.has_value());
    const auto during = stf::gfx::list_bgfx_adapters();
    REQUIRE_FALSE(during.empty());
    CHECK(during.front().api == (*renderer)->adapter().api);
    CHECK(during.front().device == (*renderer)->adapter().device);

    // One entry for each API: bgfx does not tell the GPUs of a machine apart.
    for (std::size_t i = 0; i < during.size(); ++i) {
        for (std::size_t j = i + 1; j < during.size(); ++j) {
            CHECK((during[i].api != during[j].api || during[i].software != during[j].software));
        }
    }
    // What it knows of a GPU is who made it and a number.
    CHECK(during.front().device.contains("vendor 0x"));
    CHECK(during.front().device.contains("device 0x"));
}
