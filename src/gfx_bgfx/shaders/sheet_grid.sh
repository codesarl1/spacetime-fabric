// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The grid lines of the sheet's plane, for the sheet and for the flat grid it is compared
// with. Needs sheet_field.sh. The same arithmetic as in src/gfx_dawn/shaders/sheet.wgsl.

// How much of a pixel a grid line covers: `coordinate` counts lines (a line at every whole
// number), `per_pixel` is how much it changes from one pixel to the next.
float grid_line(vec2 coordinate, vec2 per_pixel, float half_width)
{
	vec2 to_line = abs(fract(coordinate - 0.5) - 0.5) / max(per_pixel, vec2_splat(1.0e-12));
	vec2 covered = clamp(vec2_splat(half_width + 0.5) - to_line, vec2_splat(0.0), vec2_splat(1.0));
	// Lines closer together than a few pixels would merge into a shimmer: let them go.
	vec2 sparse = vec2_splat(1.0) - smoothstep(vec2_splat(0.12), vec2_splat(0.45), per_pixel);
	return max(covered.x * sparse.x, covered.y * sparse.y);
}

// How much of a pixel the lines of the grid cover: `fine` counts the finest lines from the
// centre of the sheet along both axes of the plane, `fine_per_pixel` is how much it changes
// from one pixel to the next. Every tenth is a main line, every hundredth one at full strength.
float grid_lines(vec2 fine, vec2 fine_per_pixel)
{
	return max(grid_line(0.01 * fine, 0.01 * fine_per_pixel, 0.6),
	           max(u_sheet[5].z * grid_line(0.1 * fine, 0.1 * fine_per_pixel, 0.6),
	               u_sheet[4].y * grid_line(fine, fine_per_pixel, 0.6)));
}
