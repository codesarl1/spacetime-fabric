// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Drawing the scene into its own picture, and reading pictures back.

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

void DawnRenderer::render_scene(const SceneFrame& frame) {
    finish_preparing(); // the pipelines that draw it
    const std::uint32_t width = std::clamp<std::uint32_t>(frame.width, 1, max_picture_size);
    const std::uint32_t height = std::clamp<std::uint32_t>(frame.height, 1, max_picture_size);
    ensure_scene_target(width, height);

    const FrameUniforms uniforms{
        .view_rotation = frame.view_rotation,
        .projection = frame.projection,
        .light = frame.light,
        .viewport = {static_cast<float>(width), static_cast<float>(height), frame.line_width, frame.depth_rule}};
    queue_.WriteBuffer(frame_buffer_, 0, &uniforms, sizeof(uniforms));

    const bool with_sheet = frame.sheet.enabled && !frame.sheet.patches.empty();
    std::uint32_t sheet_patches = 0;
    if (with_sheet) {
        sheet_patches = upload_sheet(frame);
    }

    const std::uint32_t lattice_pieces = frame.lattice.enabled ? upload_lattice(frame.lattice) : 0;
    const std::uint32_t shell_indices = frame.shells.enabled ? upload_shells(frame.shells) : 0;

    const std::uint64_t sphere_bytes = frame.spheres.size() * sizeof(SphereInstance);
    const std::uint64_t line_bytes = frame.line_points.size() * sizeof(LinePoint);
    upload(sphere_instances_, sphere_instances_capacity_, frame.spheres.data(), sphere_bytes);
    upload(line_points_, line_points_capacity_, frame.line_points.data(), line_bytes);

    wgpu::RenderPassColorAttachment colour;
    colour.view = scene_msaa_view_;
    colour.resolveTarget = scene_color_view_;
    colour.loadOp = wgpu::LoadOp::Clear;
    colour.storeOp = wgpu::StoreOp::Discard; // only the resolved picture is kept
    colour.clearValue = {.r = static_cast<double>(frame.background.r),
                         .g = static_cast<double>(frame.background.g),
                         .b = static_cast<double>(frame.background.b),
                         .a = 1.0};

    wgpu::RenderPassDepthStencilAttachment depth;
    depth.view = scene_depth_view_;
    depth.depthLoadOp = wgpu::LoadOp::Clear;
    depth.depthStoreOp = wgpu::StoreOp::Discard;
    depth.depthClearValue = 0.0F; // reversed depth: 0 is infinitely far

    wgpu::RenderPassDescriptor descriptor;
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &colour;
    descriptor.depthStencilAttachment = &depth;

    const wgpu::CommandEncoder encoder = device_.CreateCommandEncoder();
    const wgpu::RenderPassEncoder pass = encoder.BeginRenderPass(&descriptor);
    pass.SetBindGroup(0, frame_bind_group_);
    pass.SetBindGroup(1, sheet_bind_group_);
    pass.SetBindGroup(2, lattice_bind_group_);
    pass.SetBindGroup(3, shell_bind_group_);
    // A pipeline the GPU could not make is left out, with what it draws: that was reported
    // as an error when it failed, and the rest of the picture is still drawn.
    const auto use = [&](const wgpu::RenderPipeline& pipeline) {
        if (pipeline == nullptr) {
            return false;
        }
        pass.SetPipeline(pipeline);
        return true;
    };

    if (!frame.spheres.empty() && use(sphere_pipeline_)) {
        pass.SetVertexBuffer(0, sphere_vertices_);
        pass.SetVertexBuffer(1, sphere_instances_, 0, sphere_bytes);
        pass.SetIndexBuffer(sphere_indices_, wgpu::IndexFormat::Uint32);
        pass.DrawIndexed(sphere_index_count_, static_cast<std::uint32_t>(frame.spheres.size()));
    }

    // Each segment of a line is one instance that reads two consecutive points: the same
    // buffer is bound twice, the second time starting one point later.
    const bool with_lines = frame.line_points.size() >= 2 && !frame.line_strips.empty();
    const auto draw_lines = [&] {
        // The lattice is lines too; it has no points to be read: the shader works out
        // each piece from its number.
        if (lattice_pieces > 0 && use(lattice_pipeline_)) {
            pass.Draw(4, lattice_pieces);
        }
        if (!with_lines) {
            return;
        }
        pass.SetVertexBuffer(0, line_points_, 0, line_bytes);
        pass.SetVertexBuffer(1, line_points_, sizeof(LinePoint), line_bytes - sizeof(LinePoint));
        // Ordinary lines first, then those that lie on the sheet.
        for (const bool on_sheet : {false, true}) {
            bool pipeline_set = false;
            for (const LineStrip& strip : frame.line_strips) {
                const std::uint64_t end = std::uint64_t{strip.first} + strip.count;
                if ((strip.on_sheet && with_sheet) != on_sheet || strip.count < 2 || end > frame.line_points.size()) {
                    continue;
                }
                if (!pipeline_set) {
                    if (!use(on_sheet ? line_on_sheet_pipeline_ : line_pipeline_)) {
                        break;
                    }
                    pipeline_set = true;
                }
                pass.Draw(4, strip.count - 1, 0, strip.first);
            }
        }
    };

    if (with_sheet) {
        // The sheet may be see-through, and it folds in front of itself where a well is
        // steep. So that it looks the same from every side, only its nearest surface is
        // drawn: first its depth alone, then its colour where the depth is that depth.
        // Lines are drawn before it, to show through it where it hides them, and again
        // after it, so that those on or in front of it are not dimmed.
        draw_lines();
        pass.SetIndexBuffer(sheet_indices_, wgpu::IndexFormat::Uint32);
        for (const wgpu::RenderPipeline& pipeline : {sheet_depth_pipeline_, sheet_pipeline_}) {
            if (!use(pipeline)) {
                continue;
            }
            // One patch of the mesh per instance; the shader finds the patch by its number.
            for (std::uint32_t patch = 0; patch < sheet_patches; ++patch) {
                pass.DrawIndexed(sheet_index_count_, 1, 0, 0, patch);
            }
        }
        // The flat grid to compare the sheet with: lines in the plane, over whatever of
        // the sheet is behind them, on one square.
        if (frame.sheet.flat_grid_strength > 0.0F && frame.sheet.shading == SheetShading::surface &&
            use(flat_grid_pipeline_)) {
            pass.Draw(4);
        }
    }
    draw_lines();

    // The shells add their light to the finished picture, wherever no body is in front
    // of them.
    if (shell_indices > 0 && use(shell_pipeline_)) {
        pass.SetVertexBuffer(0, shell_vertices_, 0, frame.shells.vertices.size() * sizeof(ShellVertex));
        pass.SetIndexBuffer(shell_indices_, wgpu::IndexFormat::Uint32, 0,
                            std::uint64_t{shell_indices} * sizeof(std::uint32_t));
        pass.DrawIndexed(shell_indices);
    }

    pass.End();
    const wgpu::CommandBuffer commands = encoder.Finish();
    queue_.Submit(1, &commands);
    instance_.ProcessEvents(); // delivers error callbacks
}

