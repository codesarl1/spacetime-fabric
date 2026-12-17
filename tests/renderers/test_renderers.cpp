// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The rendering libraries of the build, by name. Nothing here touches a GPU.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <string_view>

import stf.gfx;
import stf.renderers;

TEST_CASE("the build's rendering libraries are known by name, in the order they were asked for", "[renderers]") {
    // STF_TEST_RENDERERS is the build's STF_RENDERERS, separated by commas.
    const std::string_view asked_for = STF_TEST_RENDERERS;
    const auto names = stf::gfx::renderer_names();
    REQUIRE_FALSE(names.empty());

    std::string joined;
    for (const std::string_view name : names) {
        joined += joined.empty() ? "" : ",";
        joined += name;
    }
    CHECK(joined == asked_for);

    const std::set<std::string_view> distinct(names.begin(), names.end());
    CHECK(distinct.size() == names.size());
    for (const std::string_view name : names) {
        CHECK(stf::gfx::has_renderer(name));
        CHECK((name == "dawn" || name == "bgfx"));
    }
}

TEST_CASE("a rendering library that is not in the build is not there to be used", "[renderers]") {
    for (const std::string_view name : {"abacus", "", "Dawn", "dawn ", "none"}) {
        CAPTURE(name);
        CHECK_FALSE(stf::gfx::has_renderer(name));
        CHECK(stf::gfx::list_adapters(name).empty());

        const auto renderer = stf::gfx::create_renderer(name, nullptr);
        REQUIRE_FALSE(renderer.has_value());
        // The message says what was asked for and what there is.
        CHECK(renderer.error().contains(std::string("'") + std::string(name) + "'"));
        for (const std::string_view known : stf::gfx::renderer_names()) {
            CHECK(renderer.error().contains(known));
        }
    }
    // Whichever of the two the build leaves out.
    for (const std::string_view name : {"dawn", "bgfx"}) {
        const auto names = stf::gfx::renderer_names();
        const bool built = std::ranges::find(names, name) != names.end();
        CHECK(stf::gfx::has_renderer(name) == built);
        if (!built) {
            CHECK_FALSE(stf::gfx::create_renderer(name, nullptr).has_value());
        }
    }
}
