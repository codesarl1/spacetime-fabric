// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The lattice: a grid of lines in three dimensions, regular in flat space, each node drawn
// nearer the masses by as much as there is more space around them than flat space has.
//
// For one body, the node at the distance rho of the flat lattice is drawn at the distance r
// at which the ball around the body holds as much space as the ball out to the node holds in
// flat space:
//
//   outside the body:  rho^3 = r^3 + 3 a (r^2 - R^2 / 5)
//   inside it:         rho^3 = r^3 + 3 a (r^3 / R - r^5 / (5 R^3))
//
// with a the amplitude of the body's pull and R its radius. The bodies pull one after
// another, the lightest first. (LatticeMap in stf.spacetime is the same in double precision;
// tests/renderers/test_renderer_lattice.cpp compares the two.)
//
// Lengths here are in units of the lattice's radius, and places are relative to its centre.
// What is worked out for each node is how far it is drawn from where the centre is drawn,
// never where it is: a body far outside the picture moves the whole of it a long way, and the
// picture is in how that differs from node to node.
//
// The same arithmetic as src/gfx_dawn/shaders/lattice.wgsl. Needs frame.sh.

uniform vec4 u_lattice[52];
// [0] xyz: where the centre of the lattice is drawn, relative to the eye [m]; w: its radius [m]
// [1] x: spacing; y: strength of the lines at odd multiples of it; z: width [pixels]; w: opacity
// [2] x: floor; y: reference; z: 1 / ln(1 + (top - floor) / reference)
// [3] x: lines each side of the centre; y: pieces per line; z: bodies; w: what the colour shows
// then three vectors for each of 16 bodies:
// [0] xyz: the centre of the lattice, when this body's turn comes, relative to where it pulls towards; w: its amplitude
// [1] x: the body's radius; y: how far it pulls the centre of the lattice
// [2] xyz: the body relative to where the centre of the lattice is drawn; w: its weight in the colouring

int lattice_bodies() { return int(u_lattice[3].z + 0.5); }

// How much nearer the body the node at the distance rho is drawn: rho - r. Accurate relative
// to itself everywhere: far from the body, where it is a tiny part of rho, and close in, where
// it is nearly all of it.
float lattice_shift(float rho, float a, float radius)
{
	if (a <= 0.0 || rho <= 0.0)
	{
		return 0.0;
	}
	if (radius > 0.0)
	{
		float x = rho / radius;
		if (x * x * x < 1.0 + 2.4 * a / radius)
		{
			// Inside the body. The left side of r^3 (1 + 3 a / R) - 3 a r^5 / (5 R^3) = rho^3
			// rises and curves upwards, and this start is above the answer: Newton's method
			// comes down to it without overshooting, from within a tenth of it.
			float k = 1.0 + 3.0 * a / radius;
			float bend = a / (radius * radius * radius);
			float rho3 = rho * rho * rho;
			float r = min(radius, rho / pow(1.0 + 2.4 * a / radius, 1.0 / 3.0));
			for (int i = 0; i < 6; i++)
			{
				float r2 = r * r;
				r -= (r * r2 * (k - 0.6 * bend * r2) - rho3) / (r2 * (3.0 * k - 3.0 * bend * r2));
			}
			return rho - r;
		}
	}

	// Outside: t^3 + 3 t^2 = q^3 for t = r / a, where q^3 = (rho^3 + 3 a R^2 / 5) / a^3.
	// `grow` is how much the body's size adds to rho before the cube root is taken.
	float e = 0.6 * (a / rho) * (radius / rho) * (radius / rho);
	float c = pow(1.0 + e, 1.0 / 3.0);
	float grow = rho * e / (c * c + c + 1.0);
	float q = (rho + grow) / a;
	float nearer = 0.0; // q - t
	if (q > 40.0)
	{
		// Far away: t = q - 1 + 1/q - 2/(3 q^2) + 2/(3 q^4) - ...
		float inverse = 1.0 / q;
		nearer = 1.0 - inverse + (2.0 / 3.0) * inverse * inverse
		         - (2.0 / 3.0) * inverse * inverse * inverse * inverse;
	}
	else
	{
		float q3 = q * q * q;
		float t = 0.0;
		if (q3 > 4.0)
		{
			// t = q / (1 + 3 / t)^(1/3): each round leaves at most a quarter of the error.
			t = q - 1.0 + 1.0 / q;
			for (int i = 0; i < 12; i++)
			{
				t = q / pow(1.0 + 3.0 / t, 1.0 / 3.0);
			}
		}
		else
		{
			// Close in: t = q^(3/2) / sqrt(3 + t), an eighth of the error at most.
			float p = sqrt(q3);
			t = p / sqrt(3.0);
			for (int i = 0; i < 8; i++)
			{
				t = p / sqrt(3.0 + t);
			}
		}
		nearer = q - t;
	}
	return a * nearer - grow;
}

