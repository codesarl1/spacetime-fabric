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
//
// This is the same arithmetic as src/gfx_dawn/shaders/frame.wgsl, in bgfx's shader language.

#include <bgfx_shader.sh>

// Exact arithmetic with Direct3D. bgfx's shaderc compiles these shaders for it without the
// compiler's IEEE strictness, and has no switch for it: a multiplication and an addition may
// be fused and sums regrouped, which moves the sheet by pixels where it is deep. A value
// declared STF_EXACT is computed as written (HLSL's precise), and so is everything it is
// computed from. With Metal the renderer asks for the same when it hands bgfx a shader.
#if BGFX_SHADER_LANGUAGE_HLSL
#	define STF_EXACT precise
#else
#	define STF_EXACT
#endif

uniform mat4 u_view_rotation; // world axes to eye axes
uniform mat4 u_projection;    // reversed depth: 1 at the near plane, 0 at infinity or the far plane
uniform vec4 u_light;         // xyz: position relative to the eye; w: 1 if there is a light
// Width, height and line width in pixels. w says how depth goes with distance. Positive: a
// perspective picture, w is the near distance [m] and depth is it over the distance in front
// of the eye. Negative: an orthographic picture, and depth falls by -w for every camera's
// distance further away.
uniform vec4 u_viewport;

vec4 to_clip(vec3 relative_to_eye)
{
	return mul(u_projection, mul(u_view_rotation, vec4(relative_to_eye, 1.0)));
}

// The last step of every vertex shader. The projection puts depth between 0 and 1, which is
// what every API but OpenGL takes as it is; OpenGL wants -1 to 1 and maps that back to 0 to 1.
// Where a vertex lands is computed exactly (STF_EXACT).
vec4 for_this_api(vec4 position)
{
	STF_EXACT vec4 clip = position;
#if BGFX_SHADER_LANGUAGE_GLSL
	clip.z = 2.0 * clip.z - clip.w;
#endif
	return clip;
}

// The unit vector from a point (given relative to the eye) towards the viewer. In perspective
// the viewer is at the eye. In an orthographic picture every line of sight has the camera's
// direction, and the viewer is the same way from everywhere: along z of the eye's axes, which
// the camera looks down.
vec3 towards_viewer(vec3 relative_to_eye)
{
	if (u_viewport.w < 0.0)
	{
		return mul(vec4(0.0, 0.0, 1.0, 0.0), u_view_rotation).xyz; // that axis, in world axes
	}
	return normalize(-relative_to_eye);
}

// How much farther from the viewer one point is than another [m], both given relative to the
// eye: by their distances from the eye in perspective, along the camera's direction in an
// orthographic picture.
float farther_than(vec3 position, vec3 other)
{
	if (u_viewport.w < 0.0)
	{
		return -dot(position - other, towards_viewer(position));
	}
	return length(position) - length(other);
}

// Colours are authored, and stored in the picture, as non-linear sRGB values. Light is added
// up in linear values.
vec3 to_linear(vec3 c)
{
	vec3 low = c / 12.92;
	vec3 high = pow((c + vec3_splat(0.055)) / 1.055, vec3_splat(2.4));
	return mix(high, low, step(c, vec3_splat(0.04045)));
}

vec3 to_srgb(vec3 c)
{
	vec3 low = c * 12.92;
	vec3 high = 1.055 * pow(max(c, vec3_splat(0.0)), vec3_splat(1.0 / 2.4)) - vec3_splat(0.055);
	return mix(high, low, step(c, vec3_splat(0.0031308)));
}
