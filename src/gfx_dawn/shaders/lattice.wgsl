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
// tests/gfx_dawn/test_dawn_lattice.cpp compares the two.)
//
// Lengths here are in units of the lattice's radius, and places are relative to its centre.
// What is worked out for each node is how far it is drawn from where the centre is drawn,
// never where it is: a body far outside the picture moves the whole of it a long way, and the
// picture is in how that differs from node to node.

struct LatticeSource {
    pull: vec4<f32>,  // xyz: the centre of the lattice, when this body's turn comes, relative to where it pulls towards; w: its amplitude
    shape: vec4<f32>, // x: the body's radius; y: how far it pulls the centre of the lattice
    place: vec4<f32>, // xyz: the body relative to where the centre of the lattice is drawn; w: its weight in the colouring
};

struct Lattice {
    center: vec4<f32>, // xyz: where the centre of the lattice is drawn, relative to the eye [m]; w: its radius [m]
    lines: vec4<f32>,  // x: spacing; y: strength of the lines at odd multiples of it; z: width [pixels]; w: opacity
    color: vec4<f32>,  // x: floor; y: reference; z: 1 / ln(1 + (top - floor) / reference)
    counts: vec4<u32>, // x: lines each side of the centre; y: pieces per line; z: bodies; w: what the colour shows
    sources: array<LatticeSource, 16>,
};

@group(2) @binding(0) var<uniform> lattice: Lattice;

// How much nearer the body the node at the distance rho is drawn: rho - r. Accurate relative
// to itself everywhere: far from the body, where it is a tiny part of rho, and close in, where
// it is nearly all of it.
fn lattice_shift(rho: f32, a: f32, radius: f32) -> f32 {
    if (a <= 0.0 || rho <= 0.0) {
        return 0.0;
    }
    if (radius > 0.0) {
        let x = rho / radius;
        if (x * x * x < 1.0 + 2.4 * a / radius) {
            // Inside the body. The left side of r^3 (1 + 3 a / R) - 3 a r^5 / (5 R^3) = rho^3
            // rises and curves upwards, and this start is above the answer: Newton's method
            // comes down to it without overshooting, from within a tenth of it.
            let k = 1.0 + 3.0 * a / radius;
            let bend = a / (radius * radius * radius);
            let rho3 = rho * rho * rho;
            var r = min(radius, rho / pow(1.0 + 2.4 * a / radius, 1.0 / 3.0));
            for (var i = 0; i < 6; i++) {
                let r2 = r * r;
                r -= (r * r2 * (k - 0.6 * bend * r2) - rho3) / (r2 * (3.0 * k - 3.0 * bend * r2));
            }
            return rho - r;
        }
    }

    // Outside: t^3 + 3 t^2 = q^3 for t = r / a, where q^3 = (rho^3 + 3 a R^2 / 5) / a^3.
    // `grow` is how much the body's size adds to rho before the cube root is taken.
    let e = 0.6 * (a / rho) * (radius / rho) * (radius / rho);
    let c = pow(1.0 + e, 1.0 / 3.0);
    let grow = rho * e / (c * c + c + 1.0);
    let q = (rho + grow) / a;
    var nearer = 0.0; // q - t
    if (q > 40.0) {
        // Far away: t = q - 1 + 1/q - 2/(3 q^2) + 2/(3 q^4) - ...
        let i = 1.0 / q;
        nearer = 1.0 - i + (2.0 / 3.0) * i * i - (2.0 / 3.0) * i * i * i * i;
    } else {
        let q3 = q * q * q;
        var t = 0.0;
        if (q3 > 4.0) {
            // t = q / (1 + 3 / t)^(1/3): each round leaves at most a quarter of the error.
            t = q - 1.0 + 1.0 / q;
            for (var i = 0; i < 12; i++) {
                t = q / pow(1.0 + 3.0 / t, 1.0 / 3.0);
            }
        } else {
            // Close in: t = q^(3/2) / sqrt(3 + t), an eighth of the error at most.
            let p = sqrt(q3);
            t = p / sqrt(3.0);
            for (var i = 0; i < 8; i++) {
                t = p / sqrt(3.0 + t);
            }
        }
        nearer = q - t;
    }
    return a * nearer - grow;
}