std::expected<Image, std::string> DawnRenderer::read_scene() {
    if (scene_color_ == nullptr) {
        return std::unexpected("no scene has been drawn yet");
    }
    return read_back(device_.CreateCommandEncoder(), scene_color_, scene_format, scene_width_, scene_height_);
}

std::uint32_t DawnRenderer::upload_sheet(const SceneFrame& frame) {
    const SheetFrame& sheet = frame.sheet;
    const auto with = [](const std::array<float, 3>& v, float w) { return std::array<float, 4>{v[0], v[1], v[2], w}; };
    const auto patches = static_cast<std::uint32_t>(std::min(sheet.patches.size(), max_sheet_patches));

    // Too large for the stack of a small thread; kept between frames.
    SheetUniforms& uniforms = *sheet_uniforms_;
    uniforms.origin = with(sheet.origin, sheet.radius);
    uniforms.normal = with(sheet.normal, sheet.depth_scale);
    uniforms.axis_u = with(sheet.axis_u, sheet.deepest);
    uniforms.axis_v = with(sheet.axis_v, sheet.flat_grid_strength);
    uniforms.grid = {sheet.grid_spacing, sheet.grid_minor_strength, sheet.grid_strength, sheet.opacity};
    uniforms.tilt = {sheet.tilt[0], sheet.tilt[1], sheet.grid_main_strength, sheet.flat_grid_onset};
    uniforms.background = {frame.background.r, frame.background.g, frame.background.b, 1.0F};
    uniforms.counts = {sheet.rings, sheet.sectors, std::min<std::uint32_t>(sheet.source_count, max_sheet_sources),
                       patches};
    uniforms.flags = {sheet.logarithmic ? 1U : 0U, sheet.flatten ? 1U : 0U, static_cast<std::uint32_t>(sheet.shading),
                      0U};
    uniforms.radii = sheet.source_radii;
    uniforms.drawn = sheet.drawn_radii;
    uniforms.anchor = {sheet.grid_anchor[0], sheet.grid_anchor[1], 0.0F, 0.0F};
    for (std::uint32_t i = 0; i < patches; ++i) {
        const SheetPatch& in = sheet.patches[i];
        SheetPatchUniforms& out = uniforms.patches[i];
        out.place = {in.center[0], in.center[1], in.inner_radius, in.outer_radius};
        out.baseline = {in.baseline, static_cast<float>(in.owner), 0.0F, 0.0F};
        out.sources = in.sources;
        out.edges = in.edges;
    }
    const std::uint64_t used = offsetof(SheetUniforms, patches) + patches * sizeof(SheetPatchUniforms);
    queue_.WriteBuffer(sheet_buffer_, 0, &uniforms, used);

    // The triangles depend only on how finely the patches are divided.
    if (sheet_indices_ == nullptr || sheet.rings != sheet_rings_ || sheet.sectors != sheet_sectors_) {
        const std::vector<std::uint32_t> indices = polar_grid_indices(sheet.rings, sheet.sectors);
        const std::uint64_t bytes = indices.size() * sizeof(indices[0]);
        sheet_indices_ = make_buffer(wgpu::BufferUsage::Index, bytes);
        queue_.WriteBuffer(sheet_indices_, 0, indices.data(), bytes);
        sheet_index_count_ = static_cast<std::uint32_t>(indices.size());
        sheet_rings_ = sheet.rings;
        sheet_sectors_ = sheet.sectors;
    }
    return patches;
}

