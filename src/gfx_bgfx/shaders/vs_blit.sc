// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$output v_texcoord0

// Copies the scene picture into a rectangle of the window, in the middle of drawing the user
// interface. Four corners of a triangle strip, without vertex data.

#include <bgfx_shader.sh>

uniform vec4 u_placement; // left, top, right, bottom in clip coordinates
uniform vec4 u_picture;   // x: 1 if the picture's first row is its bottom one (OpenGL)

void main()
{
	// (0, 0) is the top left of the picture.
	int corner = int(gl_VertexID);
	float u = float(corner & 1);
	float v = float(corner >> 1);
	gl_Position = vec4(mix(u_placement.x, u_placement.z, u), mix(u_placement.y, u_placement.w, v), 0.0, 1.0);
	v_texcoord0 = vec2(u, mix(v, 1.0 - v, u_picture.x));
}
