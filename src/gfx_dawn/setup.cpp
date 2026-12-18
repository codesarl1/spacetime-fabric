// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Setting the renderer up: the device, the window it presents to, and what draws the scene.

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

DawnRenderer::~DawnRenderer() {
    if (imgui_) {
        ImGui_ImplWGPU_Shutdown();
    }
    if (surface_configured_) {
        surface_.Unconfigure();
    }
}

std::expected<void, std::string> DawnRenderer::initialise(GLFWwindow* window, const RendererOptions& options) {
    const wgpu::InstanceDescriptor descriptor = instance_descriptor();
    StepTimes times;
    native_instance_ = std::make_unique<dawn::native::Instance>(&descriptor);
    instance_ = wgpu::Instance(native_instance_->Get());

    const std::vector<wgpu::Adapter> adapters = find_adapters(*native_instance_, options);
    times("finding the adapters");
    if (adapters.empty()) {
        std::string wanted = options.software ? "software " : "";
        if (options.api != GpuApi::automatic) {
            wanted += std::format("{} ", to_string(options.api));
        }
        return std::unexpected(std::format("no usable {}GPU adapter found", wanted));
    }
    adapter_ = adapters.front();
    adapter_info_ = describe(adapter_);

    wgpu::DeviceDescriptor device_descriptor;
    // Shaders are to compute what they say (RendererOptions::exact_shader_math). Left to
    // itself, Dawn has Metal and Direct3D rearrange and round arithmetic more freely than
    // IEEE 754 does; the sheet's and the lattice's is arranged for single precision as
    // that defines it (see compile).
    static constexpr wgpu::FeatureName exact_arithmetic[] = {wgpu::FeatureName::ShaderModuleCompilationOptions};
    // Without the means to ask, nothing is asked: the GPU then computes as it likes.
    shader_math_ = adapter_.HasFeature(exact_arithmetic[0]) ? options.shader_math : ShaderMath::fast;
    if (shader_math_ != ShaderMath::fast) {
        device_descriptor.requiredFeatureCount = std::size(exact_arithmetic);
        device_descriptor.requiredFeatures = exact_arithmetic;
    }
    device_descriptor.SetUncapturedErrorCallback(
        [](const wgpu::Device&, wgpu::ErrorType, wgpu::StringView message, ErrorLog* log) {
            ++log->count;
            std::println(stderr, "GPU error: {}", std::string_view(message));
        },
        errors_.get());
    device_descriptor.SetDeviceLostCallback(
        wgpu::CallbackMode::AllowSpontaneous,
        [](const wgpu::Device&, wgpu::DeviceLostReason reason, wgpu::StringView message, ErrorLog* log) {
            // Destroying the device at shutdown is reported here too; that is not an error.
            if (reason != wgpu::DeviceLostReason::Destroyed && reason != wgpu::DeviceLostReason::CallbackCancelled) {
                ++log->count;
                std::println(stderr, "GPU device lost: {}", std::string_view(message));
            }
        },
        errors_.get());
    device_ = adapter_.CreateDevice(&device_descriptor);
    if (device_ == nullptr) {
        return std::unexpected(std::format("could not create a GPU device on {}", adapter_info_.device));
    }
    queue_ = device_.GetQueue();
    times("creating the device");

    create_scene_resources();
    times("creating what draws the scene");
    if (window != nullptr) {
        if (auto attached = attach_to_window(window, options); !attached) {
            return attached;
        }
        times("attaching to the window");
    }
    instance_.ProcessEvents();
    if (errors_->count > 0) {
        return std::unexpected("the GPU rejected the renderer's shaders or pipelines (see the messages above)");
    }
    return {};
}

