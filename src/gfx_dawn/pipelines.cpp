// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The pipelines that draw the scene: bodies, lines, the sheet, the lattice and the shells.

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

void DawnRenderer::create_shell_pipeline(const wgpu::PipelineLayout& layout) {
    const Shader shader = compile({"frame", "shells"});

    const wgpu::VertexAttribute attributes[] = {
        {.format = wgpu::VertexFormat::Float32x3, .offset = offsetof(ShellVertex, position), .shaderLocation = 0},
        {.format = wgpu::VertexFormat::Float32x3, .offset = offsetof(ShellVertex, normal), .shaderLocation = 1},
        {.format = wgpu::VertexFormat::Unorm8x4,
         .offset = offsetof(ShellVertex, color_and_patch),
         .shaderLocation = 2}};
    const wgpu::VertexBufferLayout buffers[] = {{.stepMode = wgpu::VertexStepMode::Vertex,
                                                 .arrayStride = sizeof(ShellVertex),
                                                 .attributeCount = std::size(attributes),
                                                 .attributes = attributes}};

    // Light added to what is there. The picture itself stays opaque.
    wgpu::BlendState blend;
    blend.color = {.operation = wgpu::BlendOperation::Add,
                   .srcFactor = wgpu::BlendFactor::One,
                   .dstFactor = wgpu::BlendFactor::One};
    blend.alpha = {.operation = wgpu::BlendOperation::Add,
                   .srcFactor = wgpu::BlendFactor::Zero,
                   .dstFactor = wgpu::BlendFactor::One};
    wgpu::ColorTargetState target;
    target.format = scene_format;
    target.blend = &blend;
    wgpu::FragmentState fragment;
    fragment.module = shader.fragment;
    fragment.entryPoint = "shell_fragment";
    fragment.targetCount = 1;
    fragment.targets = &target;

    // Hidden behind bodies; a shell hides nothing itself.
    wgpu::DepthStencilState depth;
    depth.format = depth_format;
    depth.depthWriteEnabled = wgpu::OptionalBool::False;
    depth.depthCompare = wgpu::CompareFunction::GreaterEqual;

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = "shells";
    descriptor.layout = layout;
    descriptor.vertex.module = shader.vertex;
    descriptor.vertex.entryPoint = "shell_vertex";
    descriptor.vertex.bufferCount = std::size(buffers);
    descriptor.vertex.buffers = buffers;
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleList;
    descriptor.primitive.cullMode = wgpu::CullMode::None; // seen from both sides
    descriptor.depthStencil = &depth;
    descriptor.multisample.count = scene_samples;
    descriptor.fragment = &fragment;
    prepare(descriptor, shell_pipeline_, "the shells");
}

