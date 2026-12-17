// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input i_data0, i_data1, i_data2, i_data3
$output v_color0

// One segment of a line per instance, four corners each (a triangle strip without vertex data).
//   i_data0, i_data1: the two ends relative to the eye; i_data2, i_data3: their colours

#include "frame.sh"
#include "lines.sh"

void main()
{
	vec4 clip;
	vec4 color;
	line_corner(int(gl_VertexID), i_data0.xyz, i_data2, i_data1.xyz, i_data3, 0.0, u_viewport.z, clip, color);
	gl_Position = for_this_api(clip);
	v_color0 = color;
}
