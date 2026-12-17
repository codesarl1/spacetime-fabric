// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sheet's surface. Its mesh has no vertex data: each patch is a polar grid whose points
// are worked out here from their number, and pushed down by the depth at that point.
//
// The mesh only decides where the surface is sampled. What is drawn at each pixel (the
// shading, the grid lines, the colour) is worked out again for that pixel from the exact
// field, so a coarse mesh costs smoothness of the outline, not detail.

struct SheetVertex {
    // Invariant: the sheet is drawn twice (first its depth alone), and both times every
    // vertex must land in exactly the same place.
    @invariant @builtin(position) clip: vec4<f32>,
    @location(0) local: vec2<f32>, // in the plane, relative to the centre of the patch
    @location(1) @interpolate(flat) patch_index: u32,
};

@vertex
fn sheet_vertex(@builtin(vertex_index) index: u32, @builtin(instance_index) patch_index: u32) -> SheetVertex {
    let rings = sheet.counts.x;
    let sectors = sheet.counts.y;
    let place = sheet.patches[patch_index].place;

    // Rings spaced logarithmically from the inner to the outer radius; the last point is the centre.
    var local = vec2<f32>(0.0);
    if (index < rings * sectors) {
        let ring = index / sectors;
        let sector = index % sectors;
        let radius = place.z * pow(place.w / place.z, f32(ring) / f32(rings - 1u));
        let angle = 6.283185307179586 * f32(sector) / f32(sectors);
        local = radius * vec2<f32>(cos(angle), sin(angle));
    }

    let depth = sheet_depth(sheet_field(patch_index, local).x);
    let in_plane = place.xy + local;
    let position = sheet.origin.xyz + in_plane.x * sheet.axis_u.xyz + in_plane.y * sheet.axis_v.xyz
                   - depth * sheet.normal.xyz;

    var out: SheetVertex;
    out.clip = to_clip(position);
    out.local = local;
    out.patch_index = patch_index;
    return out;
}

// How much of a pixel a grid line covers: `coordinate` counts lines (a line at every whole
// number), `per_pixel` is how much it changes from one pixel to the next.
fn grid_line(coordinate: vec2<f32>, per_pixel: vec2<f32>, half_width: f32) -> f32 {
    let to_line = abs(fract(coordinate - 0.5) - 0.5) / max(per_pixel, vec2<f32>(1.0e-12));
    let covered = clamp(vec2<f32>(half_width + 0.5) - to_line, vec2<f32>(0.0), vec2<f32>(1.0));
    // Lines closer together than a few pixels would merge into a shimmer: let them go.
    let sparse = vec2<f32>(1.0) - smoothstep(vec2<f32>(0.12), vec2<f32>(0.45), per_pixel);
    return max(covered.x * sparse.x, covered.y * sparse.y);
}

// How much of a pixel the lines of the grid cover: `fine` counts the finest lines from the
// centre of the sheet along both axes of the plane, `fine_per_pixel` is how much it changes
// from one pixel to the next. Every tenth is a main line, every hundredth one at full strength.
fn grid_lines(fine: vec2<f32>, fine_per_pixel: vec2<f32>) -> f32 {
    return max(grid_line(0.01 * fine, 0.01 * fine_per_pixel, 0.6),
               max(sheet.tilt.z * grid_line(0.1 * fine, 0.1 * fine_per_pixel, 0.6),
                   sheet.grid.y * grid_line(fine, fine_per_pixel, 0.6)));
}