void DawnRenderer::create_sphere_pipeline(const wgpu::PipelineLayout& layout) {
    const Shader shader = compile({"frame", "spheres"});

    const wgpu::VertexAttribute mesh_attributes[] = {
        {.format = wgpu::VertexFormat::Float32x3, .offset = 0, .shaderLocation = 0}};
    const wgpu::VertexAttribute instance_attributes[] = {
        {.format = wgpu::VertexFormat::Float32x4, .offset = offsetof(SphereInstance, center), .shaderLocation = 1},
        {.format = wgpu::VertexFormat::Float32x4, .offset = offsetof(SphereInstance, color), .shaderLocation = 2},
        {.format = wgpu::VertexFormat::Float32x4, .offset = offsetof(SphereInstance, emissive), .shaderLocation = 3}};
    const wgpu::VertexBufferLayout buffers[] = {{.stepMode = wgpu::VertexStepMode::Vertex,
                                                 .arrayStride = 3 * sizeof(float),
                                                 .attributeCount = std::size(mesh_attributes),
                                                 .attributes = mesh_attributes},
                                                {.stepMode = wgpu::VertexStepMode::Instance,
                                                 .arrayStride = sizeof(SphereInstance),
                                                 .attributeCount = std::size(instance_attributes),
                                                 .attributes = instance_attributes}};

    wgpu::ColorTargetState target;
    target.format = scene_format;
    wgpu::FragmentState fragment;
    fragment.module = shader.fragment;
    fragment.entryPoint = "sphere_fragment";
    fragment.targetCount = 1;
    fragment.targets = &target;

    wgpu::DepthStencilState depth;
    depth.format = depth_format;
    depth.depthWriteEnabled = wgpu::OptionalBool::True;
    depth.depthCompare = wgpu::CompareFunction::Greater; // reversed depth: nearer is larger

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = "spheres";
    descriptor.layout = layout;
    descriptor.vertex.module = shader.vertex;
    descriptor.vertex.entryPoint = "sphere_vertex";
    descriptor.vertex.bufferCount = std::size(buffers);
    descriptor.vertex.buffers = buffers;
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleList;
    descriptor.primitive.frontFace = wgpu::FrontFace::CCW;
    descriptor.primitive.cullMode = wgpu::CullMode::Back;
    descriptor.depthStencil = &depth;
    descriptor.multisample.count = scene_samples;
    descriptor.fragment = &fragment;
    prepare(descriptor, sphere_pipeline_, "the bodies");
}

wgpu::BlendState DawnRenderer::blend_over() {
    wgpu::BlendState blend;
    blend.color = {.operation = wgpu::BlendOperation::Add,
                   .srcFactor = wgpu::BlendFactor::SrcAlpha,
                   .dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha};
    blend.alpha = {.operation = wgpu::BlendOperation::Add,
                   .srcFactor = wgpu::BlendFactor::Zero,
                   .dstFactor = wgpu::BlendFactor::One};
    return blend;
}

void DawnRenderer::create_sheet_pipelines(const wgpu::PipelineLayout& layout) {
    const Shader shader = compile({"frame", "sheet_field", "sheet"});

    // Drawn twice: its depth alone, then its colour wherever its depth is the one written,
    // which is its nearest surface (see render_scene).
    for (const bool depth_only : {true, false}) {
        const wgpu::BlendState blend = blend_over();
        wgpu::ColorTargetState target;
        target.format = scene_format;
        target.blend = &blend;
        target.writeMask = depth_only ? wgpu::ColorWriteMask::None : wgpu::ColorWriteMask::All;
        wgpu::FragmentState fragment; // also for the depth: it cuts the holes and the edge
        fragment.module = shader.fragment;
        fragment.entryPoint = "sheet_fragment";
        fragment.targetCount = 1;
        fragment.targets = &target;

        wgpu::DepthStencilState depth;
        depth.format = depth_format;
        depth.depthWriteEnabled = depth_only ? wgpu::OptionalBool::True : wgpu::OptionalBool::False;
        depth.depthCompare = depth_only ? wgpu::CompareFunction::Greater : wgpu::CompareFunction::Equal;

        // No vertex buffers: the shader works the mesh out from the number of each vertex.
        // Seen from both sides.
        wgpu::RenderPipelineDescriptor descriptor;
        descriptor.label = depth_only ? "sheet depth" : "sheet";
        descriptor.layout = layout;
        descriptor.vertex.module = shader.vertex;
        descriptor.vertex.entryPoint = "sheet_vertex";
        descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleList;
        descriptor.primitive.frontFace = wgpu::FrontFace::CCW;
        descriptor.primitive.cullMode = wgpu::CullMode::None;
        descriptor.depthStencil = &depth;
        descriptor.multisample.count = scene_samples;
        descriptor.fragment = &fragment;
        prepare(descriptor, depth_only ? sheet_depth_pipeline_ : sheet_pipeline_,
                depth_only ? "the sheet (its depth)" : "the sheet");
    }

    // The flat grid: translucent lines, hidden behind what is nearer and hiding nothing.
    const wgpu::BlendState blend = blend_over();
    wgpu::ColorTargetState target;
    target.format = scene_format;
    target.blend = &blend;
    wgpu::FragmentState fragment;
    fragment.module = shader.fragment;
    fragment.entryPoint = "flat_grid_fragment";
    fragment.targetCount = 1;
    fragment.targets = &target;

    wgpu::DepthStencilState depth;
    depth.format = depth_format;
    depth.depthWriteEnabled = wgpu::OptionalBool::False;
    depth.depthCompare = wgpu::CompareFunction::GreaterEqual;

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = "flat grid";
    descriptor.layout = layout;
    descriptor.vertex.module = shader.vertex;
    descriptor.vertex.entryPoint = "flat_grid_vertex";
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleStrip;
    descriptor.primitive.cullMode = wgpu::CullMode::None;
    descriptor.depthStencil = &depth;
    descriptor.multisample.count = scene_samples;
    descriptor.fragment = &fragment;
    prepare(descriptor, flat_grid_pipeline_, "the flat grid");
}

