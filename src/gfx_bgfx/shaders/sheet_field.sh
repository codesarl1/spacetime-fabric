// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sheet: a surface over a plane, pushed down where clocks run slow. This part is shared
// by everything that needs to know where the sheet is: the sheet itself, and lines drawn on it.
//
// The depth at a point is depth_scale * f(value), f(x) = x or ln(1 + x), where
//
//   value = (clock slowing - trend - floor) / reference,   clock slowing = sum of GM / (c^2 r)
//
// and inside a body of radius R the term is GM (3 R^2 - r^2) / (2 c^2 R^3). The trend is a
// linear function of position (see SheetDescription::trend); often it is zero. Single precision
// cannot hold that sum directly: near a planet the Sun's term is the largest by far and nearly
// constant, and the planet's own well would be lost in its rounding. So the mesh is made of
// patches, each with the value at its centre worked out in double precision on the CPU
// ("baseline"), and only the difference from there is computed here.
//
// The same arithmetic as src/gfx_dawn/shaders/sheet_field.wgsl. bgfx passes shaders nothing
// but vectors of four floats, so what is a structure there is a list of vectors here, and
// the counts and switches are floats holding whole numbers.

uniform vec4 u_sheet[18];
// [0] xyz: centre of the sheet relative to the eye; w: radius of the sheet
// [1] xyz: unit normal of the plane; w: depth scale
// [2] xyz: unit vector in the plane; w: the deepest depth in view
// [3] xyz: the other one; w: strength of the flat grid
// [4] x: spacing of the grid lines; y: strength of those between the main ones; z: of all; w: opacity of the sheet
// [5] xy: slope of the trend taken off the value, along the plane's axes; z: strength of the main grid lines;
//     w: depth of the sheet from which the flat grid has its full strength
// [6] what the sheet fades into at its edge
// [7] rings, sectors, masses, patches
// [8] logarithmic, flatten, shading
// [9..12] radius of each mass
// [13..16] radius each is drawn with, if larger: see on_sheet
// [17] xy: where two full-strength grid lines cross, in the plane, relative to the centre

uniform vec4 u_sheet_patches[374];
// 22 vectors for each of 17 patches:
// [0] xy: centre in the plane, relative to the origin; z, w: inner and outer radius
// [1] x: value at the centre
// [2..17] per mass, relative to the centre: along u, along v, height; GM / (c^2 reference)
// [18..21] per mass: (distance from the centre)^2 - (its radius)^2

int sheet_masses() { return int(u_sheet[7].z + 0.5); }
int sheet_patches() { return int(u_sheet[7].w + 0.5); }
bool sheet_logarithmic() { return u_sheet[8].x > 0.5; }

vec4 sheet_patch_place(int patch_index) { return u_sheet_patches[22 * patch_index]; }
vec4 sheet_patch_source(int patch_index, int i) { return u_sheet_patches[22 * patch_index + 2 + i]; }

// Whether a patch takes the part of a mass whole, rather than as its difference from its
// value at the centre of the patch: when that centre is inside the body (edge < 0) and the
// body is small in the patch. The part is then left out of the patch's baseline. At the
// centre of a neutron star or a black hole it is ten million times the range of a sheet that
// shows the star's companion too: as a difference, it would be that of two numbers single
// precision holds to a few parts in a thousand of the range.
bool sheet_takes_whole(float edge, float radius, float outer_radius)
{
	return edge < 0.0 && radius < 0.5 * outer_radius;
}

// At the point `local` of the plane, given relative to the centre of patch `patch_index`:
// x: the value; yz: its slope along the plane's two axes. With `placed`, as if each body the
// patch takes whole had the radius it is drawn with, if that is larger: see on_sheet.
vec3 sheet_field_as(int patch_index, vec2 local, bool placed)
{
	float value = u_sheet_patches[22 * patch_index + 1].x - dot(u_sheet[5].xy, local);
	vec2 slope = -u_sheet[5].xy;
	int count = sheet_masses();
	float outer_radius = sheet_patch_place(patch_index).w;
	for (int i = 0; i < count; i++)
	{
		vec4 source = sheet_patch_source(patch_index, i);
		float edge = u_sheet_patches[22 * patch_index + 18 + i / 4][i % 4];
		float radius = u_sheet[9 + i / 4][i % 4];
		vec2 offset = local - source.xy;
		float height2 = source.z * source.z;
		if (sheet_takes_whole(edge, radius, outer_radius))
		{
			float size = radius;
			if (placed)
			{
				size = max(radius, u_sheet[13 + i / 4][i % 4]);
			}
			float whole2 = dot(offset, offset) + height2; // exact enough: the mass is by the centre
			if (whole2 < size * size)
			{
				value += source.w * ((3.0 * size * size - whole2) / (2.0 * size * size) / size);
				slope -= source.w * (offset / size) / (size * size);
			}
			else
			{
				float whole = sqrt(whole2);
				value += source.w / whole;
				slope -= source.w * (offset / whole) / whole2;
			}
			continue;
		}
		float r0 = sqrt(dot(source.xy, source.xy) + height2); // from the centre of the patch to the mass
		float r = sqrt(dot(offset, offset) + height2);        // from this point to the mass
		// r0^2 - r^2 and R^2 - r^2, without subtracting large numbers from each other.
		float difference = dot(local, 2.0 * source.xy - local);
		float inside = difference - edge;
		float twice_square = 2.0 * radius * radius;

		// 1/r - 1/r0 = (r0^2 - r^2) / ((r0 + r) r r0) outside the body, (r0^2 - r^2) / (2 R^3)
		// inside it, and across its surface the piece on either side. Divisions one at a time:
		// the product of three distances would overflow at the scale of the solar system, and
		// so would the cube of the radius of a black hole of billions of solar masses.
		float term = 0.0;
		if (inside > 0.0) // this point is inside the body
		{
			if (edge < 0.0)
			{
				term = difference / twice_square / radius;
			}
			else
			{
				term = inside / twice_square / radius + edge / ((r0 + radius) * radius) / r0;
			}
			slope -= source.w * (offset / radius) / (radius * radius);
		}
		else
		{
			if (edge >= 0.0)
			{
				term = difference / ((r0 + r) * r) / r0;
			}
			else
			{
				term = inside / ((r + radius) * radius) / r + edge / twice_square / radius;
			}
			slope -= source.w * (offset / r) / (r * r);
		}
		value += source.w * term;
	}
	return vec3(value, slope.x, slope.y);
}

