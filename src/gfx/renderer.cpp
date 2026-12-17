// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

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

} // namespace stf::gfx