DawnRenderer::Shader DawnRenderer::compile(std::initializer_list<std::string_view> keys) const {
    std::string source;
    for (const std::string_view key : keys) {
        source += shader_text(key);
    }
    const auto module = [&](bool strict) {
        wgpu::ShaderSourceWGSL wgsl;
        wgsl.code = std::string_view(source);
        wgpu::ShaderModuleCompilationOptions strictness;
        strictness.strictMath = true;
        if (strict) {
            wgsl.nextInChain = &strictness;
        }
        wgpu::ShaderModuleDescriptor descriptor;
        descriptor.nextInChain = &wgsl;
        descriptor.label = *(keys.end() - 1);
        return device_.CreateShaderModule(&descriptor);
    };
    const bool places = as_written(shader_math_, true);
    const bool colours = as_written(shader_math_, false);
    Shader shader{.vertex = module(places), .fragment = nullptr};
    shader.fragment = colours == places ? shader.vertex : module(colours);
    return shader;
}

wgpu::Buffer DawnRenderer::make_buffer(wgpu::BufferUsage usage, std::uint64_t size) const {
    wgpu::BufferDescriptor descriptor;
    descriptor.usage = usage | wgpu::BufferUsage::CopyDst;
    descriptor.size = size;
    return device_.CreateBuffer(&descriptor);
}

