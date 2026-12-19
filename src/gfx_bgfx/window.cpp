// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The window: a frame begun and presented, the user interface and its textures, the scene
// shown in it, and pictures read back.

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

bool BgfxRenderer::begin_frame(std::uint32_t width, std::uint32_t height) {
    if (!ui_ || width == 0 || height == 0) {
        return false;
    }
    if (width != window_width_ || height != window_height_) {
        bgfx::SwapChain resized; // what is left as it is stays as it was
        resized.width = width;
        resized.height = height;
        bgfx::reset(reset_flags_, &resized);
        window_width_ = width;
        window_height_ = height;
    }
    return true;
}

void BgfxRenderer::begin_ui() {
    placements_.clear(); // of the frame before
}

void BgfxRenderer::show_scene(float x0, float y0, float x1, float y1) {
    if (!ui_ || !bgfx::isValid(scene_color_)) {
        return;
    }
    // From ImGui's screen coordinates to clip coordinates of the window.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const auto clip_x = [&](float x) { return (x - viewport->Pos.x) / viewport->Size.x * 2.0F - 1.0F; };
    const auto clip_y = [&](float y) { return 1.0F - (y - viewport->Pos.y) / viewport->Size.y * 2.0F; };
    placements_.push_back({clip_x(x0), clip_y(y0), clip_x(x1), clip_y(y1)});

    // The picture is drawn when the drawing of the window reaches this point; the marker
    // carries the number of the placement.
    ImGui::GetWindowDrawList()->AddCallback(scene_picture_marker, reinterpret_cast<void*>(placements_.size()));
}

void BgfxRenderer::end_frame() {
    if (!ui_) {
        return;
    }
    draw_ui(window_view, BGFX_INVALID_HANDLE, window_width_, window_height_);
    bgfx::frame(); // draws it and shows it
}

std::expected<Image, std::string> BgfxRenderer::read_window() {
    if (!ui_) {
        return std::unexpected("there is no window to take a picture of");
    }
    const auto width = static_cast<std::uint16_t>(std::min<std::uint32_t>(window_width_, max_picture_size));
    const auto height = static_cast<std::uint16_t>(std::min<std::uint32_t>(window_height_, max_picture_size));
    if (!bgfx::isValid(window_picture_target_) || width != window_picture_width_ || height != window_picture_height_) {
        destroy_if_valid(window_picture_target_);
        window_picture_ = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8,
                                                BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
        window_picture_target_ = bgfx::createFrameBuffer(1, &window_picture_, true);
        window_picture_width_ = width;
        window_picture_height_ = height;
        if (!bgfx::isValid(window_picture_target_)) {
            return std::unexpected("could not create a picture to draw the window into");
        }
    }
    draw_ui(picture_view, window_picture_target_, width, height);
    return read_back(window_picture_, width, height); // the copy is made after the drawing: its view comes later
}

void BgfxRenderer::create_or_update_texture(ImTextureData& texture) {
    if (texture.Status == ImTextureStatus_WantCreate) {
        const bgfx::TextureHandle made =
            bgfx::createTexture2D(static_cast<std::uint16_t>(texture.Width), static_cast<std::uint16_t>(texture.Height),
                                  false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_UVW_CLAMP);
        if (!bgfx::isValid(made)) {
            failed("could not create a texture for the user interface");
            return;
        }
        texture.SetTexID(to_imgui(made));
    }
    if (texture.Status == ImTextureStatus_WantCreate || texture.Status == ImTextureStatus_WantUpdates) {
        // The whole of a new texture; of one that changed, the rectangle that did.
        const bool whole = texture.Status == ImTextureStatus_WantCreate;
        const int x = whole ? 0 : texture.UpdateRect.x;
        const int y = whole ? 0 : texture.UpdateRect.y;
        const int width = whole ? texture.Width : texture.UpdateRect.w;
        const int height = whole ? texture.Height : texture.UpdateRect.h;
        // Rows of the rectangle lie a full row of the texture apart; the last ends early.
        const int pitch = texture.Width * texture.BytesPerPixel;
        const int bytes = pitch * (height - 1) + width * texture.BytesPerPixel;
        bgfx::updateTexture2D(from_imgui(texture.GetTexID()), 0, 0, static_cast<std::uint16_t>(x),
                              static_cast<std::uint16_t>(y), static_cast<std::uint16_t>(width),
                              static_cast<std::uint16_t>(height),
                              bgfx::copy(texture.GetPixelsAt(x, y), static_cast<std::uint32_t>(bytes)),
                              static_cast<std::uint16_t>(pitch));
        texture.SetStatus(ImTextureStatus_OK);
    }
    if (texture.Status == ImTextureStatus_WantDestroy && texture.UnusedFrames > 0) {
        destroy_texture(texture);
    }
}

