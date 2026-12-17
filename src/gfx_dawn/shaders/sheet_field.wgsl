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

struct SheetPatch {
    place: vec4<f32>,                // xy: centre in the plane, relative to the origin; z, w: inner and outer radius
    baseline: vec4<f32>,             // x: value at the centre
    sources: array<vec4<f32>, 16>,   // per mass, relative to the centre: along u, along v, height; GM / (c^2 reference)
    edges: array<vec4<f32>, 4>,      // per mass: (distance from the centre)^2 - (its radius)^2
};

struct Sheet {
    origin: vec4<f32>,      // xyz: centre of the sheet relative to the eye; w: radius of the sheet
    normal: vec4<f32>,      // xyz: unit normal of the plane; w: depth scale
    axis_u: vec4<f32>,      // xyz: unit vector in the plane; w: the deepest depth in view
    axis_v: vec4<f32>,      // xyz: the other one; w: strength of the flat grid
    grid: vec4<f32>,        // x: spacing of the grid lines; y: strength of those between the main ones; z: of all; w: opacity of the sheet
    tilt: vec4<f32>,        // xy: slope of the trend taken off the value, along the plane's axes; z: strength of the main grid lines;
                            // w: depth of the sheet from which the flat grid has its full strength
    background: vec4<f32>,  // what the sheet fades into at its edge
    counts: vec4<u32>,      // rings, sectors, masses, patches
    flags: vec4<u32>,       // logarithmic, flatten, shading, unused
    radii: array<vec4<f32>, 4>, // radius of each mass
    drawn: array<vec4<f32>, 4>, // radius each is drawn with, if larger: see on_sheet
    anchor: vec4<f32>,      // xy: where two full-strength grid lines cross, in the plane, relative to the centre
    patches: array<SheetPatch, 17>,
};

@group(1) @binding(0) var<uniform> sheet: Sheet;

// Whether a patch takes the part of a mass whole, rather than as its difference from its
// value at the centre of the patch: when that centre is inside the body (edge < 0) and the
// body is small in the patch. The part is then left out of the patch's baseline. At the
// centre of a neutron star or a black hole it is ten million times the range of a sheet that
// shows the star's companion too: as a difference, it would be that of two numbers single
// precision holds to a few parts in a thousand of the range.
fn sheet_takes_whole(edge: f32, radius: f32, outer_radius: f32) -> bool {
    return edge < 0.0 && radius < 0.5 * outer_radius;
}

// At the point `local` of the plane, given relative to the centre of patch `patch_index`:
// x: the value; yz: its slope along the plane's two axes.
fn sheet_field(patch_index: u32, local: vec2<f32>) -> vec3<f32> {
    return sheet_field_as(patch_index, local, false);
}

// The same; with `placed`, as if each body a patch takes whole had the radius it is drawn
// with, if that is larger: see on_sheet.
fn sheet_field_as(patch_index: u32, local: vec2<f32>, placed: bool) -> vec3<f32> {
    var value = sheet.patches[patch_index].baseline.x - dot(sheet.tilt.xy, local);
    var slope = -sheet.tilt.xy;
    let count = sheet.counts.z;
    let outer_radius = sheet.patches[patch_index].place.w;
    for (var i = 0u; i < count; i++) {
        let source = sheet.patches[patch_index].sources[i];
        let edge = sheet.patches[patch_index].edges[i / 4u][i % 4u];
        let radius = sheet.radii[i / 4u][i % 4u];
        let offset = local - source.xy;
        let height2 = source.z * source.z;
        if (sheet_takes_whole(edge, radius, outer_radius)) {
            var size = radius;
            if (placed) {
                size = max(radius, sheet.drawn[i / 4u][i % 4u]);
            }
            let whole2 = dot(offset, offset) + height2; // exact enough: the mass is by the centre
            if (whole2 < size * size) {
                value += source.w * ((3.0 * size * size - whole2) / (2.0 * size * size) / size);
                slope -= source.w * (offset / size) / (size * size);
            } else {
                let whole = sqrt(whole2);
                value += source.w / whole;
                slope -= source.w * (offset / whole) / whole2;
            }
            continue;
        }
        let r0 = sqrt(dot(source.xy, source.xy) + height2); // from the centre of the patch to the mass
        let r = sqrt(dot(offset, offset) + height2);        // from this point to the mass
        // r0^2 - r^2 and R^2 - r^2, without subtracting large numbers from each other.
        let difference = dot(local, 2.0 * source.xy - local);
        let inside = difference - edge;
        let twice_square = 2.0 * radius * radius;

        // 1/r - 1/r0 = (r0^2 - r^2) / ((r0 + r) r r0) outside the body, (r0^2 - r^2) / (2 R^3)
        // inside it, and across its surface the piece on either side. Divisions one at a time:
        // the product of three distances would overflow at the scale of the solar system, and
        // so would the cube of the radius of a black hole of billions of solar masses.
        var term = 0.0;
        if (inside > 0.0) { // this point is inside the body
            if (edge < 0.0) {
                term = difference / twice_square / radius;
            } else {
                term = inside / twice_square / radius + edge / ((r0 + radius) * radius) / r0;
            }
            slope -= source.w * (offset / radius) / (radius * radius);
        } else {
            if (edge >= 0.0) {
                term = difference / ((r0 + r) * r) / r0;
            } else {
                term = inside / ((r + radius) * radius) / r + edge / twice_square / radius;
            }
            slope -= source.w * (offset / r) / (r * r);
        }
        value += source.w * term;
    }
    return vec3<f32>(value, slope);
}

