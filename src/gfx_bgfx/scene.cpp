// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Drawing the scene into its own picture: bodies, lines, the sheet, the lattice and the
// shells.

module;

#include <bgfx/bgfx.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct GLFWwindow;

module stf.gfx_bgfx;

import :renderer;
import stf.gfx;

namespace stf::gfx {

void BgfxRenderer::render_scene(const SceneFrame& frame) {
    const auto width = static_cast<std::uint16_t>(std::clamp<std::uint32_t>(frame.width, 1, max_picture_size));
    const auto height = static_cast<std::uint16_t>(std::clamp<std::uint32_t>(frame.height, 1, max_picture_size));
    ensure_scene_target(width, height);

    bgfx::setViewName(scene_view, "scene");
    bgfx::setViewFrameBuffer(scene_view, scene_target_);
    bgfx::setViewRect(scene_view, 0, 0, width, height);
    bgfx::setViewMode(scene_view, bgfx::ViewMode::Sequential); // in the order given below
    bgfx::setPaletteColor(scene_background, frame.background.r, frame.background.g, frame.background.b, 1.0F);
    // Reversed depth: 0 is infinitely far.
    bgfx::setViewClear(scene_view, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0.0F, 0, scene_background);
    bgfx::touch(scene_view); // cleared even if nothing is drawn

    const std::array<float, 4> viewport = {static_cast<float>(width), static_cast<float>(height), frame.line_width,
                                           frame.depth_rule};
    bgfx::setViewUniform(scene_view, view_rotation_, frame.view_rotation.data());
    bgfx::setViewUniform(scene_view, projection_, frame.projection.data());
    bgfx::setViewUniform(scene_view, light_, frame.light.data());
    bgfx::setViewUniform(scene_view, viewport_, viewport.data());

    const bool with_sheet = frame.sheet.enabled && !frame.sheet.patches.empty();
    std::uint32_t sheet_patches = 0;
    if (with_sheet) {
        sheet_patches = upload_sheet(frame);
    }
    const std::uint32_t lattice_pieces = frame.lattice.enabled ? upload_lattice(frame.lattice) : 0;

    draw_spheres(frame);

    // Each segment of a line is one instance holding both of its ends.
    bgfx::InstanceDataBuffer segments{};
    const std::vector<SegmentRange> ranges = upload_lines(frame, segments);

    // What makes a see-through surface or line: blended over what is there. The picture
    // itself stays opaque.
    constexpr std::uint64_t blend_over =
        BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
        BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA,
                                       BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE);
    // Lines are hidden behind bodies, but a translucent line does not hide what is behind it.
    constexpr std::uint64_t line_state =
        blend_over | BGFX_STATE_DEPTH_TEST_GEQUAL | BGFX_STATE_PT_TRISTRIP | BGFX_STATE_MSAA;

    const auto draw_lines = [&] {
        // The lattice is lines too; it has no points to be read: the shader works out
        // each piece from its number.
        if (lattice_pieces > 0) {
            bgfx::setVertexCount(4);
            bgfx::setInstanceCount(lattice_pieces);
            bgfx::setState(line_state);
            bgfx::submit(scene_view, lattice_program_);
        }
        // Ordinary lines first, then those that lie on the sheet.
        for (const bool on_sheet : {false, true}) {
            for (const SegmentRange& range : ranges) {
                if ((range.on_sheet && with_sheet) != on_sheet) {
                    continue;
                }
                bgfx::setVertexCount(4);
                bgfx::setInstanceDataBuffer(&segments, range.first, range.count);
                bgfx::setState(line_state);
                bgfx::submit(scene_view, on_sheet ? line_on_sheet_program_ : line_program_);
            }
        }
    };