vec3 sheet_field(int patch_index, vec2 local)
{
	return sheet_field_as(patch_index, local, false);
}

// Depth [m] for a value.
float sheet_depth(float value)
{
	float x = max(value, 0.0);
	if (sheet_logarithmic())
	{
		return u_sheet[1].w * log(1.0 + x);
	}
	return u_sheet[1].w * x;
}

// How fast depth grows with the value.
float sheet_depth_rate(float value)
{
	if (value <= 0.0)
	{
		return 0.0;
	}
	if (sheet_logarithmic())
	{
		return u_sheet[1].w / (1.0 + value);
	}
	return u_sheet[1].w;
}

// The patch to work in at a point of the plane (given relative to the centre of the sheet):
// the smallest one that contains it. Close to a body that is far from the centre of the sheet,
// only the body's own patch has the numbers to tell how far from the body the point is.
int sheet_patch_at(vec2 in_plane)
{
	int best = 0;
	float best_radius = sheet_patch_place(0).w;
	int patches = sheet_patches();
	for (int k = 1; k < patches; k++)
	{
		vec4 place = sheet_patch_place(k);
		if (place.w < best_radius && distance(in_plane, place.xy) < place.w)
		{
			best = k;
			best_radius = place.w;
		}
	}
	return best;
}

// 1/r, or what continues it inside a uniform sphere of the given radius; r2 is r squared.
float inside_or_out(float r2, float radius)
{
	if (r2 >= radius * radius)
	{
		return inversesqrt(r2);
	}
	return (3.0 * radius * radius - r2) / (2.0 * radius * radius) / radius; // no cube: it could overflow
}

// Where a thing at `place` (relative to the eye) is drawn when it is placed on the sheet:
// moved down by the depth of the sheet at its foot in the plane, and onto the sheet itself
// if the sheet flattens.
//
// A body may be drawn larger than it is (as a dot, when it would be too small to see); its
// well is then narrower than it looks. Within the radius a body is drawn with, things are
// placed as if the body had that radius, so that they stay with the dot and do not follow a
// well thinner than a pixel to its bottom.
vec3 on_sheet(vec3 place)
{
	vec3 from_origin = place - u_sheet[0].xyz;
	vec2 in_plane = vec2(dot(from_origin, u_sheet[2].xyz), dot(from_origin, u_sheet[3].xyz));
	int patch_index = sheet_patch_at(in_plane);
	vec2 local = in_plane - sheet_patch_place(patch_index).xy;
	float value = sheet_field_as(patch_index, local, true).x;

	int count = sheet_masses();
	float outer_radius = sheet_patch_place(patch_index).w;
	for (int i = 0; i < count; i++)
	{
		float radius = u_sheet[9 + i / 4][i % 4];
		float drawn = u_sheet[13 + i / 4][i % 4];
		vec4 source = sheet_patch_source(patch_index, i);
		vec2 offset = local - source.xy;
		float r2 = dot(offset, offset) + source.z * source.z;
		if (sheet_takes_whole(u_sheet_patches[22 * patch_index + 18 + i / 4][i % 4], radius, outer_radius))
		{
			continue; // already as drawn
		}
		if (drawn > radius && r2 < drawn * drawn)
		{
			value += source.w * (inside_or_out(r2, drawn) - inside_or_out(r2, radius));
		}
	}

	float down = sheet_depth(value);
	if (u_sheet[8].y > 0.5)
	{
		down += dot(from_origin, u_sheet[1].xyz);
	}
	return place - down * u_sheet[1].xyz;
}
