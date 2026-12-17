// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Lines of a given width in pixels. GPUs only draw hairlines natively, so each segment is
// drawn as a quad facing the screen: four corners, two at each end, pushed apart across the
// segment's direction on screen.
//
// The same arithmetic as src/gfx_dawn/shaders/lines.wgsl. Needs frame.sh.

// One corner (0 to 3) of the quad for the segment from a to b, `width` pixels wide.
// `towards_viewer` pulls the line that fraction of its distance (in an orthographic picture:
// of the camera's distance) closer in the depth comparison, without moving it on screen.
void line_corner(int corner, vec3 a_place, vec4 a_color, vec3 b_place, vec4 b_color, float towards_viewer,
                 float width, out vec4 clip, out vec4 color)
{
	vec4 a = to_clip(a_place);
	vec4 b = to_clip(b_place);
	vec4 color_a = a_color;
	vec4 color_b = b_color;

	// In perspective, cut the segment at the near plane; an end behind the camera has no
	// place on screen. Clip w is the distance in front of the eye. (An orthographic picture
	// has a place for every point, and the GPU cuts what is outside it.)
	float near = u_viewport.w;
	if (near > 0.0)
	{
		if (a.w < near && b.w < near)
		{
			clip = vec4(2.0, 2.0, 2.0, 1.0); // outside the picture: nothing is drawn
			color = vec4_splat(0.0);
			return;
		}
		if (a.w < near)
		{
			float t = (near - a.w) / (b.w - a.w);
			a = mix(a, b, t);
			color_a = mix(a_color, b_color, t);
		}
		else if (b.w < near)
		{
			float t = (near - b.w) / (a.w - b.w);
			b = mix(b, a, t);
			color_b = mix(b_color, a_color, t);
		}
	}

	vec2 half_viewport = 0.5 * u_viewport.xy;
	vec2 a_screen = a.xy / a.w * half_viewport;
	vec2 b_screen = b.xy / b.w * half_viewport;
	vec2 along = b_screen - a_screen;
	float length_on_screen = length(along);
	if (length_on_screen > 1.0e-6)
	{
		along = along / length_on_screen;
	}
	else
	{
		along = vec2(1.0, 0.0);
	}
	vec2 across = vec2(-along.y, along.x);

	// Corners 0 and 1 are at end a, 2 and 3 at end b; odd corners are on the left of the segment.
	bool at_b = corner >= 2;
	float side = float(corner & 1) * 2.0 - 1.0;
	vec4 place = a;
	if (at_b)
	{
		place = b;
	}
	vec2 offset = across * (side * 0.5 * width);
	place = vec4(place.xy + offset / half_viewport * place.w, place.zw);

	// In perspective depth is the near distance over the distance in front of the eye, so a
	// factor on z is a fraction of the distance. In an orthographic picture the fraction is
	// of the camera's distance, whose depth is in the frame.
	if (near > 0.0)
	{
		place.z *= 1.0 + towards_viewer;
	}
	else
	{
		place.z -= towards_viewer * near;
	}

	clip = place;
	color = color_a;
	if (at_b)
	{
		color = color_b;
	}
}
