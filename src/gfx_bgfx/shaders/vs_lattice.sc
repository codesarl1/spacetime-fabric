// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$output v_color0

// No vertex data at all: each instance is one straight piece of one line of the lattice, and
// which follows from its number. Pieces 0 to pieces - 1 make up the first line, and so on;
// lines run along x, then y, then z, through the nodes (i, j) spacings from the centre across
// their direction.

#include "frame.sh"
#include "lines.sh"
#include "lattice.sh"

void main()
{
	int piece_index = int(gl_InstanceID);
	int each_side = int(u_lattice[3].x + 0.5);
	int across = 2 * each_side + 1;
	int pieces = int(u_lattice[3].y + 0.5);
	int piece = piece_index % pieces;
	int which = piece_index / pieces; // the line this piece belongs to
	int i = which % across - each_side;
	int j = (which / across) % across - each_side;
	int direction = which / (across * across);

	float spacing = u_lattice[1].x;
	float half_length = float(each_side) * spacing;
	float step_length = 2.0 * half_length / float(pieces);
	float along = -half_length + float(piece) * step_length;
	vec3 a = vec3(along, float(i) * spacing, float(j) * spacing);
	vec3 b = vec3(along + step_length, a.y, a.z);
	if (direction == 1)
	{
		a = a.zxy;
		b = b.zxy;
	}
	else if (direction == 2)
	{
		a = a.yzx;
		b = b.yzx;
	}

	// Lines through nodes at odd multiples of the spacing are the ones that go when the
	// spacing doubles; they fade out before that.
	float strength = 1.0;
	if ((i & 1) != 0 || (j & 1) != 0)
	{
		strength = u_lattice[1].y;
	}
	// (No early return: for Direct3D, bgfx makes main a function that returns its outputs.)
	if (strength <= 0.0 || (length(a) >= 1.0 && length(b) >= 1.0))
	{
		gl_Position = for_this_api(vec4(2.0, 2.0, 2.0, 1.0)); // outside the picture
		v_color0 = vec4_splat(0.0);
	}
	else
	{
		vec3 start_place;
		vec4 start_color;
		lattice_end(a, strength, start_place, start_color);
		vec3 end_place;
		vec4 end_color;
		lattice_end(b, strength, end_place, end_color);

		vec4 clip;
		vec4 color;
		line_corner(int(gl_VertexID), start_place, start_color, end_place, end_color, 0.0, u_lattice[1].z, clip,
		            color);
		gl_Position = for_this_api(clip);
		v_color0 = color;
	}
}
