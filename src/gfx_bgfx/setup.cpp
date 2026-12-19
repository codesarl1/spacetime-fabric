// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Setting the renderer up: bgfx itself, the window it presents to, its shaders and what
// draws the scene, and the binding of Dear ImGui.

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

#include "bgfx_shaders.hpp"
#include "native_window.hpp"

struct GLFWwindow;

module stf.gfx_bgfx;

import :renderer;
import stf.gfx;

namespace stf::gfx {

BgfxRenderer::~BgfxRenderer() {
    if (!started_) {
        return;
    }
    if (ui_) {
        detach_ui();
    }
    for (bgfx::ProgramHandle* program :
         {&sphere_program_, &line_program_, &line_on_sheet_program_, &lattice_program_, &sheet_program_,
          &flat_grid_program_, &shell_program_, &blit_program_, &ui_program_}) {
        destroy_if_valid(*program);
    }
    for (bgfx::UniformHandle* uniform :
         {&view_rotation_, &projection_, &light_, &viewport_, &sheet_, &sheet_patches_, &lattice_, &patch_,
          &shell_balls_, &shell_look_, &placement_, &picture_, &screen_, &scene_sampler_, &texture_sampler_}) {
        destroy_if_valid(*uniform);
    }
    destroy_if_valid(sphere_vertices_);
    destroy_if_valid(sphere_indices_);
    destroy_if_valid(sheet_indices_);
    destroy_if_valid(shell_vertices_);
    destroy_if_valid(shell_indices_);
    destroy_if_valid(scene_target_); // and its textures
    destroy_if_valid(window_picture_target_);
    destroy_if_valid(copy_);
    bgfx::shutdown();
    context_alive = false;
}

std::expected<void, std::string> BgfxRenderer::initialise(GLFWwindow* window, const RendererOptions& options) {
    if (context_alive) {
        return std::unexpected("bgfx is already drawing for another renderer in this process, and it can only "
                               "do so for one at a time");
    }
    const std::vector<AdapterInfo> adapters = matching_adapters(options);
    if (adapters.empty()) {
        std::string wanted = options.software ? "software " : "";
        if (options.api != GpuApi::automatic) {
            wanted += std::format("{} ", to_string(options.api));
        }
        return std::unexpected(std::format("no usable {}GPU adapter found", wanted));
    }
    adapter_info_ = adapters.front();

    bgfx::Init init = start_up(adapter_info_.api, adapter_info_.software, callbacks_.get());
    if (window != nullptr) {
        if (ImGui::GetCurrentContext() == nullptr) {
            return std::unexpected("a Dear ImGui context must exist before a renderer is attached to a window");
        }
        const bgfx_detail::NativeWindow native = bgfx_detail::native_window(window);
        if (native.window == nullptr) {
            return std::unexpected("could not find the operating system's handle of the window");
        }
        window_width_ = static_cast<std::uint32_t>(std::max(native.width, 1));
        window_height_ = static_cast<std::uint32_t>(std::max(native.height, 1));
        reset_flags_ = options.vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;
        init.swapChain.nwh = native.window;
        init.swapChain.ndt = native.display;
        init.swapChain.width = window_width_;
        init.swapChain.height = window_height_;
        init.platformData.type =
            native.wayland ? bgfx::NativeWindowHandleType::Wayland : bgfx::NativeWindowHandleType::Default;
        init.reset = reset_flags_;
    }
    if (!bgfx::init(init)) {
        return std::unexpected(std::format("could not start bgfx on {}", to_string(adapter_info_.api)));
    }
    started_ = true;
    context_alive = true;
    adapter_info_ = describe(*bgfx::getCaps());
    // Only Metal's shaders are told how to compute here (see shader()). The others are as
    // compiled when the program was built: Direct3D's exact (HLSL's precise, STF_EXACT in
    // frame.sh), and Vulkan's and OpenGL's as the driver likes.
    const GpuApi api = adapter_info_.api;
    shader_math_ = api == GpuApi::metal                           ? options.shader_math
                   : api == GpuApi::d3d11 || api == GpuApi::d3d12 ? ShaderMath::exact
                                                                  : ShaderMath::fast;
    bottom_up_ = bgfx::getCaps()->originBottomLeft;

    create_scene_resources();
    if (window != nullptr) {
        attach_ui();
    }
    bgfx::frame(BGFX_FRAME_FLUSH); // creates what was asked for; errors are reported here
    if (callbacks_->errors > 0) {
        return std::unexpected("the GPU rejected the renderer's shaders or pipelines (see the messages above)");
    }
    return {};
}

void BgfxRenderer::failed(std::string_view what) {
    ++callbacks_->errors;
    std::println(stderr, "GPU error: {}", what);
}

bgfx::ShaderHandle BgfxRenderer::shader(std::string_view name) {
    const std::string_view api = to_string(adapter_info_.api);
    for (const stf::embedded::BgfxShader& compiled : stf::embedded::bgfx_shaders) {
        if (compiled.name != name || compiled.api != api) {
            continue;
        }
        // By their names: vs_ places things, fs_ colours them.
        if (adapter_info_.api == GpuApi::metal && as_written(shader_math_, name.starts_with("vs_"))) {
            const auto exact = with_line_before_metal_source({compiled.data, compiled.size}, metal_exact_arithmetic);
            if (!exact) {
                failed(std::format("the shader '{}' is not laid out as a Metal shader of bgfx's is", name));
                return BGFX_INVALID_HANDLE;
            }
            return bgfx::createShader(bgfx::copy(exact->data(), static_cast<std::uint32_t>(exact->size())));
        }
        // The bytes are part of the program: bgfx may keep pointing at them.
        return bgfx::createShader(bgfx::makeRef(compiled.data, static_cast<std::uint32_t>(compiled.size)));
    }
    failed(std::format("this build holds no shader '{}' for {}", name, api));
    return BGFX_INVALID_HANDLE;
}

bgfx::ProgramHandle BgfxRenderer::program(std::string_view vertex, std::string_view fragment) {
    const bgfx::ShaderHandle vertex_shader = shader(vertex);
    const bgfx::ShaderHandle fragment_shader = shader(fragment);
    if (!bgfx::isValid(vertex_shader) || !bgfx::isValid(fragment_shader)) {
        return BGFX_INVALID_HANDLE;
    }
    const bgfx::ProgramHandle made = bgfx::createProgram(vertex_shader, fragment_shader, true);
    if (!bgfx::isValid(made)) {
        failed(std::format("could not put the shaders '{}' and '{}' together", vertex, fragment));
    }
    return made;
}

void BgfxRenderer::create_scene_resources() {
    sphere_program_ = program("vs_sphere", "fs_sphere");
    line_program_ = program("vs_line", "fs_line");
    line_on_sheet_program_ = program("vs_line_on_sheet", "fs_line");
    lattice_program_ = program("vs_lattice", "fs_line");
    sheet_program_ = program("vs_sheet", "fs_sheet");
    flat_grid_program_ = program("vs_flat_grid", "fs_flat_grid");
    shell_program_ = program("vs_shell", "fs_shell");

    // The per-frame constants, the sheet and the lattice are set once for the whole scene;
    // the number of the patch for each drawing of one.
    constexpr auto once = bgfx::UniformFreq::View;
    view_rotation_ = bgfx::createUniform("u_view_rotation", once, bgfx::UniformType::Mat4);
    projection_ = bgfx::createUniform("u_projection", once, bgfx::UniformType::Mat4);
    light_ = bgfx::createUniform("u_light", once, bgfx::UniformType::Vec4);
    viewport_ = bgfx::createUniform("u_viewport", once, bgfx::UniformType::Vec4);
    sheet_ = bgfx::createUniform("u_sheet", once, bgfx::UniformType::Vec4, sheet_vectors);
    sheet_patches_ = bgfx::createUniform("u_sheet_patches", once, bgfx::UniformType::Vec4,
                                         static_cast<std::uint16_t>(sheet_patch_vectors * max_sheet_patches));
    lattice_ = bgfx::createUniform("u_lattice", once, bgfx::UniformType::Vec4, lattice_vectors);
    patch_ = bgfx::createUniform("u_patch", bgfx::UniformType::Vec4);
    shell_balls_ = bgfx::createUniform("u_shell_balls", bgfx::UniformType::Vec4, max_shell_patches);
    shell_look_ = bgfx::createUniform("u_shell_look", bgfx::UniformType::Vec4, 3);

    // The shells change with every picture: their corners and triangles are sent anew.
    shell_layout_.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
    shell_vertices_ = bgfx::createDynamicVertexBuffer(4096, shell_layout_, BGFX_BUFFER_ALLOW_RESIZE);
    shell_indices_ = bgfx::createDynamicIndexBuffer(4096, BGFX_BUFFER_INDEX32 | BGFX_BUFFER_ALLOW_RESIZE);
    if (!bgfx::isValid(shell_vertices_) || !bgfx::isValid(shell_indices_)) {
        failed("could not create the buffers of the shells");
    }

    // The sphere every body is drawn with.
    const Mesh sphere = unit_icosphere(4);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
    sphere_vertices_ = bgfx::createVertexBuffer(
        bgfx::copy(sphere.positions.data(),
                   static_cast<std::uint32_t>(sphere.positions.size() * sizeof(sphere.positions[0]))),
        layout);
    sphere_indices_ = bgfx::createIndexBuffer(
        bgfx::copy(sphere.indices.data(),
                   static_cast<std::uint32_t>(sphere.indices.size() * sizeof(sphere.indices[0]))),
        BGFX_BUFFER_INDEX32);
    if (!bgfx::isValid(sphere_vertices_) || !bgfx::isValid(sphere_indices_)) {
        failed("could not create the mesh of the sphere");
    }
}

void BgfxRenderer::attach_ui() {
    blit_program_ = program("vs_blit", "fs_blit");
    ui_program_ = program("vs_ui", "fs_ui");
    placement_ = bgfx::createUniform("u_placement", bgfx::UniformType::Vec4);
    picture_ = bgfx::createUniform("u_picture", bgfx::UniformType::Vec4);
    screen_ = bgfx::createUniform("u_screen", bgfx::UniformType::Vec4);
    scene_sampler_ = bgfx::createUniform("s_scene", bgfx::UniformType::Sampler);
    texture_sampler_ = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);

    static_assert(sizeof(ImDrawVert) == 20);
    ui_layout_.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();

    ImGuiIO& io = ImGui::GetIO();
    io.BackendRendererName = "stf.gfx_bgfx";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset; // ImDrawCmd::VtxOffset is honoured
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;  // and so are requests for textures
    ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    platform.DrawCallback_ResetRenderState = reset_state_marker;
    const auto largest = static_cast<int>(std::min<std::uint32_t>(bgfx::getCaps()->limits.maxTextureSize, 16384));
    platform.Renderer_TextureMaxWidth = largest;
    platform.Renderer_TextureMaxHeight = largest;
    ui_ = true;
}

void BgfxRenderer::detach_ui() {
    if (ImGui::GetCurrentContext() != nullptr) {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
            if (texture->RefCount == 1) {
                destroy_texture(*texture);
            }
        }
        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = nullptr;
        io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);
        ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
        platform.DrawCallback_ResetRenderState = nullptr;
        platform.Renderer_TextureMaxWidth = 0;
        platform.Renderer_TextureMaxHeight = 0;
    }
    ui_ = false;
}

} // namespace stf::gfx
