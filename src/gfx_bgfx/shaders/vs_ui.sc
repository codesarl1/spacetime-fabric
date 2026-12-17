// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input a_position, a_texcoord0, a_color0
$output v_color0, v_texcoord0

// Dear ImGui's triangles: positions in its screen coordinates, colours as authored.

#include <bgfx_shader.sh>

uniform vec4 u_screen; // xy: scale, zw: offset from ImGui's screen coordinates to clip coordinates

void main()
{
	gl_Position = vec4(a_position.xy * u_screen.xy + u_screen.zw, 0.0, 1.0);
	v_texcoord0 = a_texcoord0;
	v_color0 = a_color0;
}
