// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input i_data0, i_data1, i_data2, i_data3
$output v_color0

// A line on the sheet: its points are moved onto the sheet first. The sheet's mesh only
// approximates the surface the line lies on exactly, so the line is drawn a little closer
// than it is; otherwise the mesh would swallow parts of it.

#include "frame.sh"
#include "sheet_field.sh"
#include "lines.sh"

void main()
{
	vec4 clip;
	vec4 color;
	line_corner(int(gl_VertexID), on_sheet(i_data0.xyz), i_data2, on_sheet(i_data1.xyz), i_data3, 0.004,
	            u_viewport.z, clip, color);
	gl_Position = for_this_api(clip);
	v_color0 = color;
}