// Depth [m] for a value.
fn sheet_depth(value: f32) -> f32 {
    let x = max(value, 0.0);
    if (sheet.flags.x != 0u) {
        return sheet.normal.w * log(1.0 + x);
    }
    return sheet.normal.w * x;
}

// How fast depth grows with the value.
fn sheet_depth_rate(value: f32) -> f32 {
    if (value <= 0.0) {
        return 0.0;
    }
    if (sheet.flags.x != 0u) {
        return sheet.normal.w / (1.0 + value);
    }
    return sheet.normal.w;
}

// The patch to work in at a point of the plane (given relative to the centre of the sheet):
// the smallest one that contains it. Close to a body that is far from the centre of the sheet,
// only the body's own patch has the numbers to tell how far from the body the point is.
fn sheet_patch_at(in_plane: vec2<f32>) -> u32 {
    var best = 0u;
    var best_radius = sheet.patches[0].place.w;
    let patches = sheet.counts.w;
    for (var k = 1u; k < patches; k++) {
        let place = sheet.patches[k].place;
        if (place.w < best_radius && distance(in_plane, place.xy) < place.w) {
            best = k;
            best_radius = place.w;
        }
    }
    return best;
}

// 1/r, or what continues it inside a uniform sphere of the given radius; r2 is r squared.
fn inside_or_out(r2: f32, radius: f32) -> f32 {
    if (r2 >= radius * radius) {
        return inverseSqrt(r2);
    }
    return (3.0 * radius * radius - r2) / (2.0 * radius * radius) / radius; // no cube: it could overflow
}

// Where a thing at `position` (relative to the eye) is drawn when it is placed on the sheet:
// moved down by the depth of the sheet at its foot in the plane, and onto the sheet itself
// if the sheet flattens.
//
// A body may be drawn larger than it is (as a dot, when it would be too small to see); its
// well is then narrower than it looks. Within the radius a body is drawn with, things are
// placed as if the body had that radius, so that they stay with the dot and do not follow a
// well thinner than a pixel to its bottom.
fn on_sheet(position: vec3<f32>) -> vec3<f32> {
    let from_origin = position - sheet.origin.xyz;
    let in_plane = vec2<f32>(dot(from_origin, sheet.axis_u.xyz), dot(from_origin, sheet.axis_v.xyz));
    let patch_index = sheet_patch_at(in_plane);
    let local = in_plane - sheet.patches[patch_index].place.xy;
    var value = sheet_field_as(patch_index, local, true).x;

    let count = sheet.counts.z;
    let outer_radius = sheet.patches[patch_index].place.w;
    for (var i = 0u; i < count; i++) {
        let radius = sheet.radii[i / 4u][i % 4u];
        let drawn = sheet.drawn[i / 4u][i % 4u];
        let source = sheet.patches[patch_index].sources[i];
        let offset = local - source.xy;
        let r2 = dot(offset, offset) + source.z * source.z;
        if (sheet_takes_whole(sheet.patches[patch_index].edges[i / 4u][i % 4u], radius, outer_radius)) {
            continue; // already as drawn
        }
        if (drawn > radius && r2 < drawn * drawn) {
            value += source.w * (inside_or_out(r2, drawn) - inside_or_out(r2, radius));
        }
    }

    var down = sheet_depth(value);
    if (sheet.flags.y != 0u) {
        down += dot(from_origin, sheet.normal.xyz);
    }
    return position - down * sheet.normal.xyz;
}