std::uint32_t DawnRenderer::upload_shells(const ShellFrame& shells) {
    if (shells.indices.empty() || shells.vertices.empty()) {
        return 0;
    }
    ShellUniforms uniforms{};
    uniforms.balls = shells.balls;
    uniforms.plane_origin = {shells.plane_origin[0], shells.plane_origin[1], shells.plane_origin[2],
                             static_cast<float>(std::min<std::uint32_t>(shells.patch_count, max_shell_patches))};
    uniforms.plane_normal = {shells.plane_normal[0], shells.plane_normal[1], shells.plane_normal[2],
                             shells.cut ? 1.0F : 0.0F};
    uniforms.look = {shells.opacity, shells.plane_line, 0.0F, 0.0F};
    queue_.WriteBuffer(shell_buffer_, 0, &uniforms, sizeof(uniforms));
    upload(shell_vertices_, shell_vertices_capacity_, shells.vertices.data(),
           shells.vertices.size() * sizeof(ShellVertex));
    upload(shell_indices_, shell_indices_capacity_, shells.indices.data(),
           shells.indices.size() * sizeof(std::uint32_t), wgpu::BufferUsage::Index);
    return static_cast<std::uint32_t>(shells.indices.size());
}

std::uint32_t DawnRenderer::upload_lattice(const LatticeFrame& lattice) {
    LatticeUniforms uniforms{};
    uniforms.center = {lattice.center[0], lattice.center[1], lattice.center[2], lattice.radius};
    uniforms.lines = {lattice.spacing, lattice.fine_strength, lattice.line_width, lattice.opacity};
    uniforms.color = {lattice.color_floor, lattice.color_reference, lattice.color_scale, 0.0F};
    const auto sources = std::min<std::uint32_t>(lattice.source_count, max_lattice_sources);
    uniforms.counts = {lattice.counts.lines_each_side, lattice.counts.pieces, sources,
                       static_cast<std::uint32_t>(lattice.coloring)};
    for (std::uint32_t i = 0; i < sources; ++i) {
        const LatticeFrame::Source& in = lattice.sources[i];
        uniforms.sources[i] = {.pull = {in.center_offset[0], in.center_offset[1], in.center_offset[2], in.amplitude},
                               .shape = {in.radius, in.center_shift, 0.0F, 0.0F},
                               .place = {in.place[0], in.place[1], in.place[2], in.weight}};
    }
    queue_.WriteBuffer(lattice_buffer_, 0, &uniforms, sizeof(uniforms));
    return lattice.counts.instances();
}

void DawnRenderer::ensure_scene_target(std::uint32_t width, std::uint32_t height) {
    if (scene_color_ != nullptr && width == scene_width_ && height == scene_height_) {
        return;
    }
    scene_width_ = width;
    scene_height_ = height;
    const auto make_texture = [&](wgpu::TextureFormat format, std::uint32_t samples, wgpu::TextureUsage usage) {
        wgpu::TextureDescriptor descriptor;
        descriptor.usage = usage;
        descriptor.dimension = wgpu::TextureDimension::e2D;
        descriptor.size = {.width = width, .height = height, .depthOrArrayLayers = 1};
        descriptor.format = format;
        descriptor.sampleCount = samples;
        return device_.CreateTexture(&descriptor);
    };
    scene_color_ = make_texture(scene_format, 1,
                                wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TextureBinding |
                                    wgpu::TextureUsage::CopySrc);
    scene_color_view_ = scene_color_.CreateView();
    scene_msaa_view_ = make_texture(scene_format, scene_samples, wgpu::TextureUsage::RenderAttachment).CreateView();
    scene_depth_view_ = make_texture(depth_format, scene_samples, wgpu::TextureUsage::RenderAttachment).CreateView();

    if (blit_layout_ != nullptr) {
        wgpu::BindGroupEntry entries[3];
        entries[0].binding = 0;
        entries[0].buffer = placement_buffer_;
        entries[1].binding = 1;
        entries[1].textureView = scene_color_view_;
        entries[2].binding = 2;
        entries[2].sampler = scene_sampler_;
        wgpu::BindGroupDescriptor descriptor;
        descriptor.layout = blit_layout_;
        descriptor.entryCount = std::size(entries);
        descriptor.entries = entries;
        scene_bind_group_ = device_.CreateBindGroup(&descriptor);
    }
}

