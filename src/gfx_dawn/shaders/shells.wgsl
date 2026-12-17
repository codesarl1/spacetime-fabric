// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The shells: surfaces on which clocks run equally slow, as see-through surfaces that add
// their light to the picture. Where they are was worked out in double precision before they
// came here (see ShellFrame in stf.gfx); this decides how bright each place of them is drawn.

struct Shells {
    // The ball of each patch: its centre relative to the eye and its radius.
    balls: array<vec4<f32>, 16>,
    plane_origin: vec4<f32>, // xyz: a point of the plane, relative to the eye; w: how many patches there are
    plane_normal: vec4<f32>, // xyz: the plane's unit normal; w: 1 if the shells are cut open along it
    look: vec4<f32>,         // x: opacity; y: how strongly the line where a shell crosses the plane is drawn
};

@group(3) @binding(0) var<uniform> shells: Shells;

struct ShellVertex {
    @builtin(position) clip: vec4<f32>,
    @location(0) relative: vec3<f32>,
    @location(1) normal: vec3<f32>,
    @location(2) color: vec3<f32>,
    @location(3) ball: f32, // the same at all corners of a triangle
};

@vertex
fn shell_vertex(@location(0) position: vec3<f32>,
                @location(1) normal: vec3<f32>,
                @location(2) color_and_patch: vec4<f32>) -> ShellVertex {
    var out: ShellVertex;
    out.clip = to_clip(position);
    out.relative = position;
    out.normal = normal;
    out.color = color_and_patch.rgb;
    out.ball = color_and_patch.a * 255.0;
    return out;
}

// How much of a patch there is at a distance from the centre of its ball: all of it in the
// core, the inner eight tenths, falling smoothly to nothing at the edge (shell_presence in
// stf.gfx).
fn shell_presence(distance: f32, radius: f32) -> f32 {
    if (radius <= 0.0) {
        return 0.0;
    }
    let t = clamp((distance / radius - 0.8) / 0.2, 0.0, 1.0);
    return 1.0 - t * t * (3.0 - 2.0 * t);
}

@fragment
fn shell_fragment(in: ShellVertex) -> @location(0) vec4<f32> {
    // How far above the plane this place is, and by how much that changes from pixel to pixel.
    let height = dot(in.relative - shells.plane_origin.xyz, shells.plane_normal.xyz);
    let per_pixel = fwidth(height);
    if (shells.plane_normal.w > 0.5 && height > 0.0) {
        discard;
    }

    // The patch's share here: its presence, less what finer patches take of it (shell_share).
    let ball = u32(in.ball + 0.5);
    let own = shells.balls[ball];
    var share = shell_presence(length(in.relative - own.xyz), own.w);
    let count = u32(shells.plane_origin.w);
    for (var i = 0u; i < count; i++) {
        let other = shells.balls[i];
        if (other.w < own.w || (other.w == own.w && i > ball)) {
            share *= 1.0 - shell_presence(length(in.relative - other.xyz), other.w);
        }
    }

    // Bright where the line of sight grazes the shell, a quarter as bright where it is seen
    // face on (shell_brightness).
    let facing = dot(normalize(in.normal), towards_viewer(in.relative));
    let grazing = 1.0 - min(abs(facing), 1.0);
    var brightness = shells.look.x * (0.25 + 0.75 * grazing * grazing);
    // The line in which the shell crosses the plane, a pixel and a half wide.
    let on_plane = 1.0 - smoothstep(0.75, 1.5, abs(height) / max(per_pixel, 1.0e-30));
    brightness = max(brightness, shells.look.y * on_plane);

    // Added to what is there.
    return vec4<f32>(in.color * (share * brightness), 1.0);
}
