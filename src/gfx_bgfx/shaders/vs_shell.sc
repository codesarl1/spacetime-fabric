// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input a_position, a_normal, a_color0
$output v_normal, v_relative, v_color0, v_ball

// The shells: surfaces on which clocks run equally slow. Where they are was worked out in
// double precision before they came here (see ShellFrame in stf.gfx).
//   a_position: a corner relative to the eye; a_normal: the unit vector square to the shell
//   there; a_color0: the shell's colour, and in its fourth byte the number of the corner's patch

#include "frame.sh"

void main()
{
	gl_Position = for_this_api(to_clip(a_position));
	v_relative = a_position;
	v_normal = a_normal;
	v_color0 = vec4(a_color0.rgb, 1.0);
	v_ball = a_color0.a * 255.0;
}