void BgfxRenderer::destroy_texture(ImTextureData& texture) {
    bgfx::TextureHandle handle = from_imgui(texture.GetTexID());
    destroy_if_valid(handle);
    texture.SetTexID(ImTextureID_Invalid);
    texture.SetStatus(ImTextureStatus_Destroyed);
}

void BgfxRenderer::draw_ui(bgfx::ViewId view, bgfx::FrameBufferHandle target, std::uint32_t width,
                           std::uint32_t height) {
    bgfx::setViewName(view, "user interface");
    bgfx::setViewFrameBuffer(view, target);
    bgfx::setViewRect(view, 0, 0, static_cast<std::uint16_t>(width), static_cast<std::uint16_t>(height));
    bgfx::setViewMode(view, bgfx::ViewMode::Sequential); // in ImGui's order, back to front
    bgfx::setPaletteColor(window_background, 0.02F, 0.02F, 0.05F, 1.0F);
    bgfx::setViewClear(view, BGFX_CLEAR_COLOR, 1.0F, 0, window_background);
    bgfx::touch(view);

    const ImDrawData* draw_data = ImGui::GetDrawData();
    if (draw_data == nullptr || draw_data->DisplaySize.x <= 0.0F || draw_data->DisplaySize.y <= 0.0F) {
        return;
    }
    if (draw_data->Textures != nullptr) {
        for (ImTextureData* texture : *draw_data->Textures) {
            if (texture->Status != ImTextureStatus_OK) {
                create_or_update_texture(*texture);
            }
        }
    }

    // From ImGui's screen coordinates (y down) to clip coordinates (y up).
    const float scale_x = 2.0F / draw_data->DisplaySize.x;
    const float scale_y = -2.0F / draw_data->DisplaySize.y;
    const std::array<float, 4> screen = {scale_x, scale_y, -1.0F - draw_data->DisplayPos.x * scale_x,
                                         1.0F - draw_data->DisplayPos.y * scale_y};
    const float target_width = draw_data->DisplaySize.x * draw_data->FramebufferScale.x;
    const float target_height = draw_data->DisplaySize.y * draw_data->FramebufferScale.y;

    // ImGui blends its triangles over what is there, and leaves a sensible opacity behind.
    constexpr std::uint64_t ui_state =
        BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
        BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA, BGFX_STATE_BLEND_ONE,
                                       BGFX_STATE_BLEND_INV_SRC_ALPHA);

    for (const ImDrawList* list : draw_data->CmdLists) {
        const auto vertices = static_cast<std::uint32_t>(list->VtxBuffer.Size);
        const auto indices = static_cast<std::uint32_t>(list->IdxBuffer.Size);
        constexpr bool wide_indices = sizeof(ImDrawIdx) == 4;
        bgfx::TransientVertexBuffer vertex_buffer{};
        bgfx::TransientIndexBuffer index_buffer{};
        const bool with_triangles = vertices > 0 && indices > 0;
        if (with_triangles) {
            if (!bgfx::allocTransientBuffers(&vertex_buffer, ui_layout_, vertices, &index_buffer, indices,
                                             wide_indices)) {
                failed("no room for the user interface's triangles in one frame");
                continue;
            }
            std::memcpy(vertex_buffer.data, list->VtxBuffer.Data, std::size_t{vertices} * sizeof(ImDrawVert));
            std::memcpy(index_buffer.data, list->IdxBuffer.Data, std::size_t{indices} * sizeof(ImDrawIdx));
        }

        for (const ImDrawCmd& command : list->CmdBuffer) {
            // Clip like the window the triangles (or the picture) are in.
            const float left =
                std::max((command.ClipRect.x - draw_data->DisplayPos.x) * draw_data->FramebufferScale.x, 0.0F);
            const float top =
                std::max((command.ClipRect.y - draw_data->DisplayPos.y) * draw_data->FramebufferScale.y, 0.0F);
            const float right =
                std::min((command.ClipRect.z - draw_data->DisplayPos.x) * draw_data->FramebufferScale.x, target_width);
            const float bottom =
                std::min((command.ClipRect.w - draw_data->DisplayPos.y) * draw_data->FramebufferScale.y, target_height);
            const bool visible = right > left && bottom > top;
            const auto clip = [&] {
                bgfx::setScissor(static_cast<std::uint16_t>(left), static_cast<std::uint16_t>(top),
                                 static_cast<std::uint16_t>(right - left), static_cast<std::uint16_t>(bottom - top));
            };

            if (command.UserCallback == scene_picture_marker) {
                const auto number = reinterpret_cast<std::size_t>(command.UserCallbackData);
                if (visible && number >= 1 && number <= placements_.size() && bgfx::isValid(scene_color_)) {
                    const std::array<float, 4> picture = {bottom_up_ ? 1.0F : 0.0F, 0.0F, 0.0F, 0.0F};
                    clip();
                    bgfx::setUniform(placement_, placements_[number - 1].data());
                    bgfx::setUniform(picture_, picture.data());
                    bgfx::setTexture(0, scene_sampler_, scene_color_);
                    bgfx::setVertexCount(4);
                    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP);
                    bgfx::submit(view, blit_program_);
                }
            } else if (command.UserCallback == reset_state_marker) {
                // Nothing was changed that ImGui's own triangles depend on.
            } else if (command.UserCallback != nullptr) {
                command.UserCallback(list, &command);
            } else if (visible && with_triangles && command.ElemCount > 0) {
                const bgfx::TextureHandle texture = from_imgui(command.GetTexID());
                if (!bgfx::isValid(texture)) {
                    continue;
                }
                clip();
                bgfx::setUniform(screen_, screen.data());
                bgfx::setTexture(0, texture_sampler_, texture);
                bgfx::setVertexBuffer(0, &vertex_buffer, command.VtxOffset, vertices - command.VtxOffset);
                bgfx::setIndexBuffer(&index_buffer, command.IdxOffset, command.ElemCount);
                bgfx::setState(ui_state);
                bgfx::submit(view, ui_program_);
            }
        }
    }
}

