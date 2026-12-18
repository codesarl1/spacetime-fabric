// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input v_normal, v_relative, v_color0, v_ball

// The shells, as see-through surfaces that add their light to the picture. This is the same
// arithmetic as src/gfx_dawn/shaders/shells.wgsl, in bgfx's shader language.

#include "frame.sh"

// The ball of each patch: its centre relative to the eye and its radius.
uniform vec4 u_shell_balls[16];
// 0: a point of the plane, relative to the eye; w: how many patches there are
// 1: the plane's unit normal; w: 1 if the shells are cut open along it
// 2: x: opacity; y: how strongly the line where a shell crosses the plane is drawn
uniform vec4 u_shell_look[3];

// How much of a patch there is at a distance from the centre of its ball: all of it in the
// core, the inner eight tenths, falling smoothly to nothing at the edge (shell_presence in
// stf.gfx).
float shell_presence(float distance, float radius)
{
	if (radius <= 0.0)
	{
		return 0.0;
	}
	float t = clamp((distance / radius - 0.8) / 0.2, 0.0, 1.0);
	return 1.0 - t * t * (3.0 - 2.0 * t);
}

void main()
{
	// How far above the plane this place is, and by how much that changes from pixel to pixel.
	float height = dot(v_relative - u_shell_look[0].xyz, u_shell_look[1].xyz);
	float per_pixel = fwidth(height);
	if (u_shell_look[1].w > 0.5 && height > 0.0)
	{
		discard;
	}

	// The patch's share here: its presence, less what finer patches take of it (shell_share).
	int ball = int(v_ball + 0.5);
	vec4 own = u_shell_balls[ball];
	float share = shell_presence(length(v_relative - own.xyz), own.w);
	int count = int(u_shell_look[0].w + 0.5);
	for (int i = 0; i < 16; ++i)
	{
		vec4 other = u_shell_balls[i];
		if (i < count && (other.w < own.w || (other.w == own.w && i > ball)))
		{
			share *= 1.0 - shell_presence(length(v_relative - other.xyz), other.w);
		}
	}

	// Bright where the line of sight grazes the shell, a quarter as bright where it is seen
	// face on (shell_brightness).
	float facing = dot(normalize(v_normal), towards_viewer(v_relative));
	float grazing = 1.0 - min(abs(facing), 1.0);
	float brightness = u_shell_look[2].x * (0.25 + 0.75 * grazing * grazing);
	// The line in which the shell crosses the plane, a pixel and a half wide.
	float on_plane = 1.0 - smoothstep(0.75, 1.5, abs(height) / max(per_pixel, 1.0e-30));
	brightness = max(brightness, u_shell_look[2].y * on_plane);

	// Added to what is there.
	STF_EXACT vec4 shown = vec4(v_color0.rgb * (share * brightness), 1.0);
	gl_FragColor = shown;
}
