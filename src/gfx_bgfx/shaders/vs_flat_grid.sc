// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$output v_local

// The flat grid: the same grid lines as the sheet's in the plane itself, at the level depth
// is measured from. It is where the sheet would lie with no well in it, each line straight
// above the line of the sheet that it becomes: something to compare the sheet with. One
// square that holds the whole sheet.

#include "frame.sh"
#include "sheet_field.sh"

void main()
{
	int index = int(gl_VertexID);
	vec2 corner = vec2(float(index % 2), float(index / 2)) * 2.0 - 1.0;
	vec2 in_plane = u_sheet[0].w * corner;

	gl_Position = for_this_api(to_clip(u_sheet[0].xyz + in_plane.x * u_sheet[2].xyz + in_plane.y * u_sheet[3].xyz));
	v_local = in_plane; // relative to the centre of the sheet
}
