// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.gfx:renderer;

import :scene;

export namespace stf::gfx {

/// The native graphics interfaces a rendering library may draw through.
enum class GpuApi { automatic, metal, d3d12, d3d11, vulkan, opengl, opengles };

/// Lower-case name as used on the command line ("metal", "vulkan", ...); "auto" for automatic.
[[nodiscard]] std::string_view to_string(GpuApi api) noexcept;
/// The API with that name, if it is one.
[[nodiscard]] std::optional<GpuApi> parse_gpu_api(std::string_view name) noexcept;
/// Every API there is a name for, in the order of the enumeration, without `automatic`.
[[nodiscard]] std::span<const GpuApi> all_gpu_apis() noexcept;

/// How the GPU is to carry out the single-precision arithmetic of the shaders.
///
/// Some graphics APIs rearrange and round arithmetic more freely than IEEE 754 does, to be
/// faster (Metal's "fast" and "relaxed" modes, Direct3D without IEEE strictness). The
/// arithmetic of the sheet and the lattice is not arranged for that: far from the centre of
/// the sheet it costs pixels. What places things is worked out in the vertex shaders, what
/// colours them in the fragment shaders, and it is the second that takes the time; so there
/// is a setting between the two extremes. docs/RENDERERS.md has what each costs.
enum class ShaderMath : std::uint8_t {
    exact, ///< as written, in every shader
    /// as written where things are placed (the vertex shaders); as the GPU likes where they are coloured
    exact_geometry,
    fast, ///< as the GPU likes, everywhere
};

/// Lower-case name as used on the command line and in the preferences: "exact", "geometry",
/// "fast".
[[nodiscard]] std::string_view to_string(ShaderMath math) noexcept;
/// The setting with that name, if it is one.
[[nodiscard]] std::optional<ShaderMath> parse_shader_math(std::string_view name) noexcept;
/// Every setting, from the most exact to the fastest.
[[nodiscard]] std::span<const ShaderMath> all_shader_math() noexcept;
/// Whether a shader of the stage that places things (`places`) or of the one that colours
/// them is to compute as written under that setting.
[[nodiscard]] constexpr bool as_written(ShaderMath math, bool places) noexcept {
    return math == ShaderMath::exact || (math == ShaderMath::exact_geometry && places);
}

/// A graphics adapter: one GPU (or CPU renderer) reached through one API.
struct AdapterInfo {
    GpuApi api = GpuApi::automatic;
    std::string kind;   ///< "discrete GPU", "integrated GPU", "CPU (software)" or "unknown"
    std::string device; ///< its name, e.g. "Apple M4"
    bool software = false;

    /// One line for lists: API, kind, device.
    [[nodiscard]] std::string description() const;
};

/// What to ask of a renderer when creating it.
struct RendererOptions {
    GpuApi api = GpuApi::automatic; ///< automatic: the best the operating system offers
    bool software = false;          ///< use a CPU adapter
    bool vsync = true;              ///< present in step with the display
    /// Which shaders compute what they say, as IEEE 754 defines single precision: all of
    /// them unless something faster and less exact is asked for.
    ///
    /// A renderer honours this where its library and the API give it the means: both do on
    /// Metal, Dawn also on Direct3D. Elsewhere it changes nothing.
    ShaderMath shader_math = ShaderMath::exact;
};

/// A picture read back from the GPU: 8-bit red, green, blue, alpha, rows from the top.
struct Image {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;

    [[nodiscard]] std::span<const std::uint8_t, 4> pixel(std::uint32_t x, std::uint32_t y) const {
        return std::span<const std::uint8_t, 4>(&rgba[(std::size_t{y} * width + x) * 4], 4);
    }
};

/// What a rendering library has to do for the application. One implementation per library
/// (stf.gfx_dawn is the first).
///
/// The scene is drawn into a picture of its own, not directly into the window; the user
/// interface places that picture in one of its panels and is then drawn to the window. A
/// renderer may be created without a window, to draw and read back pictures only.
///
/// A frame of the application goes:
///
///     if (!renderer.begin_frame(width, height)) { skip this frame }
///     renderer.begin_ui();                    // then the platform's side, then ImGui::NewFrame()
///     ...build the user interface; inside the panel that shows the scene:
///         renderer.render_scene(frame);
///         renderer.show_scene(x0, y0, x1, y1);
///     ImGui::Render();
///     renderer.end_frame();
class Renderer {
public:
    virtual ~Renderer() = default;

    /// Name of the rendering library, e.g. "dawn".
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    /// The adapter in use.
    [[nodiscard]] virtual const AdapterInfo& adapter() const noexcept = 0;

    // --- The scene ------------------------------------------------------------------------

    /// Draws `frame` into the scene picture, which takes the frame's size.
    virtual void render_scene(const SceneFrame& frame) = 0;
    /// Reads the scene picture back from the GPU.
    [[nodiscard]] virtual std::expected<Image, std::string> read_scene() = 0;

    // --- The window and the user interface ------------------------------------------------

    /// Prepares the window for a frame of `width` x `height` pixels. False if there is nothing
    /// to draw to right now (no window, or it is minimised); the frame should then be skipped.
    [[nodiscard]] virtual bool begin_frame(std::uint32_t width, std::uint32_t height) = 0;
    /// Starts a Dear ImGui frame on the rendering side; call before ImGui::NewFrame().
    virtual void begin_ui() = 0;
    /// Places the scene picture in the Dear ImGui window that is being built, filling the
    /// rectangle from (x0, y0) to (x1, y1) in ImGui's screen coordinates. It is clipped like
    /// the rest of that window, and what is drawn after it appears on top of it.
    virtual void show_scene(float x0, float y0, float x1, float y1) = 0;
    /// Draws the finished Dear ImGui frame to the window and shows it.
    virtual void end_frame() = 0;
    /// Draws the finished Dear ImGui frame again into a picture and reads it back: a
    /// screenshot of the whole window.
    [[nodiscard]] virtual std::expected<Image, std::string> read_window() = 0;

    /// Number of errors the GPU has reported since the renderer was created. Anything but zero
    /// is a bug in the renderer.
    [[nodiscard]] virtual int error_count() const noexcept = 0;

protected:
    Renderer() = default;
    Renderer(const Renderer&) = default;
    Renderer& operator=(const Renderer&) = default;
};

} // namespace stf::gfx
