// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

module stf.view;

import stf.gfx;

namespace stf::view {

namespace {

constexpr std::string_view spaces = " \t\r";

std::string_view trimmed(std::string_view text) {
    const std::size_t first = text.find_first_not_of(spaces);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(spaces) - first + 1);
}

// A name of a library, a kernel set or a typeface: something, in one word.
bool is_name(std::string_view value) {
    return !value.empty() && value.find_first_of(" \t") == std::string_view::npos;
}

// Changes `preferences` as the line `key = value` says. False if it says nothing usable.
bool set(Preferences& preferences, std::string_view key, std::string_view value) {
    if (key == "renderer" && is_name(value)) {
        preferences.renderer = std::string(value);
        return true;
    }
    if (key == "gpu-api") {
        if (value == gfx::to_string(gfx::GpuApi::automatic)) {
            preferences.gpu_api = gfx::GpuApi::automatic;
            return true;
        }
        if (const auto api = gfx::parse_gpu_api(value)) {
            preferences.gpu_api = *api;
            return true;
        }
        return false;
    }
    if (key == "shader-arithmetic") {
        if (const auto math = gfx::parse_shader_math(value)) {
            preferences.shader_math = *math;
            return true;
        }
        return false;
    }
    if (key == "vsync" && (value == "on" || value == "off")) {
        preferences.vsync = value == "on";
        return true;
    }
    if (key == "kernels" && is_name(value)) {
        preferences.kernels = std::string(value);
        return true;
    }
    if (key == "typeface" && is_name(value)) {
        preferences.typeface = std::string(value);
        return true;
    }
    return false;
}

} // namespace

gfx::RendererOptions renderer_options(const Preferences& preferences, gfx::RendererOptions others) {
    others.api = preferences.gpu_api;
    others.shader_math = preferences.shader_math;
    others.vsync = preferences.vsync;
    return others;
}

std::string preferences_text(const Preferences& preferences, const Preferences& defaults) {
    std::string text = "# Spacetime Fabric: what the Preferences panel was set to. A line that is not here, or\n"
                       "# no file at all, means the program's own choice.\n";
    if (preferences.renderer != defaults.renderer) {
        text += std::format("renderer = {}\n", preferences.renderer);
    }
    if (preferences.gpu_api != defaults.gpu_api) {
        text += std::format("gpu-api = {}\n", gfx::to_string(preferences.gpu_api));
    }
    if (preferences.shader_math != defaults.shader_math) {
        text += std::format("shader-arithmetic = {}\n", gfx::to_string(preferences.shader_math));
    }
    if (preferences.vsync != defaults.vsync) {
        text += std::format("vsync = {}\n", preferences.vsync ? "on" : "off");
    }
    if (preferences.kernels != defaults.kernels) {
        text += std::format("kernels = {}\n", preferences.kernels);
    }
    if (preferences.typeface != defaults.typeface) {
        text += std::format("typeface = {}\n", preferences.typeface);
    }
    return text;
}

PreferencesRead parse_preferences(std::string_view text, const Preferences& defaults) {
    PreferencesRead read{.preferences = defaults, .ignored = {}};
    int number = 0;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = trimmed(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        ++number;
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            read.ignored.push_back(std::format("line {}: '{}' is not of the form key = value", number, line));
            continue;
        }
        const std::string_view key = trimmed(line.substr(0, equals));
        const std::string_view value = trimmed(line.substr(equals + 1));
        if (!set(read.preferences, key, value)) {
            read.ignored.push_back(
                std::format("line {}: '{} = {}' is not a preference this program knows", number, key, value));
        }
    }
    return read;
}

PreferencesRead read_preferences(const std::filesystem::path& file, const Preferences& defaults) {
    std::error_code error;
    if (!std::filesystem::exists(file, error)) {
        return {.preferences = defaults, .ignored = {}};
    }
    // Something that is there and is not a file (a directory opens, and reads as nothing).
    const bool is_file = std::filesystem::is_regular_file(file, error);
    std::ifstream in(file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!is_file || !in.is_open() || in.bad()) {
        return {.preferences = defaults, .ignored = {std::format("cannot read '{}'", file.string())}};
    }
    return parse_preferences(text, defaults);
}

std::expected<void, std::string> write_preferences(const Preferences& preferences, const Preferences& defaults,
                                                   const std::filesystem::path& file) {
    std::error_code error;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), error);
    }
    std::ofstream out;
    if (!error) {
        out.open(file, std::ios::binary | std::ios::trunc);
        out << preferences_text(preferences, defaults);
        out.close();
    }
    if (error || !out) {
        return std::unexpected(std::format("cannot write the preferences to '{}'", file.string()));
    }
    return {};
}

std::filesystem::path user_directory() {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    if (const char* roaming = std::getenv("APPDATA"); roaming != nullptr && *roaming != '\0') {
        return fs::path(roaming) / "Spacetime Fabric";
    }
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return fs::path(home) / "Library" / "Application Support" / "Spacetime Fabric";
    }
#else
    if (const char* config = std::getenv("XDG_CONFIG_HOME"); config != nullptr && *config != '\0') {
        return fs::path(config) / "spacetime-fabric";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return fs::path(home) / ".config" / "spacetime-fabric";
    }
#endif
    return {};
}

} // namespace stf::view