void DawnRenderer::upload(wgpu::Buffer& buffer, std::uint64_t& capacity, const void* data, std::uint64_t bytes,
                          wgpu::BufferUsage usage) const {
    if (bytes == 0) {
        return;
    }
    if (buffer == nullptr || capacity < bytes) {
        capacity = std::bit_ceil(std::max<std::uint64_t>(bytes, 4096));
        buffer = make_buffer(usage, capacity);
    }
    queue_.WriteBuffer(buffer, 0, data, bytes);
}

std::expected<Image, std::string> DawnRenderer::read_back(const wgpu::CommandEncoder& encoder,
                                                          const wgpu::Texture& texture, wgpu::TextureFormat format,
                                                          std::uint32_t width, std::uint32_t height) const {
    const bool bgra = format == wgpu::TextureFormat::BGRA8Unorm;
    if (!bgra && format != wgpu::TextureFormat::RGBA8Unorm) {
        return std::unexpected("reading a picture back needs an 8-bit RGBA or BGRA format");
    }

    // Rows of a texture copied into a buffer must start at multiples of 256 bytes.
    const std::uint32_t row_bytes = width * 4;
    const std::uint32_t padded_row_bytes = (row_bytes + 255U) & ~255U;
    wgpu::BufferDescriptor buffer_descriptor;
    buffer_descriptor.usage = wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::MapRead;
    buffer_descriptor.size = std::uint64_t{padded_row_bytes} * height;
    const wgpu::Buffer buffer = device_.CreateBuffer(&buffer_descriptor);

    wgpu::TexelCopyTextureInfo source;
    source.texture = texture;
    wgpu::TexelCopyBufferInfo destination;
    destination.buffer = buffer;
    destination.layout.bytesPerRow = padded_row_bytes;
    destination.layout.rowsPerImage = height;
    const wgpu::Extent3D extent{.width = width, .height = height, .depthOrArrayLayers = 1};
    encoder.CopyTextureToBuffer(&source, &destination, &extent);

    const wgpu::CommandBuffer commands = encoder.Finish();
    StepTimes times;
    queue_.Submit(1, &commands);

    // What the callback says is kept where it outlives this function: given up on after ten
    // seconds, the callback is still called later (when the device goes, at the latest).
    const auto mapped = std::make_shared<bool>(false);
    const auto buffer_size = static_cast<std::size_t>(buffer_descriptor.size);
    const wgpu::Future mapping = buffer.MapAsync(
        wgpu::MapMode::Read, 0, buffer_size, wgpu::CallbackMode::WaitAnyOnly,
        [mapped](wgpu::MapAsyncStatus status, wgpu::StringView) { *mapped = status == wgpu::MapAsyncStatus::Success; });
    constexpr std::uint64_t ten_seconds_ns = 10'000'000'000ULL;
    if (instance_.WaitAny(mapping, ten_seconds_ns) != wgpu::WaitStatus::Success || !*mapped) {
        times("drawing a picture and reading it back (not finished)");
        return std::unexpected("could not read the picture back from the GPU");
    }
    times("drawing a picture and reading it back");

    Image image{.width = width, .height = height, .rgba = std::vector<std::uint8_t>(std::size_t{row_bytes} * height)};
    const auto* padded = static_cast<const std::uint8_t*>(buffer.GetConstMappedRange(0, buffer_size));
    for (std::size_t y = 0; y < height; ++y) {
        const std::uint8_t* in = padded + y * padded_row_bytes;
        std::uint8_t* out = image.rgba.data() + y * row_bytes;
        for (std::size_t x = 0; x < width; ++x, in += 4, out += 4) {
            out[0] = bgra ? in[2] : in[0];
            out[1] = in[1];
            out[2] = bgra ? in[0] : in[2];
            out[3] = 255; // pictures are opaque
        }
    }
    buffer.Unmap();
    instance_.ProcessEvents();
    return image;
}

} // namespace stf::gfx
