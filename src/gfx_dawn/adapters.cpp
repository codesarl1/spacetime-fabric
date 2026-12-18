// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Adapters: which there are, what each is called, and the renderer made on the best one.

module;

#include <GLFW/glfw3.h>
#include <dawn/native/DawnNative.h>
#include <imgui.h>
#include <imgui_impl_wgpu.h>
#include <webgpu/webgpu_cpp.h>
#include <webgpu/webgpu_glfw.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

#include "dawn_shaders.hpp"

module stf.gfx_dawn;

import :renderer;
import stf.gfx;

namespace stf::gfx {

GpuApi to_api(wgpu::BackendType type) {
    switch (type) {
    case wgpu::BackendType::Metal:
        return GpuApi::metal;
    case wgpu::BackendType::D3D12:
        return GpuApi::d3d12;
    case wgpu::BackendType::D3D11:
        return GpuApi::d3d11;
    case wgpu::BackendType::Vulkan:
        return GpuApi::vulkan;
    case wgpu::BackendType::OpenGL:
        return GpuApi::opengl;
    case wgpu::BackendType::OpenGLES:
        return GpuApi::opengles;
    case wgpu::BackendType::Null:
    case wgpu::BackendType::WebGPU:
    case wgpu::BackendType::Undefined:
        break;
    }
    return GpuApi::automatic;
}

wgpu::BackendType to_backend(GpuApi api) {
    switch (api) {
    case GpuApi::metal:
        return wgpu::BackendType::Metal;
    case GpuApi::d3d12:
        return wgpu::BackendType::D3D12;
    case GpuApi::d3d11:
        return wgpu::BackendType::D3D11;
    case GpuApi::vulkan:
        return wgpu::BackendType::Vulkan;
    case GpuApi::opengl:
        return wgpu::BackendType::OpenGL;
    case GpuApi::opengles:
        return wgpu::BackendType::OpenGLES;
    case GpuApi::automatic:
        break;
    }
    return wgpu::BackendType::Undefined; // Dawn's word for "the best there is"
}

std::string_view kind_name(wgpu::AdapterType type) {
    switch (type) {
    case wgpu::AdapterType::DiscreteGPU:
        return "discrete GPU";
    case wgpu::AdapterType::IntegratedGPU:
        return "integrated GPU";
    case wgpu::AdapterType::CPU:
        return "CPU (software)";
    case wgpu::AdapterType::Unknown:
        break;
    }
    return "unknown";
}

AdapterInfo describe(const wgpu::Adapter& adapter) {
    wgpu::AdapterInfo info;
    adapter.GetInfo(&info);
    return {.api = to_api(info.backendType),
            .kind = std::string(kind_name(info.adapterType)),
            .device = std::string(std::string_view(info.device)),
            .software = info.adapterType == wgpu::AdapterType::CPU};
}

// A Dawn instance on which waiting for a GPU operation with a timeout is allowed.
wgpu::InstanceDescriptor instance_descriptor() {
    static constexpr wgpu::InstanceFeatureName features[] = {wgpu::InstanceFeatureName::TimedWaitAny};
    wgpu::InstanceDescriptor descriptor;
    descriptor.requiredFeatureCount = std::size(features);
    descriptor.requiredFeatures = features;
    return descriptor;
}

#if defined(_WIN32)
// Whether DXC is beside the program, where Dawn looks for it (and the build puts it: see
// cmake/RendererDependencies.cmake).
bool dxc_beside_program() {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        return false;
    }
    path.resize(length);
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    std::error_code error;
    return std::filesystem::is_regular_file(folder / "dxcompiler.dll", error);
}
#endif

// All adapters (GPU x API combinations) the compiled-in APIs can find, best first.
std::vector<wgpu::Adapter> find_adapters(const dawn::native::Instance& instance, const RendererOptions& options) {
    wgpu::RequestAdapterOptions request;
    request.backendType = to_backend(options.api);
    request.forceFallbackAdapter = options.software;
    request.powerPreference = wgpu::PowerPreference::HighPerformance;
    // Direct3D 12 compiles the shaders with DXC where Dawn was built for it; without DXC beside
    // the program it would make no device at all, so it is told to use FXC, which takes minutes
    // over the sheet's shaders but makes them.
    [[maybe_unused]] static constexpr const char* without_dxc[] = {"use_dxc"};
    wgpu::DawnTogglesDescriptor toggles;
#if defined(_WIN32)
    if (!dxc_beside_program()) {
        toggles.disabledToggleCount = std::size(without_dxc);
        toggles.disabledToggles = without_dxc;
        request.nextInChain = &toggles;
    }
#endif

    std::vector<wgpu::Adapter> adapters;
    for (const dawn::native::Adapter& found : instance.EnumerateAdapters(&request)) {
        adapters.emplace_back(found.Get());
    }
    // Dawn's Direct3D backends offer Windows' CPU renderer (WARP) as one adapter among the
    // others, never as the fallback adapter: asked for that, they offer none. It is looked for
    // among the others.
    if (options.software && adapters.empty()) {
        request.forceFallbackAdapter = false;
        for (const dawn::native::Adapter& found : instance.EnumerateAdapters(&request)) {
            wgpu::Adapter adapter(found.Get());
            if (describe(adapter).software) {
                adapters.push_back(std::move(adapter));
            }
        }
    }
    return adapters;
}

std::string_view shader_text(std::string_view key) {
    for (const stf::embedded::EmbeddedText& shader : stf::embedded::dawn_shaders) {
        if (shader.key == key) {
            return shader.content;
        }
    }
    return {};
}

wgpu::TextureFormat choose_surface_format(const wgpu::SurfaceCapabilities& capabilities) {
    // The user interface is authored in non-linear sRGB values, so a plain (non-sRGB) 8-bit
    // target shows it as intended.
    constexpr wgpu::TextureFormat preferred[] = {wgpu::TextureFormat::BGRA8Unorm, wgpu::TextureFormat::RGBA8Unorm};
    for (const wgpu::TextureFormat wanted : preferred) {
        for (std::size_t i = 0; i < capabilities.formatCount; ++i) {
            if (capabilities.formats[i] == wanted) {
                return wanted;
            }
        }
    }
    return wgpu::TextureFormat::Undefined;
}

wgpu::PresentMode choose_present_mode(const wgpu::SurfaceCapabilities& capabilities, bool vsync) {
    if (!vsync) {
        for (std::size_t i = 0; i < capabilities.presentModeCount; ++i) {
            if (capabilities.presentModes[i] == wgpu::PresentMode::Immediate) {
                return wgpu::PresentMode::Immediate;
            }
        }
    }
    return wgpu::PresentMode::Fifo; // in step with the display; every surface supports it
}

std::vector<AdapterInfo> list_dawn_adapters(const RendererOptions& options) {
    const wgpu::InstanceDescriptor descriptor = instance_descriptor();
    const dawn::native::Instance instance(&descriptor);
    std::vector<AdapterInfo> result;
    for (const wgpu::Adapter& adapter : find_adapters(instance, options)) {
        result.push_back(describe(adapter));
    }
    return result;
}

std::expected<std::unique_ptr<Renderer>, std::string> create_dawn_renderer(GLFWwindow* window,
                                                                           const RendererOptions& options) {
    auto renderer = std::make_unique<DawnRenderer>();
    if (auto initialised = renderer->initialise(window, options); !initialised) {
        return std::unexpected(initialised.error());
    }
    return renderer;
}

} // namespace stf::gfx