// How one body's pull moves a node relative to the centre of the lattice. `center` is the
// centre relative to where the body pulls towards and `node` the node relative to the centre.
vec3 lattice_pull(vec3 center, vec3 node, float a, float radius, float center_shift)
{
	vec3 from_body = center + node;
	float rho0 = length(center);
	float rho1 = length(from_body);
	float shift1 = lattice_shift(rho1, a, radius);
	float r0 = rho0 - center_shift;
	float r1 = rho1 - shift1;

	if (rho0 < 8.0 || r0 <= radius || r1 <= radius)
	{
		// The body is in or near the lattice: its pull on the node less its pull on the centre.
		vec3 moved = vec3_splat(0.0);
		if (rho1 > 0.0)
		{
			moved -= (shift1 / rho1) * from_body;
		}
		if (rho0 > 0.0)
		{
			moved += (center_shift / rho0) * center;
		}
		return moved;
	}

	// The body is far away. Its pull on the node and on the centre are nearly the same, and
	// each may be far larger than the lattice: their difference has to be worked out without
	// subtracting one from the other. With h = -(rho - r) the pull is h n, and
	//
	//   h1 n1 - h0 n0 = (h1 - h0) n1 + h0 (n1 - n0)
	//
	// where rho1 - rho0 follows from the difference of the squares, n1 - n0 from that, and
	// h1 - h0 from the equation above taken at both places and subtracted.
	vec3 n0 = center / rho0;
	float further = dot(2.0 * center + node, node) / (rho1 + rho0); // rho1 - rho0
	float numerator = shift1 * (rho1 + r1 + rho0) + center_shift * (rho0 + r0 + r1) - 3.0 * a * (r1 + r0);
	float pulled_more = further * numerator / (r1 * r1 + r1 * r0 + r0 * r0 + 3.0 * a * (r1 + r0)); // h1 - h0
	return pulled_more * (from_body / rho1) - center_shift * (node - n0 * further) / rho1;
}

// Where the node at `regular` (its place in the regular lattice of flat space) is drawn; both relative to the centre of the lattice.
vec3 lattice_node(vec3 regular)
{
	vec3 node = regular;
	int count = lattice_bodies();
	for (int i = 0; i < count; i++)
	{
		vec4 pull = u_lattice[4 + 3 * i];
		vec4 shape = u_lattice[5 + 3 * i];
		if (pull.w > 0.0)
		{
			node += lattice_pull(pull.xyz, node, pull.w, shape.x, shape.y);
		}
	}
	return node;
}

// How bright the lattice is at a place (relative to where its centre is drawn): 0 to 1.
float lattice_brightness(vec3 place)
{
	int count = lattice_bodies();
	float slowing = 0.0;
	vec3 diagonal = vec3_splat(0.0); // of the tidal tensor: xx, yy, zz
	vec3 rest = vec3_splat(0.0);     // xy, xz, yz
	for (int i = 0; i < count; i++)
	{
		vec4 body = u_lattice[6 + 3 * i];
		vec3 offset = place - body.xyz;
		float weight = body.w;
		float radius = u_lattice[5 + 3 * i].x;
		float r = length(offset);
		if (r < radius)
		{
			// Inside a body, as within a uniform sphere.
			slowing += weight * (3.0 * radius * radius - r * r) / (2.0 * radius * radius * radius);
			diagonal += vec3_splat(weight / radius / radius / radius);
		}
		else if (r > 0.0)
		{
			vec3 n = offset / r;
			slowing += weight / r;
			float strength = weight / r / r / r; // one division at a time: the cube could overflow
			diagonal += strength * (vec3_splat(1.0) - 3.0 * n * n);
			rest -= 3.0 * strength * vec3(n.x * n.y, n.x * n.z, n.y * n.z);
		}
		else
		{
			return 1.0; // at a point mass
		}
	}
	float value = slowing;
	if (u_lattice[3].w < 0.5)
	{
		value = sqrt(dot(diagonal, diagonal) + 2.0 * dot(rest, rest));
	}
	return clamp(log(1.0 + max(value - u_lattice[2].x, 0.0) / u_lattice[2].y) * u_lattice[2].z, 0.0, 1.0);
}

// One end of a piece of a line: where it is drawn relative to the eye, and its colour.
void lattice_end(vec3 regular, float strength, out vec3 place, out vec4 color)
{
	vec3 node = lattice_node(regular);
	place = u_lattice[0].xyz + u_lattice[0].w * node;

	float brightness = lattice_brightness(node);
	// Blue where spacetime is nearly flat, warm and bright where it is not.
	vec3 quiet = vec3(0.40, 0.56, 0.95);
	vec3 strong = vec3(1.0, 0.86, 0.55);
	// The lattice is a ball: it fades out towards its edge.
	float fade = 1.0 - smoothstep(0.55, 1.0, length(regular));
	// Lines on the near side of the ball are drawn stronger than those on the far side: it
	// is what lets the eye sort a lattice into near and far. Full strength where the ball
	// is nearest the viewer, four tenths where it is farthest.
	float behind = clamp(farther_than(place, u_lattice[0].xyz) / u_lattice[0].w, -1.0, 1.0);
	float depth = 0.7 - 0.3 * behind;
	color = vec4(mix(quiet, strong, brightness), u_lattice[1].w * strength * fade * depth * (0.7 + 0.3 * brightness));
}