    if (with_sheet) {
        // The sheet may be see-through, and it folds in front of itself where a well is
        // steep. So that it looks the same from every side, only its nearest surface is
        // drawn: first its depth alone, then its colour where the depth is that depth.
        // Lines are drawn before it, to show through it where it hides them, and again
        // after it, so that those on or in front of it are not dimmed.
        draw_lines();
        // Seen from both sides; the fragment shader is told which, counter-clockwise being the top.
        constexpr std::uint64_t depth_only =
            BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_FRONT_CCW | BGFX_STATE_MSAA;
        constexpr std::uint64_t colour_at_that_depth =
            blend_over | BGFX_STATE_DEPTH_TEST_EQUAL | BGFX_STATE_FRONT_CCW | BGFX_STATE_MSAA;
        for (const std::uint64_t state : {depth_only, colour_at_that_depth}) {
            // No vertex data: the shader works the mesh out from the number of each vertex,
            // and is told which patch it is drawing.
            for (std::uint32_t patch = 0; patch < sheet_patches; ++patch) {
                const std::array<float, 4> which = {static_cast<float>(patch), 0.0F, 0.0F, 0.0F};
                bgfx::setUniform(patch_, which.data());
                bgfx::setVertexCount(sheet_vertex_count_);
                bgfx::setIndexBuffer(sheet_indices_);
                bgfx::setState(state);
                bgfx::submit(scene_view, sheet_program_);
            }
        }
        // The flat grid to compare the sheet with: lines in the plane, over whatever of
        // the sheet is behind them, on one square.
        if (frame.sheet.flat_grid_strength > 0.0F && frame.sheet.shading == SheetShading::surface) {
            bgfx::setVertexCount(4);
            bgfx::setState(line_state);
            bgfx::submit(scene_view, flat_grid_program_);
        }
    }
    draw_lines();
    draw_shells(frame.shells);

    bgfx::frame(BGFX_FRAME_FLUSH); // draws it now, and shows nothing in the window
}

std::expected<Image, std::string> BgfxRenderer::read_scene() {
    if (!bgfx::isValid(scene_color_)) {
        return std::unexpected("no scene has been drawn yet");
    }
    return read_back(scene_color_, scene_width_, scene_height_);
}

void BgfxRenderer::ensure_scene_target(std::uint16_t width, std::uint16_t height) {
    if (bgfx::isValid(scene_target_) && width == scene_width_ && height == scene_height_) {
        return;
    }
    destroy_if_valid(scene_target_); // and its textures
    scene_width_ = width;
    scene_height_ = height;
    // bgfx keeps the four samples of each pixel to itself and hands out their average. Shown
    // pixel for pixel in the window.
    scene_color_ = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8,
                                         scene_samples | BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
    const bgfx::TextureHandle depth = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::D32F,
                                                            scene_samples | BGFX_TEXTURE_RT_WRITE_ONLY);
    const std::array attachments = {scene_color_, depth};
    scene_target_ = bgfx::createFrameBuffer(static_cast<std::uint8_t>(attachments.size()), attachments.data(), true);
    if (!bgfx::isValid(scene_target_)) {
        failed(std::format("could not create a scene picture of {} x {} pixels", width, height));
        scene_color_ = BGFX_INVALID_HANDLE;
    }
}

void BgfxRenderer::draw_shells(const ShellFrame& shells) {
    if (!shells.enabled || shells.indices.empty() || shells.vertices.empty()) {
        return;
    }
    const auto vertex_count = static_cast<std::uint32_t>(shells.vertices.size());
    const auto index_count = static_cast<std::uint32_t>(shells.indices.size());
    bgfx::update(shell_vertices_, 0,
                 bgfx::copy(shells.vertices.data(), static_cast<std::uint32_t>(vertex_count * sizeof(ShellVertex))));
    bgfx::update(shell_indices_, 0,
                 bgfx::copy(shells.indices.data(), static_cast<std::uint32_t>(index_count * sizeof(std::uint32_t))));

    const std::array<std::array<float, 4>, 3> look = {
        {{shells.plane_origin[0], shells.plane_origin[1], shells.plane_origin[2],
          static_cast<float>(std::min<std::uint32_t>(shells.patch_count, max_shell_patches))},
         {shells.plane_normal[0], shells.plane_normal[1], shells.plane_normal[2], shells.cut ? 1.0F : 0.0F},
         {shells.opacity, shells.plane_line, 0.0F, 0.0F}}};
    bgfx::setUniform(shell_balls_, shells.balls.data(), max_shell_patches);
    bgfx::setUniform(shell_look_, look.data(), 3);
    bgfx::setVertexBuffer(0, shell_vertices_, 0, vertex_count);
    bgfx::setIndexBuffer(shell_indices_, 0, index_count);
    // Added to what is there; hidden behind bodies, hiding nothing; seen from both sides.
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_ADD | BGFX_STATE_DEPTH_TEST_GEQUAL | BGFX_STATE_MSAA);
    bgfx::submit(scene_view, shell_program_);
}