// How one body's pull moves a node relative to the centre of the lattice. `center` is the
// centre relative to where the body pulls towards and `node` the node relative to the centre.
fn lattice_pull(center: vec3<f32>, node: vec3<f32>, a: f32, radius: f32, center_shift: f32) -> vec3<f32> {
    let from_body = center + node;
    let rho0 = length(center);
    let rho1 = length(from_body);
    let shift1 = lattice_shift(rho1, a, radius);
    let r0 = rho0 - center_shift;
    let r1 = rho1 - shift1;

    if (rho0 < 8.0 || r0 <= radius || r1 <= radius) {
        // The body is in or near the lattice: its pull on the node less its pull on the centre.
        var moved = vec3<f32>(0.0);
        if (rho1 > 0.0) {
            moved -= (shift1 / rho1) * from_body;
        }
        if (rho0 > 0.0) {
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
    let n0 = center / rho0;
    let further = dot(2.0 * center + node, node) / (rho1 + rho0); // rho1 - rho0
    let numerator = shift1 * (rho1 + r1 + rho0) + center_shift * (rho0 + r0 + r1) - 3.0 * a * (r1 + r0);
    let pulled_more = further * numerator / (r1 * r1 + r1 * r0 + r0 * r0 + 3.0 * a * (r1 + r0)); // h1 - h0
    return pulled_more * (from_body / rho1) - center_shift * (node - n0 * further) / rho1;
}

// Where the node at `flat` is drawn; both relative to the centre of the lattice.
fn lattice_node(flat: vec3<f32>) -> vec3<f32> {
    var node = flat;
    let count = lattice.counts.z;
    for (var i = 0u; i < count; i++) {
        let a = lattice.sources[i].pull.w;
        if (a > 0.0) {
            node += lattice_pull(lattice.sources[i].pull.xyz, node, a, lattice.sources[i].shape.x, lattice.sources[i].shape.y);
        }
    }
    return node;
}

// How bright the lattice is at a place (relative to where its centre is drawn): 0 to 1.
fn lattice_brightness(place: vec3<f32>) -> f32 {
    let count = lattice.counts.z;
    var slowing = 0.0;
    var diagonal = vec3<f32>(0.0); // of the tidal tensor: xx, yy, zz
    var rest = vec3<f32>(0.0);     // xy, xz, yz
    for (var i = 0u; i < count; i++) {
        let offset = place - lattice.sources[i].place.xyz;
        let weight = lattice.sources[i].place.w;
        let radius = lattice.sources[i].shape.x;
        let r = length(offset);
        if (r < radius) {
            // Inside a body, as within a uniform sphere.
            slowing += weight * (3.0 * radius * radius - r * r) / (2.0 * radius * radius * radius);
            diagonal += vec3<f32>(weight / radius / radius / radius);
        } else if (r > 0.0) {
            let n = offset / r;
            slowing += weight / r;
            let strength = weight / r / r / r; // one division at a time: the cube could overflow
            diagonal += strength * (vec3<f32>(1.0) - 3.0 * n * n);
            rest -= 3.0 * strength * vec3<f32>(n.x * n.y, n.x * n.z, n.y * n.z);
        } else {
            return 1.0; // at a point mass
        }
    }
    var value = slowing;
    if (lattice.counts.w == 0u) {
        value = sqrt(dot(diagonal, diagonal) + 2.0 * dot(rest, rest));
    }
    return clamp(log(1.0 + max(value - lattice.color.x, 0.0) / lattice.color.y) * lattice.color.z, 0.0, 1.0);
}

// One end of a piece of a line: where it is drawn relative to the eye, and its colour.
struct LatticeEnd {
    position: vec3<f32>,
    color: vec4<f32>,
};

fn lattice_end(flat: vec3<f32>, strength: f32) -> LatticeEnd {
    var end: LatticeEnd;
    let node = lattice_node(flat);
    end.position = lattice.center.xyz + lattice.center.w * node;

    let brightness = lattice_brightness(node);
    // Blue where spacetime is nearly flat, warm and bright where it is not.
    let quiet = vec3<f32>(0.40, 0.56, 0.95);
    let strong = vec3<f32>(1.0, 0.86, 0.55);
    // The lattice is a ball: it fades out towards its edge.
    let fade = 1.0 - smoothstep(0.55, 1.0, length(flat));
    // Lines on the near side of the ball are drawn stronger than those on the far side: it
    // is what lets the eye sort a lattice into near and far. Full strength where the ball
    // is nearest the viewer, four tenths where it is farthest.
    let behind = clamp(farther_than(end.position, lattice.center.xyz) / lattice.center.w, -1.0, 1.0);
    let depth = 0.7 - 0.3 * behind;
    end.color = vec4<f32>(mix(quiet, strong, brightness),
                          lattice.lines.w * strength * fade * depth * (0.7 + 0.3 * brightness));
    return end;
}

// No vertex buffers: each instance is one straight piece of one line, and which follows from
// its number. Pieces 0 to pieces - 1 make up the first line, and so on; lines run along x,
// then y, then z, through the nodes (i, j) spacings from the centre across their direction.
@vertex
fn lattice_vertex(@builtin(vertex_index) corner: u32, @builtin(instance_index) piece_index: u32) -> LineVertex {
    let each_side = i32(lattice.counts.x);
    let across = u32(2 * each_side + 1);
    let pieces = lattice.counts.y;
    let piece = piece_index % pieces;
    let line = piece_index / pieces;
    let i = i32(line % across) - each_side;
    let j = i32((line / across) % across) - each_side;
    let direction = line / (across * across);

    let spacing = lattice.lines.x;
    let half_length = f32(each_side) * spacing;
    let step = 2.0 * half_length / f32(pieces);
    let along = -half_length + f32(piece) * step;
    var a = vec3<f32>(along, f32(i) * spacing, f32(j) * spacing);
    var b = vec3<f32>(along + step, a.y, a.z);
    if (direction == 1u) {
        a = a.zxy;
        b = b.zxy;
    } else if (direction == 2u) {
        a = a.yzx;
        b = b.yzx;
    }

    // Lines through nodes at odd multiples of the spacing are the ones that go when the
    // spacing doubles; they fade out before that.
    var strength = 1.0;
    if ((i & 1) != 0 || (j & 1) != 0) {
        strength = lattice.lines.y;
    }
    if (strength <= 0.0 || (length(a) >= 1.0 && length(b) >= 1.0)) {
        var nothing: LineVertex;
        nothing.clip = vec4<f32>(2.0, 2.0, 2.0, 1.0); // outside the picture
        nothing.color = vec4<f32>(0.0);
        return nothing;
    }

    let start = lattice_end(a, strength);
    let end = lattice_end(b, strength);
    return line_corner(corner, start.position, start.color, end.position, end.color, 0.0, lattice.lines.z);
}