@fragment
fn sheet_fragment(in: SheetVertex, @builtin(front_facing) from_above: bool) -> @location(0) vec4<f32> {
    let patch_index = in.patch_index;
    let place = sheet.patches[patch_index].place;
    let in_plane = place.xy + in.local;

    // Grid lines along both axes of the plane, counted from where the grid is anchored.
    let fine = (in_plane - sheet.anchor.xy) / sheet.grid.x;
    let lines = sheet.grid.z * grid_lines(fine, fwidth(fine));

    // A finer patch replaces the coarser ones where it is, apart from a narrow overlap that
    // keeps the joint closed.
    let patches = sheet.counts.w;
    for (var k = 0u; k < patches; k++) {
        let other = sheet.patches[k].place;
        let finer = other.w < place.w || (other.w == place.w && k > patch_index);
        if (k != patch_index && finer && distance(in_plane, other.xy) < 0.97 * other.w) {
            discard;
        }
    }

    let field = sheet_field(patch_index, in.local);
    let depth = sheet_depth(field.x);
    let shading = sheet.flags.z;

    if (shading == 1u) {
        // Depth as a fraction of the deepest: coarsely in red, and its place within each 64th
        // in green and blue, as two triangle waves a quarter of a period apart. All three vary
        // smoothly, so smoothing of edges, which averages neighbouring values, leaves them readable.
        if (length(in_plane) > sheet.origin.w) {
            discard;
        }
        let fraction = clamp(depth / sheet.axis_u.w, 0.0, 1.0);
        let phase = 64.0 * fraction;
        return vec4<f32>(fraction, abs(2.0 * fract(phase) - 1.0), abs(2.0 * fract(phase + 0.25) - 1.0), 1.0);
    }

    // The sheet fades out towards its edge.
    let fade = 1.0 - smoothstep(0.55 * sheet.origin.w, sheet.origin.w, length(in_plane));
    if (fade < 0.004) {
        discard;
    }

    // The surface is height = -depth over the plane, so its normal leans along the slope of depth.
    let slope = sheet_depth_rate(field.x) * field.yz;
    let normal = normalize(slope.x * sheet.axis_u.xyz + slope.y * sheet.axis_v.xyz + sheet.normal.xyz);
    // Lit by a lamp fixed above the plane and to one side, so that slopes show whatever the
    // camera does. The sheet is a graph, not an object in the scene: the Sun does not light it.
    let to_lamp = normalize(0.45 * sheet.axis_u.xyz + 0.3 * sheet.axis_v.xyz + 0.84 * sheet.normal.xyz);
    var light = 0.38 + 0.62 * max(dot(normal, to_lamp), 0.0);
    if (!from_above) {
        light = 0.5; // the underside
    }

    let deep = clamp(depth / sheet.axis_u.w, 0.0, 1.0);
    let surface = mix(to_linear(vec3<f32>(0.10, 0.15, 0.26)), to_linear(vec3<f32>(0.36, 0.17, 0.45)), deep) * light;
    let line_color = to_linear(vec3<f32>(0.55, 0.70, 0.95)) * (0.55 + 0.45 * light);
    let color = mix(surface, line_color, 0.8 * lines);
    // Grid lines stay solid when the surface between them is made more transparent.
    let opacity = mix(sheet.grid.w, max(sheet.grid.w, 0.9), lines);
    return vec4<f32>(to_srgb(color), fade * opacity);
}

// The flat grid: the same grid lines in the plane itself, at the level depth is measured
// from. It is where the sheet would lie with no well in it, each line straight above the
// line of the sheet that it becomes: something to compare the sheet with. Lines only, on one
// square that holds the whole sheet.

struct FlatGridVertex {
    @builtin(position) clip: vec4<f32>,
    @location(0) in_plane: vec2<f32>, // relative to the centre of the sheet
};

@vertex
fn flat_grid_vertex(@builtin(vertex_index) index: u32) -> FlatGridVertex {
    let corner = vec2<f32>(f32(index % 2u), f32(index / 2u)) * 2.0 - 1.0;
    let in_plane = sheet.origin.w * corner;

    var out: FlatGridVertex;
    out.clip = to_clip(sheet.origin.xyz + in_plane.x * sheet.axis_u.xyz + in_plane.y * sheet.axis_v.xyz);
    out.in_plane = in_plane;
    return out;
}

@fragment
fn flat_grid_fragment(in: FlatGridVertex) -> @location(0) vec4<f32> {
    let fine = (in.in_plane - sheet.anchor.xy) / sheet.grid.x;
    let lines = grid_lines(fine, fwidth(fine));
    // It ends where the sheet does.
    let fade = 1.0 - smoothstep(0.55 * sheet.origin.w, sheet.origin.w, length(in.in_plane));
    if (lines * fade < 0.004) {
        discard;
    }

    // Where the sheet has hardly left the plane its own lines are these: only where it has
    // sunk away is there something to compare.
    let patch_index = sheet_patch_at(in.in_plane);
    let depth = sheet_depth(sheet_field(patch_index, in.in_plane - sheet.patches[patch_index].place.xy).x);
    let apart = clamp(depth / max(sheet.tilt.w, 1.0e-30), 0.0, 1.0);
    let away = apart * apart * (3.0 - 2.0 * apart);

    return vec4<f32>(vec3<f32>(0.96, 0.84, 0.62), sheet.axis_v.w * lines * fade * away);
}
