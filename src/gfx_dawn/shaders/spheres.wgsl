// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Bodies: one unit sphere mesh, drawn once per body.

struct SphereVertex {
    @builtin(position) clip: vec4<f32>,
    @location(0) normal: vec3<f32>,
    @location(1) relative: vec3<f32>,
    @location(2) color: vec4<f32>,
    @location(3) @interpolate(flat) emissive: f32,
};

@vertex
fn sphere_vertex(@location(0) unit: vec3<f32>,          // a point of the unit sphere; also its normal
                 @location(1) center_radius: vec4<f32>, // per body
                 @location(2) color: vec4<f32>,
                 @location(3) material: vec4<f32>) -> SphereVertex {
    var out: SphereVertex;
    let relative = center_radius.xyz + center_radius.w * unit;
    out.clip = to_clip(relative);
    out.normal = unit;
    out.relative = relative;
    out.color = color;
    out.emissive = material.x;
    return out;
}

@fragment
fn sphere_fragment(in: SphereVertex) -> @location(0) vec4<f32> {
    let normal = normalize(in.normal);
    let to_viewer = towards_viewer(in.relative);
    // Without a light in the scene, bodies are lit from the camera.
    var to_light = to_viewer;
    if (frame.light.w > 0.5) {
        to_light = normalize(frame.light.xyz - in.relative);
    }
    let base = to_linear(in.color.rgb);
    let ambient = 0.06; // keeps night sides from vanishing against the background
    let lit = base * (ambient + (1.0 - ambient) * max(dot(normal, to_light), 0.0));
    // A glowing body: full brightness at the centre of its disc, darker towards the limb.
    let glowing = base * (0.6 + 0.4 * max(dot(normal, to_viewer), 0.0));
    return vec4<f32>(to_srgb(mix(lit, glowing, in.emissive)), 1.0);
}
