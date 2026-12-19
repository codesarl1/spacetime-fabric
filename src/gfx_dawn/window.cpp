// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The window: a frame begun and presented, the user interface, and the scene shown in it.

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
#include <format>
#include <initializer_list>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <vector>

module stf.gfx_dawn;

import :renderer;
import stf.gfx;

namespace stf::gfx {

bool DawnRenderer::begin_frame(std::uint32_t width, std::uint32_t height) {
    if (surface_ == nullptr || width == 0 || height == 0) {
        return false;
    }
    if (!surface_configured_ || width != surface_configuration_.width || height != surface_configuration_.height) {
        surface_configuration_.width = width;
        surface_configuration_.height = height;
        surface_.Configure(&surface_configuration_);
        surface_configured_ = true;
    }

    wgpu::SurfaceTexture target;
    surface_.GetCurrentTexture(&target);
    switch (target.status) {
    case wgpu::SurfaceGetCurrentTextureStatus::SuccessOptimal:
        surface_texture_ = target.texture;
        return true;
    case wgpu::SurfaceGetCurrentTextureStatus::SuccessSuboptimal:
    case wgpu::SurfaceGetCurrentTextureStatus::Outdated:
    case wgpu::SurfaceGetCurrentTextureStatus::Timeout:
        // The window changed under us: set the surface up again and try next frame.
        target.texture = nullptr;
        surface_configured_ = false;
        return false;
    case wgpu::SurfaceGetCurrentTextureStatus::Lost:
    case wgpu::SurfaceGetCurrentTextureStatus::Error:
        break;
    }
    ++errors_->count;
    std::println(stderr, "GPU error: the window surface was lost");
    return false;
}

void DawnRenderer::begin_ui() {
    if (imgui_) {
        ImGui_ImplWGPU_NewFrame();
    }
}

void DawnRenderer::show_scene(float x0, float y0, float x1, float y1) {
    if (!imgui_ || scene_bind_group_ == nullptr) {
        return;
    }
    // From ImGui's screen coordinates to clip coordinates of the window.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const auto clip_x = [&](float x) { return (x - viewport->Pos.x) / viewport->Size.x * 2.0F - 1.0F; };
    const auto clip_y = [&](float y) { return 1.0F - (y - viewport->Pos.y) / viewport->Size.y * 2.0F; };
    const std::array<float, 4> placement = {clip_x(x0), clip_y(y0), clip_x(x1), clip_y(y1)};
    queue_.WriteBuffer(placement_buffer_, 0, placement.data(), sizeof(placement));

    // ImGui calls back when it reaches this point of the window's drawing, in the middle
    // of its render pass; afterwards it has to set its own pipeline up again.
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddCallback(
        [](const ImDrawList*, const ImDrawCmd* command) {
            static_cast<DawnRenderer*>(command->UserCallbackData)->blit_scene(*command);
        },
        this);
    list->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
}

void DawnRenderer::end_frame() {
    if (surface_texture_ == nullptr) {
        return;
    }
    const wgpu::CommandEncoder encoder = device_.CreateCommandEncoder();
    encode_ui_pass(encoder, surface_texture_.CreateView());
    const wgpu::CommandBuffer commands = encoder.Finish();
    queue_.Submit(1, &commands);
    surface_.Present();
    surface_texture_ = nullptr;
    instance_.ProcessEvents(); // delivers error callbacks
}

std::expected<Image, std::string> DawnRenderer::read_window() {
    if (!imgui_ || !surface_configured_) {
        return std::unexpected("there is no window to take a picture of");
    }
    wgpu::TextureDescriptor descriptor;
    descriptor.usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::CopySrc;
    descriptor.dimension = wgpu::TextureDimension::e2D;
    descriptor.size = {
        .width = surface_configuration_.width, .height = surface_configuration_.height, .depthOrArrayLayers = 1};
    descriptor.format = surface_configuration_.format;
    const wgpu::Texture texture = device_.CreateTexture(&descriptor);

    const wgpu::CommandEncoder encoder = device_.CreateCommandEncoder();
    encode_ui_pass(encoder, texture.CreateView());
    return read_back(encoder, texture, surface_configuration_.format, surface_configuration_.width,
                     surface_configuration_.height);
}

void DawnRenderer::blit_scene(const ImDrawCmd& command) const {
    const ImGui_ImplWGPU_RenderState* state = ImGui_ImplWGPU_GetRenderState();
    const ImDrawData* draw_data = ImGui::GetDrawData();
    if (state == nullptr || draw_data == nullptr || scene_bind_group_ == nullptr) {
        return;
    }
    const float target_width = draw_data->DisplaySize.x * draw_data->FramebufferScale.x;
    const float target_height = draw_data->DisplaySize.y * draw_data->FramebufferScale.y;

    // Clip like the window the picture is in.
    const float left = std::max((command.ClipRect.x - draw_data->DisplayPos.x) * draw_data->FramebufferScale.x, 0.0F);
    const float top = std::max((command.ClipRect.y - draw_data->DisplayPos.y) * draw_data->FramebufferScale.y, 0.0F);
    const float right =
        std::min((command.ClipRect.z - draw_data->DisplayPos.x) * draw_data->FramebufferScale.x, target_width);
    const float bottom =
        std::min((command.ClipRect.w - draw_data->DisplayPos.y) * draw_data->FramebufferScale.y, target_height);
    if (right <= left || bottom <= top || blit_pipeline_ == nullptr) {
        return; // (a pipeline the GPU could not make was reported when it failed)
    }

    const wgpu::RenderPassEncoder pass(state->RenderPassEncoder);
    pass.SetPipeline(blit_pipeline_);
    pass.SetBindGroup(0, scene_bind_group_);
    pass.SetViewport(0.0F, 0.0F, target_width, target_height, 0.0F, 1.0F);
    pass.SetScissorRect(static_cast<std::uint32_t>(left), static_cast<std::uint32_t>(top),
                        static_cast<std::uint32_t>(right - left), static_cast<std::uint32_t>(bottom - top));
    pass.Draw(4);
}

void DawnRenderer::encode_ui_pass(const wgpu::CommandEncoder& encoder, const wgpu::TextureView& target) {
    wgpu::RenderPassColorAttachment colour;
    colour.view = target;
    colour.loadOp = wgpu::LoadOp::Clear;
    colour.storeOp = wgpu::StoreOp::Store;
    colour.clearValue = {.r = 0.02, .g = 0.02, .b = 0.05, .a = 1.0};

    wgpu::RenderPassDescriptor descriptor;
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &colour;

    const wgpu::RenderPassEncoder pass = encoder.BeginRenderPass(&descriptor);
    if (ImDrawData* draw_data = ImGui::GetDrawData(); draw_data != nullptr) {
        ImGui_ImplWGPU_RenderDrawData(draw_data, pass.Get());
    }
    pass.End();
}

} // namespace stf::gfx
