// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input v_local

// The flat grid's lines; see vs_flat_grid.sc.

#include "frame.sh"
#include "sheet_field.sh"
#include "sheet_grid.sh"

void main()
{
	vec2 fine = (v_local - u_sheet[17].xy) / u_sheet[4].x;
	float lines = grid_lines(fine, fwidth(fine));
	// It ends where the sheet does.
	float fade = 1.0 - smoothstep(0.55 * u_sheet[0].w, u_sheet[0].w, length(v_local));
	if (lines * fade < 0.004)
	{
		discard;
	}

	// Where the sheet has hardly left the plane its own lines are these: only where it has
	// sunk away is there something to compare.
	int patch_index = sheet_patch_at(v_local);
	float depth = sheet_depth(sheet_field(patch_index, v_local - sheet_patch_place(patch_index).xy).x);
	float apart = clamp(depth / max(u_sheet[5].w, 1.0e-30), 0.0, 1.0);
	float away = apart * apart * (3.0 - 2.0 * apart);

	STF_EXACT vec4 shown = vec4(0.96, 0.84, 0.62, u_sheet[3].w * lines * fade * away);
	gl_FragColor = shown;
}
