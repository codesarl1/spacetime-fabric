// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <string>
#include <system_error>

import stf.gfx;

namespace {

namespace fs = std::filesystem;

void write(const fs::path& file, std::size_t bytes) {
    std::ofstream out(file, std::ios::binary);
    out << std::string(bytes, 'x');
}

} // namespace

TEST_CASE("the compiled shaders kept in a folder are counted and deleted, and nothing else in it", "[gfx][renderer]") {
    const fs::path folder = fs::temp_directory_path() / std::format("stf-kept-shaders-{:08x}", std::random_device{}());
    fs::create_directories(folder);
    write(folder / "0123456789abcdef.shader", 1000);
    write(folder / "fedcba9876543210.shader", 2048);
    write(folder / "fedcba9876543210.shader.00ff-3.partial", 24); // still being written
    write(folder / "notes.txt", 10);                              // the user's, not the cache's
    write(folder / "other.partial", 10);                          // nor this
    fs::create_directories(folder / "kept.shader");               // a folder, whatever its name

    const stf::gfx::KeptShaders kept = stf::gfx::kept_shaders(folder);
    CHECK(kept.files == 3);
    CHECK(kept.bytes == 3072);
    CHECK(kept.description() == "3 compiled shaders, 3 KB");

    const stf::gfx::KeptShaders forgotten = stf::gfx::forget_shaders(folder);
    CHECK(forgotten.files == 3);
    CHECK(forgotten.bytes == 3072);
    CHECK(stf::gfx::kept_shaders(folder).files == 0);
    CHECK(stf::gfx::kept_shaders(folder).description() == "none");
    CHECK(fs::exists(folder / "notes.txt"));
    CHECK(fs::exists(folder / "other.partial"));
    CHECK(fs::is_directory(folder / "kept.shader"));

    // A folder that is not there holds none, and deleting them from it does nothing.
    CHECK(stf::gfx::kept_shaders(folder / "absent").files == 0);
    CHECK(stf::gfx::forget_shaders(folder / "absent").files == 0);

    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

TEST_CASE("what is kept is said in the unit that suits its size", "[gfx][renderer]") {
    CHECK(stf::gfx::KeptShaders{.files = 1, .bytes = 512}.description() == "1 compiled shader, 512 bytes");
    CHECK(stf::gfx::KeptShaders{.files = 23, .bytes = 446'464}.description() == "23 compiled shaders, 436 KB");
    CHECK(stf::gfx::KeptShaders{.files = 300, .bytes = 5'452'595}.description() == "300 compiled shaders, 5.2 MB");
}
