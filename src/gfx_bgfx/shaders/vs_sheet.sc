// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$output v_local

// The sheet's surface. Its mesh has no vertex data: each patch is a polar grid whose points
// are worked out here from their number, and pushed down by the depth at that point.
//
// The mesh only decides where the surface is sampled. What is drawn at each pixel (the
// shading, the grid lines, the colour) is worked out again for that pixel from the exact
// field, so a coarse mesh costs smoothness of the outline, not detail.
//
// The sheet is drawn twice (first its depth alone) with this one shader, so that both times
// every vertex lands in exactly the same place.

#include "frame.sh"
#include "sheet_field.sh"

uniform vec4 u_patch; // x: the number of the patch being drawn

void main()
{
	int index = int(gl_VertexID);
	int patch_index = int(u_patch.x + 0.5);
	int rings = int(u_sheet[7].x + 0.5);
	int sectors = int(u_sheet[7].y + 0.5);
	vec4 place = sheet_patch_place(patch_index);

	// Rings spaced logarithmically from the inner to the outer radius; the last point is the centre.
	vec2 local = vec2(0.0, 0.0);
	if (index < rings * sectors)
	{
		int ring = index / sectors;
		int sector = index % sectors;
		float radius = place.z * pow(place.w / place.z, float(ring) / float(rings - 1));
		float angle = 6.283185307179586 * float(sector) / float(sectors);
		local = radius * vec2(cos(angle), sin(angle));
	}

	float depth = sheet_depth(sheet_field(patch_index, local).x);
	vec2 in_plane = place.xy + local;
	vec3 relative = u_sheet[0].xyz + in_plane.x * u_sheet[2].xyz + in_plane.y * u_sheet[3].xyz
	                - depth * u_sheet[1].xyz;

	gl_Position = for_this_api(to_clip(relative));
	v_local = local;
}
