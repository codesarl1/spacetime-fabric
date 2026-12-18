// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Adapters: which there are, what each is called, and the renderer made on the best one.

module;

#include <bgfx/bgfx.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct GLFWwindow;

module stf.gfx_bgfx;

import :renderer;
import stf.gfx;

namespace stf::gfx {

GpuApi to_api(bgfx::RendererType::Enum type) {
    switch (type) {
    case bgfx::RendererType::Metal:
        return GpuApi::metal;
    case bgfx::RendererType::Direct3D12:
        return GpuApi::d3d12;
    case bgfx::RendererType::Direct3D11:
        return GpuApi::d3d11;
    case bgfx::RendererType::Vulkan:
        return GpuApi::vulkan;
    case bgfx::RendererType::OpenGL:
        return GpuApi::opengl;
    case bgfx::RendererType::OpenGLES:
        return GpuApi::opengles;
    default:
        break;
    }
    return GpuApi::automatic;
}

bgfx::RendererType::Enum to_type(GpuApi api) {
    switch (api) {
    case GpuApi::metal:
        return bgfx::RendererType::Metal;
    case GpuApi::d3d12:
        return bgfx::RendererType::Direct3D12;
    case GpuApi::d3d11:
        return bgfx::RendererType::Direct3D11;
    case GpuApi::vulkan:
        return bgfx::RendererType::Vulkan;
    case GpuApi::opengl:
        return bgfx::RendererType::OpenGL;
    case GpuApi::opengles:
        return bgfx::RendererType::OpenGLES;
    case GpuApi::automatic:
        break;
    }
    return bgfx::RendererType::Count;
}

bool compiled_in(GpuApi api) {
    std::array<bgfx::RendererType::Enum, bgfx::RendererType::Count> types{};
    const std::uint8_t count = bgfx::getSupportedRenderers(static_cast<std::uint8_t>(types.size()), types.data());
    return std::find(types.begin(), types.begin() + count, to_type(api)) != types.begin() + count;
}

bool is_software(std::uint16_t vendor) {
    // Windows' own CPU renderer (WARP) goes by Microsoft's number.
    return vendor == BGFX_PCI_ID_SOFTWARE_RASTERIZER || vendor == BGFX_PCI_ID_MICROSOFT;
}

std::string_view vendor_name(std::uint16_t vendor) {
    switch (vendor) {
    case BGFX_PCI_ID_AMD:
        return "AMD";
    case BGFX_PCI_ID_APPLE:
        return "Apple";
    case BGFX_PCI_ID_ARM:
        return "ARM";
    case BGFX_PCI_ID_GOOGLE:
        return "Google";
    case BGFX_PCI_ID_IMAGINATION:
        return "Imagination";
    case BGFX_PCI_ID_INTEL:
        return "Intel";
    case BGFX_PCI_ID_MICROSOFT:
        return "Microsoft";
    case BGFX_PCI_ID_NVIDIA:
        return "NVIDIA";
    case BGFX_PCI_ID_QUALCOMM:
        return "Qualcomm";
    case BGFX_PCI_ID_SOFTWARE_RASTERIZER:
        return "software";
    default:
        break;
    }
    return "unknown";
}

// bgfx tells who made the GPU and a number for it; neither its name nor its kind.
AdapterInfo describe(const bgfx::Caps& caps) {
    AdapterInfo info;
    info.api = to_api(caps.rendererType);
    info.software = is_software(caps.vendorId);
    if (info.software) {
        info.kind = "CPU (software)";
    } else if (caps.vendorId == BGFX_PCI_ID_APPLE) {
        info.kind = "integrated GPU"; // every GPU of Apple's own is part of the processor
    } else {
        info.kind = "unknown";
    }
    info.device = std::format("{} GPU (vendor {:#06x}, device {:#06x})", vendor_name(caps.vendorId), caps.vendorId,
                              caps.deviceId);
    return info;
}

// How bgfx is started on `api`: without a window unless one is filled in afterwards.
bgfx::Init start_up(GpuApi api, bool software, Callbacks* callbacks) {
    bgfx::Init init;
    init.type = to_type(api);
    init.fallback = false; // the API asked for, or none
    // Direct3D takes the adapter of the vendor asked for, or else the first. Windows lists its
    // CPU renderer (WARP) as an adapter of Microsoft's, the Basic Render Driver: asked for by
    // bgfx's number for a software rasterizer, which no adapter has, a machine with a GPU got
    // the GPU.
    const bool direct3d = api == GpuApi::d3d12 || api == GpuApi::d3d11;
    init.vendorId = !software ? BGFX_PCI_ID_NONE : direct3d ? BGFX_PCI_ID_MICROSOFT : BGFX_PCI_ID_SOFTWARE_RASTERIZER;
    init.callback = callbacks;
    init.reset = BGFX_RESET_NONE;
    init.swapChain.nwh = nullptr;
    init.swapChain.ndt = nullptr;
    init.swapChain.width = 0;
    init.swapChain.height = 0;
    init.swapChain.formatDepthStencil = bgfx::TextureFormat::Count; // nothing drawn to a window needs depth
    return init;
}

// Starts bgfx on `api` without a window and stops it again, to see what it would draw with.
std::optional<AdapterInfo> probe(GpuApi api, bool software) {
    Callbacks callbacks;
    callbacks.quiet = true;
    if (!bgfx::init(start_up(api, software, &callbacks))) {
        return std::nullopt;
    }
    const AdapterInfo found = describe(*bgfx::getCaps());
    bgfx::shutdown();
    if (found.api != api || found.software != software) {
        return std::nullopt;
    }
    return found;
}

const std::vector<AdapterInfo>& known_adapters() {
    static KnownAdapters known;
    if (!known.looked && !context_alive) {
        known.looked = true;
        std::vector<AdapterInfo> software;
        for (const GpuApi api : preference) {
            if (!compiled_in(api)) {
                continue;
            }
            if (auto found = probe(api, false)) {
                known.adapters.push_back(std::move(*found));
            }
            // Only Direct3D lets bgfx ask for the operating system's CPU renderer.
            if (api == GpuApi::d3d12 || api == GpuApi::d3d11) {
                if (auto found = probe(api, true)) {
                    software.push_back(std::move(*found));
                }
            }
        }
        known.adapters.insert(known.adapters.end(), software.begin(), software.end());
    }
    return known.adapters;
}

std::vector<AdapterInfo> matching_adapters(const RendererOptions& options) {
    std::vector<AdapterInfo> result;
    for (const AdapterInfo& adapter : known_adapters()) {
        if ((options.api == GpuApi::automatic || adapter.api == options.api) &&
            (!options.software || adapter.software)) {
            result.push_back(adapter);
        }
    }
    return result;
}

// A shader compiled for Metal is its source with a description in front; the source is
// preceded by its length and followed by a zero. Returns the shader with `line` put before
// its source, or nothing if it is not laid out like that.
std::optional<std::vector<std::uint8_t>> with_line_before_metal_source(std::span<const std::uint8_t> shader,
                                                                       std::string_view line) {
    const auto found = std::search(shader.begin(), shader.end(), metal_source_start.begin(), metal_source_start.end());
    if (found == shader.end()) {
        return std::nullopt;
    }
    // The source starts at that line or a few lines before it: where a length stands in
    // front that reaches from there to a zero.
    const auto marker = static_cast<std::size_t>(found - shader.begin());
    constexpr std::size_t furthest_back = 1024;
    for (std::size_t start = marker; start >= 4 && marker - start <= furthest_back; --start) {
        std::uint32_t length = 0; // least significant byte first
        for (std::size_t i = 0; i < 4; ++i) {
            length |= std::uint32_t{shader[start - 4 + i]} << (8 * i);
        }
        const std::size_t end = start + std::size_t{length};
        if (end < marker + metal_source_start.size() || end >= shader.size() || shader[end] != 0) {
            continue;
        }
        std::vector<std::uint8_t> changed(shader.begin(), shader.begin() + static_cast<std::ptrdiff_t>(start));
        changed.insert(changed.end(), line.begin(), line.end());
        changed.insert(changed.end(), shader.begin() + static_cast<std::ptrdiff_t>(start), shader.end());
        const auto longer = length + static_cast<std::uint32_t>(line.size());
        for (std::size_t i = 0; i < 4; ++i) {
            changed[start - 4 + i] = static_cast<std::uint8_t>(longer >> (8 * i));
        }
        return changed;
    }
    return std::nullopt;
}

// Dear ImGui names a texture by a number, and none by 0; bgfx's numbers start at 0.
ImTextureID to_imgui(bgfx::TextureHandle texture) {
    return static_cast<ImTextureID>(texture.idx) + 1;
}

bgfx::TextureHandle from_imgui(ImTextureID id) {
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    if (id != ImTextureID_Invalid) {
        texture.idx = static_cast<std::uint16_t>(id - 1);
    }
    return texture;
}

// Marks, in Dear ImGui's list of what to draw, where the scene picture goes (see show_scene)
// and where ImGui asks for its own state back, which nothing here takes away.
void scene_picture_marker(const ImDrawList*, const ImDrawCmd*) {}

void reset_state_marker(const ImDrawList*, const ImDrawCmd*) {}

std::vector<AdapterInfo> list_bgfx_adapters(const RendererOptions& options) {
    return matching_adapters(options);
}

std::expected<std::unique_ptr<Renderer>, std::string> create_bgfx_renderer(GLFWwindow* window,
                                                                           const RendererOptions& options) {
    auto renderer = std::make_unique<BgfxRenderer>();
    if (auto initialised = renderer->initialise(window, options); !initialised) {
        return std::unexpected(initialised.error());
    }
    return renderer;
}

} // namespace stf::gfx
