// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Compiled shaders kept in files between runs (ShaderCache).
//
// Each key Dawn asks for has a file of its own, named by a hash of the key. The file holds the
// key itself, so that two keys with the same hash are told apart, and a checksum of what is
// kept, so that a file damaged on the disk is not handed to the GPU's driver as a shader. It is
// written under another name and then renamed, so that it is there whole or not at all, also
// when two copies of the program store the same shader at once.

module;

#include <GLFW/glfw3.h>
#include <dawn/native/DawnNative.h>
#include <imgui.h>
#include <imgui_impl_wgpu.h>
#include <webgpu/webgpu_cpp.h>
#include <webgpu/webgpu_glfw.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <span>
#include <system_error>
#include <vector>

module stf.gfx_dawn;

import :renderer;
import stf.gfx;

namespace stf::gfx {
namespace {

namespace fs = std::filesystem;

// What a file begins with: which format it is, and the sizes and checksum of what follows.
constexpr std::array<char, 8> file_format = {'S', 'T', 'F', 'D', 'A', 'W', 'N', '1'};
struct Header {
    std::array<char, 8> format = file_format;
    std::uint64_t key_bytes = 0;
    std::uint64_t value_bytes = 0;
    std::uint64_t checksum = 0; // of the value
};
static_assert(sizeof(Header) == 32);

// FNV-1a, 64 bits: to name a file after its key and to check what it holds. Neither needs to
// withstand anyone; a file can only be damaged, not forged, by somebody who could not as well
// replace the program.
std::uint64_t hash(std::span<const std::byte> bytes) {
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (const std::byte b : bytes) {
        h = (h ^ static_cast<std::uint64_t>(b)) * 0x100000001b3ULL;
    }
    return h;
}

constexpr std::string_view extension = kept_shader_extension;

// The files of a cache, with their sizes and when each was last used.
struct Kept {
    fs::path file;
    std::uintmax_t bytes = 0;
    fs::file_time_type used{};
};

} // namespace

ShaderCache::ShaderCache(fs::path directory, std::uintmax_t most_bytes) : directory_(std::move(directory)) {
    std::error_code error;
    fs::create_directories(directory_, error);
    usable_ = !error && fs::is_directory(directory_, error);
    if (!usable_) {
        return;
    }

    // Keep it within bounds: a new driver or another GPU makes new files and leaves the old
    // ones unused. Files half written by a program that stopped meanwhile go too.
    std::vector<Kept> kept;
    std::uintmax_t total = 0;
    const auto now = fs::file_time_type::clock::now();
    for (fs::directory_iterator it(directory_, error), end; !error && it != end; it.increment(error)) {
        const fs::path& file = it->path();
        std::error_code ignored;
        const fs::file_time_type used = it->last_write_time(ignored);
        if (file.extension() == fs::path(".partial")) {
            if (now - used > std::chrono::hours(1)) {
                fs::remove(file, ignored);
            }
            continue;
        }
        if (file.extension() != fs::path(extension) || !it->is_regular_file(ignored)) {
            continue;
        }
        const std::uintmax_t bytes = it->file_size(ignored);
        total += bytes;
        kept.push_back({.file = file, .bytes = bytes, .used = used});
    }
    if (total <= most_bytes) {
        return;
    }
    std::ranges::sort(kept, {}, &Kept::used);
    for (const Kept& file : kept) {
        if (total <= most_bytes / 2) {
            break;
        }
        std::error_code ignored;
        if (fs::remove(file.file, ignored)) {
            total -= file.bytes;
        }
    }
}

fs::path ShaderCache::file_for(std::span<const std::byte> key) const {
    return directory_ / std::format("{:016x}{}", hash(key), extension);
}

std::size_t ShaderCache::load(std::span<const std::byte> key, std::span<std::byte> value) const {
    if (!usable_) {
        return 0;
    }
    const fs::path file = file_for(key);
    std::ifstream in(file, std::ios::binary);
    Header header;
    if (!in.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.format != file_format ||
        header.key_bytes != key.size() || header.value_bytes == 0) {
        return 0;
    }
    std::vector<std::byte> kept_key(key.size());
    if (!in.read(reinterpret_cast<char*>(kept_key.data()), static_cast<std::streamsize>(kept_key.size())) ||
        !std::ranges::equal(kept_key, key)) {
        return 0;
    }
    if (value.empty()) {
        return static_cast<std::size_t>(header.value_bytes);
    }
    if (value.size() != header.value_bytes ||
        !in.read(reinterpret_cast<char*>(value.data()), static_cast<std::streamsize>(value.size())) ||
        hash(value) != header.checksum) {
        return 0;
    }
    in.close();
    // Used now: what is used is the last to go when the cache is kept within bounds.
    std::error_code ignored;
    fs::last_write_time(file, fs::file_time_type::clock::now(), ignored);
    return value.size();
}

void ShaderCache::store(std::span<const std::byte> key, std::span<const std::byte> value) const {
    if (!usable_ || value.empty()) {
        return;
    }
    // A name no other thread or program is writing to: this program's own mark, and a count.
    static const std::uint64_t mark = [] {
        std::random_device random;
        return (std::uint64_t{random()} << 32U) ^ random();
    }();
    static std::atomic<std::uint64_t> count = 0;

    const fs::path file = file_for(key);
    fs::path partial = file;
    partial += std::format(".{:016x}-{}.partial", mark, count.fetch_add(1));
    const Header header{.key_bytes = key.size(), .value_bytes = value.size(), .checksum = hash(value)};
    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(key.data()), static_cast<std::streamsize>(key.size()));
    out.write(reinterpret_cast<const char*>(value.data()), static_cast<std::streamsize>(value.size()));
    out.close();
    std::error_code error;
    if (out) {
        fs::rename(partial, file, error); // replaces what is there
    }
    if (!out || error) {
        fs::remove(partial, error); // another program has it open, or the disk is full: not kept this time
    }
}

} // namespace stf::gfx