void BgfxRenderer::draw_spheres(const SceneFrame& frame) {
    const auto count = static_cast<std::uint32_t>(frame.spheres.size());
    if (count == 0) {
        return;
    }
    constexpr std::uint16_t stride = sizeof(SphereInstance);
    if (bgfx::getAvailInstanceDataBuffer(count, stride) < count) {
        failed(std::format("no room for {} bodies in one frame", count));
        return;
    }
    bgfx::InstanceDataBuffer instances{};
    bgfx::allocInstanceDataBuffer(&instances, count, stride);
    std::memcpy(instances.data, frame.spheres.data(), std::size_t{count} * stride);

    bgfx::setVertexBuffer(0, sphere_vertices_);
    bgfx::setIndexBuffer(sphere_indices_);
    bgfx::setInstanceDataBuffer(&instances);
    // Reversed depth: nearer is larger. The mesh's triangles are counter-clockwise seen
    // from outside; those seen from inside are left out. (bgfx's two culling states are
    // named for its default, clockwise fronts: "CW" leaves out the front faces and "CCW"
    // the back faces, whichever way round the fronts are said to be.)
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GREATER |
                   BGFX_STATE_FRONT_CCW | BGFX_STATE_CULL_CCW | BGFX_STATE_MSAA);
    bgfx::submit(scene_view, sphere_program_);
}

std::vector<BgfxRenderer::SegmentRange> BgfxRenderer::upload_lines(const SceneFrame& frame,
                                                                   bgfx::InstanceDataBuffer& segments) {
    std::vector<SegmentRange> ranges;
    std::uint32_t total = 0;
    for (const LineStrip& strip : frame.line_strips) {
        const std::uint64_t end = std::uint64_t{strip.first} + strip.count;
        if (strip.count < 2 || end > frame.line_points.size()) {
            continue;
        }
        ranges.push_back({.first = total, .count = strip.count - 1, .on_sheet = strip.on_sheet});
        total += strip.count - 1;
    }
    if (total == 0) {
        return {};
    }
    constexpr std::uint16_t stride = sizeof(LineSegment);
    if (bgfx::getAvailInstanceDataBuffer(total, stride) < total) {
        failed(std::format("no room for {} pieces of line in one frame", total));
        return {};
    }
    bgfx::allocInstanceDataBuffer(&segments, total, stride);

    const auto color_of = [](const LinePoint& point) {
        std::array<std::uint8_t, 4> bytes{}; // red first
        std::memcpy(bytes.data(), &point.color, sizeof(bytes));
        return std::array<float, 4>{static_cast<float>(bytes[0]) / 255.0F, static_cast<float>(bytes[1]) / 255.0F,
                                    static_cast<float>(bytes[2]) / 255.0F, static_cast<float>(bytes[3]) / 255.0F};
    };
    std::uint8_t* out = segments.data;
    for (const LineStrip& strip : frame.line_strips) {
        const std::uint64_t end = std::uint64_t{strip.first} + strip.count;
        if (strip.count < 2 || end > frame.line_points.size()) {
            continue;
        }
        for (std::uint32_t i = 0; i + 1 < strip.count; ++i) {
            const LinePoint& a = frame.line_points[strip.first + i];
            const LinePoint& b = frame.line_points[strip.first + i + 1];
            const LineSegment segment{.start = {a.position[0], a.position[1], a.position[2], 0.0F},
                                      .end = {b.position[0], b.position[1], b.position[2], 0.0F},
                                      .start_color = color_of(a),
                                      .end_color = color_of(b)};
            std::memcpy(out, &segment, sizeof(segment));
            out += sizeof(segment);
        }
    }
    return ranges;
}

