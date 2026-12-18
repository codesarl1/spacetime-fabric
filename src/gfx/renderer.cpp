// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

module stf.gfx;

namespace stf::gfx {

namespace {

constexpr std::array apis = {GpuApi::metal,  GpuApi::d3d12,  GpuApi::d3d11,
                             GpuApi::vulkan, GpuApi::opengl, GpuApi::opengles};
constexpr std::array arithmetic = {ShaderMath::exact, ShaderMath::exact_geometry, ShaderMath::fast};

} // namespace

std::string_view to_string(GpuApi api) noexcept {
    switch (api) {
    case GpuApi::automatic:
        return "auto";
    case GpuApi::metal:
        return "metal";
    case GpuApi::d3d12:
        return "d3d12";
    case GpuApi::d3d11:
        return "d3d11";
    case GpuApi::vulkan:
        return "vulkan";
    case GpuApi::opengl:
        return "opengl";
    case GpuApi::opengles:
        return "opengles";
    }
    return "unknown";
}

std::optional<GpuApi> parse_gpu_api(std::string_view name) noexcept {
    for (const GpuApi api : apis) {
        if (to_string(api) == name) {
            return api;
        }
    }
    return std::nullopt;
}

std::span<const GpuApi> all_gpu_apis() noexcept {
    return apis;
}

std::string_view to_string(ShaderMath math) noexcept {
    switch (math) {
    case ShaderMath::exact:
        return "exact";
    case ShaderMath::exact_geometry:
        return "geometry";
    case ShaderMath::fast:
        return "fast";
    }
    return "unknown";
}

std::optional<ShaderMath> parse_shader_math(std::string_view name) noexcept {
    for (const ShaderMath math : arithmetic) {
        if (to_string(math) == name) {
            return math;
        }
    }
    return std::nullopt;
}

std::span<const ShaderMath> all_shader_math() noexcept {
    return arithmetic;
}

std::string AdapterInfo::description() const {
    return std::format("{:<9} {:<15} {}", to_string(api), kind, device);
}

namespace {

// Calls `each` for every file of compiled shaders in `folder`, finished or still being
// written, and for nothing else.
template <typename Each>
void for_each_kept_shader(const std::filesystem::path& folder, Each each) {
    namespace fs = std::filesystem;
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const fs::path& file = it->path();
        const fs::path extension = file.extension();
        const bool kept = extension == fs::path(kept_shader_extension);
        const bool partial =
            extension == fs::path(".partial") &&
            file.native().find(fs::path(kept_shader_extension).native()) != fs::path::string_type::npos;
        std::error_code ignored;
        if ((kept || partial) && it->is_regular_file(ignored)) {
            each(file, it->file_size(ignored));
        }
    }
}

} // namespace

std::string KeptShaders::description() const {
    if (files == 0) {
        return "none";
    }
    const double kb = static_cast<double>(bytes) / 1024.0;
    const std::string size = bytes < 1024  ? std::format("{} bytes", bytes)
                             : kb < 1024.0 ? std::format("{:.0f} KB", kb)
                                           : std::format("{:.1f} MB", kb / 1024.0);
    return std::format("{} compiled shader{}, {}", files, files == 1 ? "" : "s", size);
}

KeptShaders kept_shaders(const std::filesystem::path& folder) {
    KeptShaders kept;
    for_each_kept_shader(folder, [&](const std::filesystem::path&, std::uintmax_t bytes) {
        ++kept.files;
        kept.bytes += bytes;
    });
    return kept;
}

KeptShaders forget_shaders(const std::filesystem::path& folder) {
    KeptShaders forgotten;
    for_each_kept_shader(folder, [&](const std::filesystem::path& file, std::uintmax_t bytes) {
        std::error_code error; // in use by a renderer this moment: it stays
        if (std::filesystem::remove(file, error)) {
            ++forgotten.files;
            forgotten.bytes += bytes;
        }
    });
    return forgotten;
}

} // namespace stf::gfx