void DawnRenderer::create_scene_resources() {
    // The per-frame constants, visible to every scene shader.
    frame_buffer_ = make_buffer(wgpu::BufferUsage::Uniform, sizeof(FrameUniforms));

    wgpu::BindGroupLayoutEntry frame_entry;
    frame_entry.binding = 0;
    frame_entry.visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
    frame_entry.buffer.type = wgpu::BufferBindingType::Uniform;
    frame_entry.buffer.minBindingSize = sizeof(FrameUniforms);
    wgpu::BindGroupLayoutDescriptor layout_descriptor;
    layout_descriptor.entryCount = 1;
    layout_descriptor.entries = &frame_entry;
    const wgpu::BindGroupLayout frame_layout = device_.CreateBindGroupLayout(&layout_descriptor);

    wgpu::BindGroupEntry frame_binding;
    frame_binding.binding = 0;
    frame_binding.buffer = frame_buffer_;
    frame_binding.size = sizeof(FrameUniforms);
    wgpu::BindGroupDescriptor group_descriptor;
    group_descriptor.layout = frame_layout;
    group_descriptor.entryCount = 1;
    group_descriptor.entries = &frame_binding;
    frame_bind_group_ = device_.CreateBindGroup(&group_descriptor);

    // The sheet, for the shaders that draw it or draw on it. Always bound; without a sheet
    // in the frame nothing reads it.
    sheet_buffer_ = make_buffer(wgpu::BufferUsage::Uniform, sizeof(SheetUniforms));
    const SheetUniforms no_sheet{};
    queue_.WriteBuffer(sheet_buffer_, 0, &no_sheet, sizeof(no_sheet));

    wgpu::BindGroupLayoutEntry sheet_entry;
    sheet_entry.binding = 0;
    sheet_entry.visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
    sheet_entry.buffer.type = wgpu::BufferBindingType::Uniform;
    sheet_entry.buffer.minBindingSize = sizeof(SheetUniforms);
    layout_descriptor.entries = &sheet_entry;
    const wgpu::BindGroupLayout sheet_layout = device_.CreateBindGroupLayout(&layout_descriptor);

    wgpu::BindGroupEntry sheet_binding;
    sheet_binding.binding = 0;
    sheet_binding.buffer = sheet_buffer_;
    sheet_binding.size = sizeof(SheetUniforms);
    group_descriptor.layout = sheet_layout;
    group_descriptor.entries = &sheet_binding;
    sheet_bind_group_ = device_.CreateBindGroup(&group_descriptor);

    // The lattice, for the shader that draws it. Always bound, like the sheet.
    lattice_buffer_ = make_buffer(wgpu::BufferUsage::Uniform, sizeof(LatticeUniforms));
    const LatticeUniforms no_lattice{};
    queue_.WriteBuffer(lattice_buffer_, 0, &no_lattice, sizeof(no_lattice));

    wgpu::BindGroupLayoutEntry lattice_entry;
    lattice_entry.binding = 0;
    lattice_entry.visibility = wgpu::ShaderStage::Vertex;
    lattice_entry.buffer.type = wgpu::BufferBindingType::Uniform;
    lattice_entry.buffer.minBindingSize = sizeof(LatticeUniforms);
    layout_descriptor.entries = &lattice_entry;
    const wgpu::BindGroupLayout lattice_layout = device_.CreateBindGroupLayout(&layout_descriptor);

    wgpu::BindGroupEntry lattice_binding;
    lattice_binding.binding = 0;
    lattice_binding.buffer = lattice_buffer_;
    lattice_binding.size = sizeof(LatticeUniforms);
    group_descriptor.layout = lattice_layout;
    group_descriptor.entries = &lattice_binding;
    lattice_bind_group_ = device_.CreateBindGroup(&group_descriptor);

    // The shells, for the shader that colours them. Always bound, like the sheet.
    shell_buffer_ = make_buffer(wgpu::BufferUsage::Uniform, sizeof(ShellUniforms));
    const ShellUniforms no_shells{};
    queue_.WriteBuffer(shell_buffer_, 0, &no_shells, sizeof(no_shells));

    wgpu::BindGroupLayoutEntry shell_entry;
    shell_entry.binding = 0;
    shell_entry.visibility = wgpu::ShaderStage::Fragment;
    shell_entry.buffer.type = wgpu::BufferBindingType::Uniform;
    shell_entry.buffer.minBindingSize = sizeof(ShellUniforms);
    layout_descriptor.entries = &shell_entry;
    const wgpu::BindGroupLayout shell_layout = device_.CreateBindGroupLayout(&layout_descriptor);

    wgpu::BindGroupEntry shell_binding;
    shell_binding.binding = 0;
    shell_binding.buffer = shell_buffer_;
    shell_binding.size = sizeof(ShellUniforms);
    group_descriptor.layout = shell_layout;
    group_descriptor.entries = &shell_binding;
    shell_bind_group_ = device_.CreateBindGroup(&group_descriptor);

    const wgpu::BindGroupLayout layouts[] = {frame_layout, sheet_layout, lattice_layout, shell_layout};
    wgpu::PipelineLayoutDescriptor pipeline_layout_descriptor;
    pipeline_layout_descriptor.bindGroupLayoutCount = std::size(layouts);
    pipeline_layout_descriptor.bindGroupLayouts = layouts;
    const wgpu::PipelineLayout pipeline_layout = device_.CreatePipelineLayout(&pipeline_layout_descriptor);

    // The sphere every body is drawn with.
    const Mesh sphere = unit_icosphere(4);
    sphere_index_count_ = static_cast<std::uint32_t>(sphere.indices.size());
    const std::uint64_t vertex_bytes = sphere.positions.size() * sizeof(sphere.positions[0]);
    const std::uint64_t index_bytes = sphere.indices.size() * sizeof(sphere.indices[0]);
    sphere_vertices_ = make_buffer(wgpu::BufferUsage::Vertex, vertex_bytes);
    sphere_indices_ = make_buffer(wgpu::BufferUsage::Index, index_bytes);
    queue_.WriteBuffer(sphere_vertices_, 0, sphere.positions.data(), vertex_bytes);
    queue_.WriteBuffer(sphere_indices_, 0, sphere.indices.data(), index_bytes);

    StepTimes times;
    create_sphere_pipeline(pipeline_layout);
    times("the pipeline for spheres");
    create_sheet_pipelines(pipeline_layout);
    times("the pipelines for the sheet and its flat grid");
    line_pipeline_ = create_line_pipeline(pipeline_layout, "line_vertex");
    times("the pipeline for lines");
    line_on_sheet_pipeline_ = create_line_pipeline(pipeline_layout, "line_on_sheet_vertex");
    times("the pipeline for lines on the sheet");
    lattice_pipeline_ = create_line_pipeline(pipeline_layout, "lattice_vertex");
    times("the pipeline for the lattice");
    create_shell_pipeline(pipeline_layout);
    times("the pipeline for shells");
}

