// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input a_position, i_data0, i_data1, i_data2
$output v_normal, v_relative, v_color0, v_emissive

// Bodies: one unit sphere mesh, drawn once per body.
//   a_position: a point of the unit sphere; also its normal
//   i_data0: centre relative to the eye, radius; i_data1: colour; i_data2: x is 1 if it glows

#include "frame.sh"

void main()
{
	vec3 relative = i_data0.xyz + i_data0.w * a_position;
	gl_Position = for_this_api(to_clip(relative));
	v_normal = a_position;
	v_relative = relative;
	v_color0 = i_data1;
	v_emissive = i_data2.x;
}
