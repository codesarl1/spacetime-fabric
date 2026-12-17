// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Copies the scene picture into a rectangle of the window, as part of the render pass that
// draws the user interface.

struct Placement {
    rect: vec4<f32>, // left, top, right, bottom in clip coordinates
};

@group(0) @binding(0) var<uniform> placement: Placement;
@group(0) @binding(1) var scene: texture_2d<f32>;
@group(0) @binding(2) var scene_sampler: sampler;

struct BlitVertex {
    @builtin(position) clip: vec4<f32>,
    @location(0) uv: vec2<f32>,
};

@vertex
fn blit_vertex(@builtin(vertex_index) corner: u32) -> BlitVertex {
    // The four corners of a triangle strip; (0, 0) is the top left of the picture.
    let u = f32(corner & 1u);
    let v = f32(corner >> 1u);
    var out: BlitVertex;
    out.clip = vec4<f32>(mix(placement.rect.x, placement.rect.z, u),
                         mix(placement.rect.y, placement.rect.w, v), 0.0, 1.0);
    out.uv = vec2<f32>(u, v);
    return out;
}

@fragment
fn blit_fragment(in: BlitVertex) -> @location(0) vec4<f32> {
    return vec4<f32>(textureSample(scene, scene_sampler, in.uv).rgb, 1.0);
}
