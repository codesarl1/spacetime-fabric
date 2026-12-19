// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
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
// A whole number from `least` to `most`, written as nothing else.
std::optional<int> whole_number(std::string_view value, int least, int most) {
    int number = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (error != std::errc{} || end != value.data() + value.size() || number < least || number > most) {
        return std::nullopt;
    }
    return number;
}

bool set(MouseControls& controls, std::string_view key, std::string_view value) {
    const std::array<std::pair<std::string_view, Drag*>, 4> drags{{{"drag-left", &controls.left},
                                                                   {"drag-right", &controls.right},
                                                                   {"drag-middle", &controls.middle},
                                                                   {"drag-shift", &controls.shift}}};
    for (const auto& [name, drag] : drags) {
        if (key == name) {
            const std::optional<Drag> parsed = parse_drag(value);
            if (parsed) {
                *drag = *parsed;
            }
            return parsed.has_value();
        }
    }
    if (key == "invert-zoom" && (value == "on" || value == "off")) {
        controls.invert_zoom = value == "on";
        return true;
    }
    if (key == "zoom-step") {
        const std::optional<int> step = whole_number(value, least_zoom_step, most_zoom_step);
        if (step) {
            controls.zoom_step = *step;
        }
        return step.has_value();
    }
    return false;
}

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
    if (key == "frame-limit") {
        if (value == "off") {
            preferences.frame_limit = 0;
            return true;
        }
        const std::optional<int> limit = whole_number(value, 1, most_frames_a_second);
        if (limit) {
            preferences.frame_limit = *limit;
        }
        return limit.has_value();
    }
    if (key == "kernels" && is_name(value)) {
        preferences.kernels = std::string(value);
        return true;
    }
    if (key == "typeface" && is_name(value)) {
        preferences.typeface = std::string(value);
        return true;
    }
    return set(preferences.controls, key, value);
}

} // namespace

std::string_view to_string(Drag drag) noexcept {
    switch (drag) {
    case Drag::turn:
        return "turn";
    case Drag::move:
        return "move";
    case Drag::zoom:
        return "zoom";
    case Drag::nothing:
        return "nothing";
    }
    return "nothing";
}

std::optional<Drag> parse_drag(std::string_view name) noexcept {
    for (const Drag drag : all_drags) {
        if (to_string(drag) == name) {
            return drag;
        }
    }
    return std::nullopt;
}

Drag MouseControls::drag(int button, bool shift_held) const noexcept {
    if (shift_held && shift != Drag::nothing) {
        return shift;
    }
    return button == 1 ? right : button == 2 ? middle : left;
}

double MouseControls::zoom_factor(double notches) const noexcept {
    // (100 - 15) / 100 is the double nearest 0.85, as 1 - 0.01 * 15 need not be.
    const double closer = static_cast<double>(100 - std::clamp(zoom_step, least_zoom_step, most_zoom_step)) / 100.0;
    return std::pow(closer, invert_zoom ? -notches : notches);
}

std::string MouseControls::description() const {
    // The buttons that do each thing, as one phrase: "Left-drag to turn", "Right- or
    // middle-drag to move", "Drag with any button to move".
    std::string buttons;
    for (const Drag action : {Drag::turn, Drag::move, Drag::zoom}) {
        std::vector<std::string_view> names;
        for (const auto& [name, drag] :
             {std::pair{std::string_view("left"), left}, std::pair{std::string_view("right"), right},
              std::pair{std::string_view("middle"), middle}}) {
            if (drag == action) {
                names.push_back(name);
            }
        }
        if (names.empty()) {
            continue;
        }
        std::string phrase;
        if (names.size() == 3) {
            phrase = "drag with any button";
        } else {
            phrase = std::string(names[0]) + (names.size() == 2 ? std::format("- or {}", names[1]) : std::string()) +
                     "-drag";
        }
        buttons += std::format("{}{} to {}", buttons.empty() ? "" : "; ", phrase, to_string(action));
    }
    if (!buttons.empty()) {
        buttons[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(buttons[0])));
        buttons += ".\n";
    }
    const std::string with_shift =
        shift == Drag::nothing ? std::string() : std::format("Shift-drag to {}. ", to_string(shift));
    return std::format("{}{}Scroll to zoom{}. Double-click a body to follow it.", buttons, with_shift,
                       invert_zoom ? " (away to come closer)" : "");
}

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
    if (preferences.frame_limit != defaults.frame_limit) {
        text += preferences.frame_limit > 0 ? std::format("frame-limit = {}\n", preferences.frame_limit)
                                            : std::string("frame-limit = off\n");
    }
    if (preferences.kernels != defaults.kernels) {
        text += std::format("kernels = {}\n", preferences.kernels);
    }
    if (preferences.typeface != defaults.typeface) {
        text += std::format("typeface = {}\n", preferences.typeface);
    }
    const MouseControls& controls = preferences.controls;
    const MouseControls& usual = defaults.controls;
    for (const auto& [key, drag, default_drag] :
         {std::tuple{"drag-left", controls.left, usual.left}, std::tuple{"drag-right", controls.right, usual.right},
          std::tuple{"drag-middle", controls.middle, usual.middle},
          std::tuple{"drag-shift", controls.shift, usual.shift}}) {
        if (drag != default_drag) {
            text += std::format("{} = {}\n", key, to_string(drag));
        }
    }
    if (controls.invert_zoom != usual.invert_zoom) {
        text += std::format("invert-zoom = {}\n", controls.invert_zoom ? "on" : "off");
    }
    if (controls.zoom_step != usual.zoom_step) {
        text += std::format("zoom-step = {}\n", controls.zoom_step);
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
    // Something that is there and is not a file (a directory, or a pipe or a device that
    // could keep the program waiting or fill its memory) is not read, nor a file larger than
    // any file of preferences.
    constexpr std::uintmax_t largest = 1U << 20U;
    const bool is_file = std::filesystem::is_regular_file(file, error);
    if (!is_file || std::filesystem::file_size(file, error) > largest || error) {
        return {.preferences = defaults, .ignored = {std::format("cannot read '{}'", file.string())}};
    }
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!in.is_open() || in.bad()) {
        return {.preferences = defaults, .ignored = {std::format("cannot read '{}'", file.string())}};
    }
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.erase(0, 3); // a byte-order mark, which some editors put at the start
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

std::filesystem::path cache_directory() {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    if (const char* local = std::getenv("LOCALAPPDATA"); local != nullptr && *local != '\0') {
        return fs::path(local) / "Spacetime Fabric";
    }
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return fs::path(home) / "Library" / "Caches" / "Spacetime Fabric";
    }
#else
    if (const char* cache = std::getenv("XDG_CACHE_HOME"); cache != nullptr && *cache != '\0') {
        return fs::path(cache) / "spacetime-fabric";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return fs::path(home) / ".cache" / "spacetime-fabric";
    }
#endif
    return {};
}

} // namespace stf::view
