// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The credits, the references and the licences compiled into the engine: who made it, what
// it is built on, and the licence of every open-source component the build contains.
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

import stf.core;

namespace {

bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

} // namespace

TEST_CASE("the credits say who made the program, how, and what it is built on", "[core][credits]") {
    const std::string_view credits = stf::credits();
    CHECK(contains(credits, "Jaydeep Saravaiya"));
    CHECK(contains(credits, "Claude, an AI model made by Anthropic"));
    CHECK(contains(credits, "not an astrophysicist"));
    for (const std::string_view name : {"Eigen",         "Highway",
                                        "xsimd",         "JSON for Modern C++",
                                        "Dawn",          "Tint",
                                        "Abseil",        "bgfx",
                                        "bimg",          "ASTC Encoder",
                                        "GLFW",          "Dear ImGui",
                                        "ImPlot",        "stb_image_write",
                                        "IBM Plex Sans", "B612",
                                        "Catch2",        "LLVM",
                                        "CMake",         "NASA/JPL Horizons"}) {
        CAPTURE(name);
        CHECK(contains(credits, name));
    }
}

TEST_CASE("the scientific references are compiled in", "[core][credits]") {
    const std::string_view references = stf::references();
    CHECK(references.starts_with("# References"));
    CHECK(contains(references, "Park, R. S."));
    CHECK(contains(references, "DE440"));
}

TEST_CASE("the program's own licence is the Mozilla Public License 2.0", "[core][credits]") {
    CHECK(stf::licence().starts_with("Mozilla Public License Version 2.0"));
}

TEST_CASE("the notices hold the licence of every open-source component in the build, and no other", "[core][credits]") {
    const std::string_view notices = stf::third_party_notices();
    REQUIRE(notices.starts_with("THIRD-PARTY SOFTWARE NOTICES"));
    // Each entry starts with its name and version on a line of its own, and its licence text
    // follows: Eigen's is the MPL 2.0 in full.
    CHECK(contains(notices, "\nEigen 5.0.1\n"));
    CHECK(contains(notices, "Mozilla Public License Version 2.0"));
    CHECK(contains(notices, "\nHighway 1.4.0\n") == (STF_TEST_HIGHWAY != 0));
    CHECK(contains(notices, "\nxsimd 14.3.0\n") == (STF_TEST_XSIMD != 0));
    CHECK(contains(notices, "\nJSON for Modern C++ (nlohmann/json) 3.12.0\n") == (STF_TEST_AUTOMATION != 0));
    CHECK(contains(notices, "\nDear ImGui ") == (STF_TEST_RENDERER != 0));
    CHECK(contains(notices, "\nGLFW 3.5.1\n") == (STF_TEST_RENDERER != 0));
    CHECK(contains(notices, "\nDawn (with Tint) ") == (STF_TEST_DAWN != 0));
    CHECK(contains(notices, "\nAbseil ") == (STF_TEST_DAWN != 0));
    CHECK(contains(notices, "\nbgfx v") == (STF_TEST_BGFX != 0));
    CHECK(contains(notices, "\nASTC Encoder ") == (STF_TEST_BGFX != 0));
    // Catch2 is in the tests only, never in a program.
    CHECK_FALSE(contains(notices, "Catch2"));
}

TEST_CASE("what --credits prints: the credits, the references and the licences, in that order", "[core][credits]") {
    const std::string document = stf::credits_document();
    const auto credits = document.find(stf::credits());
    const auto references = document.find(stf::references());
    const auto notices = document.find(stf::third_party_notices());
    const auto licence = document.find(stf::licence());
    REQUIRE(credits == 0);
    REQUIRE(references != std::string::npos);
    REQUIRE(notices != std::string::npos);
    REQUIRE(licence != std::string::npos);
    CHECK(credits < references);
    CHECK(references < notices);
    CHECK(notices < licence);
}