std::expected<Image, std::string> BgfxRenderer::read_back(bgfx::TextureHandle texture, std::uint16_t width,
                                                          std::uint16_t height) {
    if (!bgfx::isValid(copy_) || width != copy_width_ || height != copy_height_) {
        destroy_if_valid(copy_);
        copy_ = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8,
                                      BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK | BGFX_SAMPLER_POINT |
                                          BGFX_SAMPLER_UVW_CLAMP);
        copy_width_ = width;
        copy_height_ = height;
        if (!bgfx::isValid(copy_)) {
            return std::unexpected("could not create a picture to read back from");
        }
    }
    bgfx::TextureRegion to;
    to.init(copy_);
    bgfx::TextureRegion from;
    from.init(texture);
    bgfx::setViewName(copy_view, "read back");
    bgfx::blit(copy_view, to, from);

    // bgfx says in which frame the bytes will have arrived; until then it may write them.
    const std::size_t bytes = std::size_t{width} * height * 4;
    auto read = std::make_unique_for_overwrite<std::uint8_t[]>(bytes);
    const std::uint32_t ready = bgfx::read(to, read.get());
    constexpr int patience = 64; // frames; three are usual
    bool arrived = false;
    for (int i = 0; i < patience && !arrived; ++i) {
        arrived = bgfx::frame(BGFX_FRAME_FLUSH) >= ready;
    }
    if (!arrived) {
        abandoned_reads_.push_back(std::move(read));
        return std::unexpected("could not read the picture back from the GPU");
    }
    Image image{.width = width, .height = height, .rgba = std::vector<std::uint8_t>(read.get(), read.get() + bytes)};

    const std::size_t row_bytes = std::size_t{width} * 4;
    if (bottom_up_) { // OpenGL keeps pictures with the bottom row first
        for (std::size_t y = 0; y < std::size_t{height} / 2; ++y) {
            std::swap_ranges(image.rgba.begin() + static_cast<std::ptrdiff_t>(y * row_bytes),
                             image.rgba.begin() + static_cast<std::ptrdiff_t>((y + 1) * row_bytes),
                             image.rgba.begin() + static_cast<std::ptrdiff_t>((height - 1 - y) * row_bytes));
        }
    }
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
        image.rgba[i] = 255; // pictures are opaque
    }
    return image;
}

} // namespace stf::gfx
