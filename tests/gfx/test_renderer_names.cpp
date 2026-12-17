// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <string>

import stf.gfx;

using stf::gfx::GpuApi;

TEST_CASE("GPU API names round-trip", "[gfx][renderer]") {
    CHECK(stf::gfx::all_gpu_apis().size() == 6);
    for (const GpuApi api : stf::gfx::all_gpu_apis()) {
        CHECK(api != GpuApi::automatic);
        CHECK(stf::gfx::parse_gpu_api(stf::gfx::to_string(api)) == api);
    }
    CHECK(stf::gfx::to_string(GpuApi::metal) == "metal");
    CHECK(stf::gfx::to_string(GpuApi::d3d12) == "d3d12");
    CHECK(stf::gfx::to_string(GpuApi::automatic) == "auto");
    CHECK_FALSE(stf::gfx::parse_gpu_api("auto"));  // not something to ask for by name
    CHECK_FALSE(stf::gfx::parse_gpu_api("Metal")); // names are lower case
    CHECK_FALSE(stf::gfx::parse_gpu_api(""));
}

TEST_CASE("the settings for the shaders' arithmetic have names, and say which shaders compute as written",
          "[gfx][renderer]") {
    using stf::gfx::ShaderMath;
    REQUIRE(stf::gfx::all_shader_math().size() == 3);
    CHECK(stf::gfx::all_shader_math()[0] == ShaderMath::exact); // from the most exact to the fastest
    CHECK(stf::gfx::all_shader_math()[2] == ShaderMath::fast);
    for (const ShaderMath math : stf::gfx::all_shader_math()) {
        CHECK(stf::gfx::parse_shader_math(stf::gfx::to_string(math)) == math);
    }
    CHECK(stf::gfx::to_string(ShaderMath::exact) == "exact");
    CHECK(stf::gfx::to_string(ShaderMath::exact_geometry) == "geometry");
    CHECK(stf::gfx::to_string(ShaderMath::fast) == "fast");
    CHECK_FALSE(stf::gfx::parse_shader_math("Exact"));
    CHECK_FALSE(stf::gfx::parse_shader_math(""));
    CHECK(stf::gfx::RendererOptions{}.shader_math == ShaderMath::exact); // unless asked otherwise

    // What places things, and what colours them.
    CHECK(stf::gfx::as_written(ShaderMath::exact, true));
    CHECK(stf::gfx::as_written(ShaderMath::exact, false));
    CHECK(stf::gfx::as_written(ShaderMath::exact_geometry, true));
    CHECK_FALSE(stf::gfx::as_written(ShaderMath::exact_geometry, false));
    CHECK_FALSE(stf::gfx::as_written(ShaderMath::fast, true));
    CHECK_FALSE(stf::gfx::as_written(ShaderMath::fast, false));
}

TEST_CASE("an adapter describes itself in one line", "[gfx][renderer]") {
    const stf::gfx::AdapterInfo adapter{
        .api = GpuApi::vulkan, .kind = "discrete GPU", .device = "Some GPU 9000", .software = false};
    CHECK(adapter.description() == "vulkan    discrete GPU    Some GPU 9000");
}

TEST_CASE("an image addresses its pixels by column and row", "[gfx][renderer]") {
    stf::gfx::Image image{.width = 3, .height = 2, .rgba = {}};
    image.rgba.resize(3 * 2 * 4);
    for (std::size_t i = 0; i < image.rgba.size(); ++i) {
        image.rgba[i] = static_cast<std::uint8_t>(i);
    }
    CHECK(image.pixel(0, 0)[0] == 0);
    CHECK(image.pixel(2, 0)[1] == 9);  // third pixel of the first row, green
    CHECK(image.pixel(1, 1)[3] == 19); // second pixel of the second row, alpha
}