void DawnRenderer::create_line_pipeline(const wgpu::PipelineLayout& layout, std::string_view vertex_entry,
                                        wgpu::RenderPipeline& pipeline, std::string_view what) {
    const Shader shader = compile({"frame", "sheet_field", "lines", "lattice"});
    const bool from_points = vertex_entry != "lattice_vertex"; // the lattice's lines are worked out by the shader

    // Both ends of a segment come from the same array of points.
    const wgpu::VertexAttribute start_attributes[] = {
        {.format = wgpu::VertexFormat::Float32x3, .offset = offsetof(LinePoint, position), .shaderLocation = 0},
        {.format = wgpu::VertexFormat::Unorm8x4, .offset = offsetof(LinePoint, color), .shaderLocation = 1}};
    const wgpu::VertexAttribute end_attributes[] = {
        {.format = wgpu::VertexFormat::Float32x3, .offset = offsetof(LinePoint, position), .shaderLocation = 2},
        {.format = wgpu::VertexFormat::Unorm8x4, .offset = offsetof(LinePoint, color), .shaderLocation = 3}};
    const wgpu::VertexBufferLayout buffers[] = {{.stepMode = wgpu::VertexStepMode::Instance,
                                                 .arrayStride = sizeof(LinePoint),
                                                 .attributeCount = std::size(start_attributes),
                                                 .attributes = start_attributes},
                                                {.stepMode = wgpu::VertexStepMode::Instance,
                                                 .arrayStride = sizeof(LinePoint),
                                                 .attributeCount = std::size(end_attributes),
                                                 .attributes = end_attributes}};

    // Lines may be translucent (trails fade out).
    const wgpu::BlendState blend = blend_over();
    wgpu::ColorTargetState target;
    target.format = scene_format;
    target.blend = &blend;
    wgpu::FragmentState fragment;
    fragment.module = shader.fragment;
    fragment.entryPoint = "line_fragment";
    fragment.targetCount = 1;
    fragment.targets = &target;

    // Hidden behind bodies, but a translucent line does not hide what is behind it.
    wgpu::DepthStencilState depth;
    depth.format = depth_format;
    depth.depthWriteEnabled = wgpu::OptionalBool::False;
    depth.depthCompare = wgpu::CompareFunction::GreaterEqual;

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = vertex_entry;
    descriptor.layout = layout;
    descriptor.vertex.module = shader.vertex;
    descriptor.vertex.entryPoint = vertex_entry;
    descriptor.vertex.bufferCount = from_points ? std::size(buffers) : 0;
    descriptor.vertex.buffers = from_points ? buffers : nullptr;
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleStrip;
    descriptor.primitive.cullMode = wgpu::CullMode::None;
    descriptor.depthStencil = &depth;
    descriptor.multisample.count = scene_samples;
    descriptor.fragment = &fragment;
    prepare(descriptor, pipeline, what);
}

} // namespace stf::gfx