std::uint32_t BgfxRenderer::upload_sheet(const SceneFrame& frame) {
    const SheetFrame& sheet = frame.sheet;
    const auto with = [](const std::array<float, 3>& v, float w) { return std::array<float, 4>{v[0], v[1], v[2], w}; };
    const auto patches = static_cast<std::uint32_t>(std::min(sheet.patches.size(), max_sheet_patches));

    SheetVectors vectors{};
    vectors.origin = with(sheet.origin, sheet.radius);
    vectors.normal = with(sheet.normal, sheet.depth_scale);
    vectors.axis_u = with(sheet.axis_u, sheet.deepest);
    vectors.axis_v = with(sheet.axis_v, sheet.flat_grid_strength);
    vectors.grid = {sheet.grid_spacing, sheet.grid_minor_strength, sheet.grid_strength, sheet.opacity};
    vectors.tilt = {sheet.tilt[0], sheet.tilt[1], sheet.grid_main_strength, sheet.flat_grid_onset};
    vectors.background = {frame.background.r, frame.background.g, frame.background.b, 1.0F};
    // Whole numbers, small enough for a float to hold exactly.
    vectors.counts = {static_cast<float>(sheet.rings), static_cast<float>(sheet.sectors),
                      static_cast<float>(std::min<std::uint32_t>(sheet.source_count, max_sheet_sources)),
                      static_cast<float>(patches)};
    vectors.flags = {sheet.logarithmic ? 1.0F : 0.0F, sheet.flatten ? 1.0F : 0.0F,
                     static_cast<float>(static_cast<std::uint32_t>(sheet.shading)), 0.0F};
    vectors.radii = sheet.source_radii;
    vectors.drawn = sheet.drawn_radii;
    vectors.anchor = {sheet.grid_anchor[0], sheet.grid_anchor[1], 0.0F, 0.0F};
    bgfx::setViewUniform(scene_view, sheet_, &vectors, sheet_vectors);

    std::vector<SheetPatchVectors>& out = sheet_patch_vectors_; // kept between frames
    out.assign(max_sheet_patches, SheetPatchVectors{});
    for (std::uint32_t i = 0; i < patches; ++i) {
        const SheetPatch& in = sheet.patches[i];
        out[i].place = {in.center[0], in.center[1], in.inner_radius, in.outer_radius};
        out[i].baseline = {in.baseline, static_cast<float>(in.owner), 0.0F, 0.0F};
        out[i].sources = in.sources;
        out[i].edges = in.edges;
    }
    bgfx::setViewUniform(scene_view, sheet_patches_, out.data(),
                         static_cast<std::uint16_t>(sheet_patch_vectors * max_sheet_patches));

    // The triangles depend only on how finely the patches are divided.
    if (!bgfx::isValid(sheet_indices_) || sheet.rings != sheet_rings_ || sheet.sectors != sheet_sectors_) {
        destroy_if_valid(sheet_indices_);
        const std::vector<std::uint32_t> indices = polar_grid_indices(sheet.rings, sheet.sectors);
        sheet_indices_ = bgfx::createIndexBuffer(
            bgfx::copy(indices.data(), static_cast<std::uint32_t>(indices.size() * sizeof(indices[0]))),
            BGFX_BUFFER_INDEX32);
        sheet_vertex_count_ = sheet.rings * sheet.sectors + 1; // and the centre
        sheet_rings_ = sheet.rings;
        sheet_sectors_ = sheet.sectors;
    }
    return patches;
}

std::uint32_t BgfxRenderer::upload_lattice(const LatticeFrame& lattice) {
    LatticeVectors vectors{};
    vectors.center = {lattice.center[0], lattice.center[1], lattice.center[2], lattice.radius};
    vectors.lines = {lattice.spacing, lattice.fine_strength, lattice.line_width, lattice.opacity};
    vectors.color = {lattice.color_floor, lattice.color_reference, lattice.color_scale, 0.0F};
    const auto sources = std::min<std::uint32_t>(lattice.source_count, max_lattice_sources);
    vectors.counts = {static_cast<float>(lattice.counts.lines_each_side), static_cast<float>(lattice.counts.pieces),
                      static_cast<float>(sources), static_cast<float>(static_cast<std::uint32_t>(lattice.coloring))};
    for (std::uint32_t i = 0; i < sources; ++i) {
        const LatticeFrame::Source& in = lattice.sources[i];
        vectors.sources[i] = {.pull = {in.center_offset[0], in.center_offset[1], in.center_offset[2], in.amplitude},
                              .shape = {in.radius, in.center_shift, 0.0F, 0.0F},
                              .place = {in.place[0], in.place[1], in.place[2], in.weight}};
    }
    bgfx::setViewUniform(scene_view, lattice_, &vectors, lattice_vectors);
    return lattice.counts.instances();
}

} // namespace stf::gfx
