// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What every scene shader starts with: the per-frame constants and helpers.
//
// Positions arrive relative to the camera's eye, in world axes and metres. They were made
// relative in double precision on the CPU; from here on single precision is enough.

struct Frame {
    view_rotation: mat4x4<f32>, // world axes to eye axes
    projection: mat4x4<f32>,    // reversed depth: 1 at the near plane, 0 at infinity or the far plane
    light: vec4<f32>,           // xyz: position relative to the eye; w: 1 if there is a light
    // Width, height and line width in pixels. w says how depth goes with distance. Positive:
    // a perspective picture, w is the near distance [m] and depth is it over the distance in
    // front of the eye. Negative: an orthographic picture, and depth falls by -w for every
    // camera's distance further away.
    viewport: vec4<f32>,
};

@group(0) @binding(0) var<uniform> frame: Frame;

fn to_clip(relative_to_eye: vec3<f32>) -> vec4<f32> {
    return frame.projection * (frame.view_rotation * vec4<f32>(relative_to_eye, 1.0));
}

// The unit vector from a point (given relative to the eye) towards the viewer. In perspective
// the viewer is at the eye. In an orthographic picture every line of sight has the camera's
// direction, and the viewer is the same way from everywhere: along z of the eye's axes, which
// the camera looks down.
fn towards_viewer(relative_to_eye: vec3<f32>) -> vec3<f32> {
    if (frame.viewport.w < 0.0) {
        return (vec4<f32>(0.0, 0.0, 1.0, 0.0) * frame.view_rotation).xyz; // that axis, in world axes
    }
    return normalize(-relative_to_eye);
}

// How much farther from the viewer one point is than another [m], both given relative to the
// eye: by their distances from the eye in perspective, along the camera's direction in an
// orthographic picture.
fn farther_than(position: vec3<f32>, other: vec3<f32>) -> f32 {
    if (frame.viewport.w < 0.0) {
        return -dot(position - other, towards_viewer(position));
    }
    return length(position) - length(other);
}

// Colours are authored, and stored in the picture, as non-linear sRGB values. Light is added
// up in linear values.
fn to_linear(c: vec3<f32>) -> vec3<f32> {
    let low = c / 12.92;
    let high = pow((c + vec3<f32>(0.055)) / 1.055, vec3<f32>(2.4));
    return select(high, low, c <= vec3<f32>(0.04045));
}

fn to_srgb(c: vec3<f32>) -> vec3<f32> {
    let low = c * 12.92;
    let high = 1.055 * pow(max(c, vec3<f32>(0.0)), vec3<f32>(1.0 / 2.4)) - vec3<f32>(0.055);
    return select(high, low, c <= vec3<f32>(0.0031308));
}
