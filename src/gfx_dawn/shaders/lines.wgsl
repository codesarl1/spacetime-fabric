// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Lines of a given width in pixels. GPUs only draw hairlines natively, so each segment is
// drawn as a quad facing the screen: four corners, two at each end, pushed apart across the
// segment's direction on screen.

struct LineVertex {
    @builtin(position) clip: vec4<f32>,
    @location(0) color: vec4<f32>,
};

// One corner of the quad for the segment from a to b, `width` pixels wide. `towards_viewer`
// pulls the line that fraction of its distance (in an orthographic picture: of the camera's
// distance) closer in the depth comparison, without moving it on screen.
fn line_corner(corner: u32, a_position: vec3<f32>, a_color: vec4<f32>, b_position: vec3<f32>, b_color: vec4<f32>,
               towards_viewer: f32, width: f32) -> LineVertex {
    var out: LineVertex;
    var a = to_clip(a_position);
    var b = to_clip(b_position);
    var color_a = a_color;
    var color_b = b_color;

    // In perspective, cut the segment at the near plane; an end behind the camera has no
    // place on screen. Clip w is the distance in front of the eye. (An orthographic picture
    // has a place for every point, and the GPU cuts what is outside it.)
    let near = frame.viewport.w;
    if (near > 0.0) {
        if (a.w < near && b.w < near) {
            out.clip = vec4<f32>(2.0, 2.0, 2.0, 1.0); // outside the picture: nothing is drawn
            out.color = vec4<f32>(0.0);
            return out;
        }
        if (a.w < near) {
            let t = (near - a.w) / (b.w - a.w);
            a = mix(a, b, t);
            color_a = mix(a_color, b_color, t);
        } else if (b.w < near) {
            let t = (near - b.w) / (a.w - b.w);
            b = mix(b, a, t);
            color_b = mix(b_color, a_color, t);
        }
    }

    let half_viewport = 0.5 * frame.viewport.xy;
    let a_screen = a.xy / a.w * half_viewport;
    let b_screen = b.xy / b.w * half_viewport;
    var along = b_screen - a_screen;
    let length_on_screen = length(along);
    if (length_on_screen > 1.0e-6) {
        along = along / length_on_screen;
    } else {
        along = vec2<f32>(1.0, 0.0);
    }
    let across = vec2<f32>(-along.y, along.x);

    // Corners 0 and 1 are at end a, 2 and 3 at end b; odd corners are on the left of the segment.
    let at_b = corner >= 2u;
    let side = f32(corner & 1u) * 2.0 - 1.0;
    var position = a;
    if (at_b) {
        position = b;
    }
    let offset = across * (side * 0.5 * width);
    position = vec4<f32>(position.xy + offset / half_viewport * position.w, position.zw);

    // In perspective depth is the near distance over the distance in front of the eye, so a
    // factor on z is a fraction of the distance. In an orthographic picture the fraction is
    // of the camera's distance, whose depth is in the frame.
    if (near > 0.0) {
        position.z *= 1.0 + towards_viewer;
    } else {
        position.z -= towards_viewer * near;
    }

    out.clip = position;
    out.color = color_a;
    if (at_b) {
        out.color = color_b;
    }
    return out;
}

@vertex
fn line_vertex(@builtin(vertex_index) corner: u32,
               @location(0) a_position: vec3<f32>, @location(1) a_color: vec4<f32>,
               @location(2) b_position: vec3<f32>, @location(3) b_color: vec4<f32>) -> LineVertex {
    return line_corner(corner, a_position, a_color, b_position, b_color, 0.0, frame.viewport.z);
}

// A line on the sheet: its points are moved onto the sheet first. The sheet's mesh only
// approximates the surface the line lies on exactly, so the line is drawn a little closer
// than it is; otherwise the mesh would swallow parts of it.
@vertex
fn line_on_sheet_vertex(@builtin(vertex_index) corner: u32,
                        @location(0) a_position: vec3<f32>, @location(1) a_color: vec4<f32>,
                        @location(2) b_position: vec3<f32>, @location(3) b_color: vec4<f32>) -> LineVertex {
    return line_corner(corner, on_sheet(a_position), a_color, on_sheet(b_position), b_color, 0.004, frame.viewport.z);
}

@fragment
fn line_fragment(in: LineVertex) -> @location(0) vec4<f32> {
    return in.color;
}
