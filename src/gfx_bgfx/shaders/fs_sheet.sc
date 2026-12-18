// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input v_local

#include "frame.sh"
#include "sheet_field.sh"
#include "sheet_grid.sh"

uniform vec4 u_patch; // x: the number of the patch being drawn

void main()
{
	int patch_index = int(u_patch.x + 0.5);
	vec4 place = sheet_patch_place(patch_index);
	vec2 in_plane = place.xy + v_local;

	// Grid lines along both axes of the plane, counted from where the grid is anchored.
	vec2 fine = (in_plane - u_sheet[17].xy) / u_sheet[4].x;
	float lines = u_sheet[4].z * grid_lines(fine, fwidth(fine));

	// A finer patch replaces the coarser ones where it is, apart from a narrow overlap that
	// keeps the joint closed.
	int patches = sheet_patches();
	for (int k = 0; k < patches; k++)
	{
		vec4 other = sheet_patch_place(k);
		bool finer = other.w < place.w || (other.w == place.w && k > patch_index);
		if (k != patch_index && finer && distance(in_plane, other.xy) < 0.97 * other.w)
		{
			discard;
		}
	}

	vec3 field = sheet_field(patch_index, v_local);
	float depth = sheet_depth(field.x);

	if (u_sheet[8].z > 0.5)
	{
		// Depth as a fraction of the deepest: coarsely in red, and its place within each 64th
		// in green and blue, as two triangle waves a quarter of a period apart. All three vary
		// smoothly, so smoothing of edges, which averages neighbouring values, leaves them readable.
		if (length(in_plane) > u_sheet[0].w)
		{
			discard;
		}
		float fraction = clamp(depth / u_sheet[2].w, 0.0, 1.0);
		float phase = 64.0 * fraction;
		STF_EXACT vec4 coded = vec4(fraction, abs(2.0 * fract(phase) - 1.0), abs(2.0 * fract(phase + 0.25) - 1.0), 1.0);
		gl_FragColor = coded;
		return;
	}

	// The sheet fades out towards its edge.
	float fade = 1.0 - smoothstep(0.55 * u_sheet[0].w, u_sheet[0].w, length(in_plane));
	if (fade < 0.004)
	{
		discard;
	}

	// The surface is height = -depth over the plane, so its normal leans along the slope of depth.
	vec2 slope = sheet_depth_rate(field.x) * field.yz;
	vec3 normal = normalize(slope.x * u_sheet[2].xyz + slope.y * u_sheet[3].xyz + u_sheet[1].xyz);
	// Lit by a lamp fixed above the plane and to one side, so that slopes show whatever the
	// camera does. The sheet is a graph, not an object in the scene: the Sun does not light it.
	vec3 to_lamp = normalize(0.45 * u_sheet[2].xyz + 0.3 * u_sheet[3].xyz + 0.84 * u_sheet[1].xyz);
	float light = 0.38 + 0.62 * max(dot(normal, to_lamp), 0.0);
	if (!gl_FrontFacing)
	{
		light = 0.5; // the underside
	}

	float deep = clamp(depth / u_sheet[2].w, 0.0, 1.0);
	vec3 surface = mix(to_linear(vec3(0.10, 0.15, 0.26)), to_linear(vec3(0.36, 0.17, 0.45)), deep) * light;
	vec3 line_color = to_linear(vec3(0.55, 0.70, 0.95)) * (0.55 + 0.45 * light);
	vec3 color = mix(surface, line_color, 0.8 * lines);
	// Grid lines stay solid when the surface between them is made more transparent.
	float opacity = mix(u_sheet[4].w, max(u_sheet[4].w, 0.9), lines);
	STF_EXACT vec4 shown = vec4(to_srgb(color), fade * opacity);
	gl_FragColor = shown;
}