std::expected<void, std::string> DawnRenderer::attach_to_window(GLFWwindow* window, const RendererOptions& options) {
    surface_ = wgpu::glfw::CreateSurfaceForWindow(instance_, window);
    if (surface_ == nullptr) {
        return std::unexpected("could not create a drawing surface for the window");
    }
    wgpu::SurfaceCapabilities capabilities;
    surface_.GetCapabilities(adapter_, &capabilities);
    surface_configuration_.device = device_;
    surface_configuration_.format = choose_surface_format(capabilities);
    surface_configuration_.presentMode = choose_present_mode(capabilities, options.vsync);
    if (surface_configuration_.format == wgpu::TextureFormat::Undefined) {
        return std::unexpected("the window offers no 8-bit colour format to draw to");
    }

    if (ImGui::GetCurrentContext() == nullptr) {
        return std::unexpected("a Dear ImGui context must exist before a renderer is attached to a window");
    }
    ImGui_ImplWGPU_InitInfo imgui;
    imgui.Device = device_.Get();
    imgui.NumFramesInFlight = 3;
    imgui.RenderTargetFormat = static_cast<WGPUTextureFormat>(surface_configuration_.format);
    imgui.DepthStencilFormat = WGPUTextureFormat_Undefined;
    if (!ImGui_ImplWGPU_Init(&imgui)) {
        return std::unexpected("could not set up the user interface's rendering");
    }
    imgui_ = true;

    create_blit_pipeline();
    return {};
}

void DawnRenderer::create_blit_pipeline() {
    placement_buffer_ = make_buffer(wgpu::BufferUsage::Uniform, 4 * sizeof(float));
    wgpu::SamplerDescriptor sampler_descriptor; // nearest: the picture is shown pixel for pixel
    scene_sampler_ = device_.CreateSampler(&sampler_descriptor);

    wgpu::BindGroupLayoutEntry entries[3];
    entries[0].binding = 0;
    entries[0].visibility = wgpu::ShaderStage::Vertex;
    entries[0].buffer.type = wgpu::BufferBindingType::Uniform;
    entries[1].binding = 1;
    entries[1].visibility = wgpu::ShaderStage::Fragment;
    entries[1].texture.sampleType = wgpu::TextureSampleType::Float;
    entries[1].texture.viewDimension = wgpu::TextureViewDimension::e2D;
    entries[2].binding = 2;
    entries[2].visibility = wgpu::ShaderStage::Fragment;
    entries[2].sampler.type = wgpu::SamplerBindingType::Filtering;
    wgpu::BindGroupLayoutDescriptor layout_descriptor;
    layout_descriptor.entryCount = std::size(entries);
    layout_descriptor.entries = entries;
    blit_layout_ = device_.CreateBindGroupLayout(&layout_descriptor);

    wgpu::PipelineLayoutDescriptor pipeline_layout_descriptor;
    pipeline_layout_descriptor.bindGroupLayoutCount = 1;
    pipeline_layout_descriptor.bindGroupLayouts = &blit_layout_;

    const Shader shader = compile({"blit"});
    wgpu::ColorTargetState target;
    target.format = surface_configuration_.format;
    wgpu::FragmentState fragment;
    fragment.module = shader.fragment;
    fragment.entryPoint = "blit_fragment";
    fragment.targetCount = 1;
    fragment.targets = &target;

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = "blit";
    descriptor.layout = device_.CreatePipelineLayout(&pipeline_layout_descriptor);
    descriptor.vertex.module = shader.vertex;
    descriptor.vertex.entryPoint = "blit_vertex";
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleStrip;
    descriptor.primitive.cullMode = wgpu::CullMode::None;
    descriptor.fragment = &fragment;
    blit_pipeline_ = device_.CreateRenderPipeline(&descriptor);
}

} // namespace stf::gfx
