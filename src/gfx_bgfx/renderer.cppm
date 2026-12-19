// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The bgfx implementation of stf::gfx::Renderer.
//
// bgfx collects what is to be drawn and draws it when bgfx::frame() is called. So that the
// renderer behaves like the interface says (the scene picture is there when render_scene
// returns), each step ends with a frame of its own: one for the scene, without showing
// anything in the window (BGFX_FRAME_FLUSH), and one for the user interface, which is shown.
//
// What the files of the bgfx renderer share: the layouts of what the shaders read, the
// helpers, and the renderer's class. Its member functions are defined in setup.cpp,
// scene.cpp and window.cpp.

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

module stf.gfx_bgfx:renderer;

import stf.gfx;

namespace stf::gfx {

// The scene picture: 8 bits per channel holding non-linear sRGB values, like the window, so
// that it can be shown in the user interface as it is. Drawn with four samples per pixel to
// smooth edges, into a 32-bit floating-point depth buffer (reversed: see OrbitCamera).
inline constexpr std::uint64_t scene_samples = BGFX_TEXTURE_RT_MSAA_X4;
inline constexpr std::uint32_t max_picture_size = 8192; // as the Dawn renderer

// bgfx draws in "views", in the order of their numbers; each has a target of its own.
inline constexpr bgfx::ViewId scene_view = 0;   // the scene, into its picture
inline constexpr bgfx::ViewId window_view = 1;  // the user interface, into the window
inline constexpr bgfx::ViewId picture_view = 2; // the user interface, into a picture (read_window)
inline constexpr bgfx::ViewId copy_view = 3;    // copies a picture to where it can be read back from

// Colours bgfx clears with are kept in a palette.
inline constexpr std::uint8_t scene_background = 0;
inline constexpr std::uint8_t window_background = 1;

// What the shaders read: lists of vectors of four floats (see shaders/sheet_field.sh and
// shaders/lattice.sh for what each holds).
inline constexpr std::size_t max_sheet_patches = max_sheet_sources + 1;
struct SheetVectors {
    std::array<float, 4> origin;
    std::array<float, 4> normal;
    std::array<float, 4> axis_u;
    std::array<float, 4> axis_v;
    std::array<float, 4> grid;
    std::array<float, 4> tilt;
    std::array<float, 4> background;
    std::array<float, 4> counts;
    std::array<float, 4> flags;
    std::array<float, max_sheet_sources> radii;
    std::array<float, max_sheet_sources> drawn;
    std::array<float, 4> anchor;
};
struct SheetPatchVectors {
    std::array<float, 4> place;
    std::array<float, 4> baseline;
    std::array<std::array<float, 4>, max_sheet_sources> sources;
    std::array<float, max_sheet_sources> edges;
};
inline constexpr std::uint16_t sheet_vectors = 18;
inline constexpr std::uint16_t sheet_patch_vectors = 22;
static_assert(max_sheet_sources == 16); // the lists in the shaders are written out for sixteen
static_assert(sizeof(SheetVectors) == sheet_vectors * 16);
static_assert(sizeof(SheetPatchVectors) == sheet_patch_vectors * 16);

struct LatticeSourceVectors {
    std::array<float, 4> pull;
    std::array<float, 4> shape;
    std::array<float, 4> place;
};
struct LatticeVectors {
    std::array<float, 4> center;
    std::array<float, 4> lines;
    std::array<float, 4> color;
    std::array<float, 4> counts;
    std::array<LatticeSourceVectors, max_lattice_sources> sources;
};
inline constexpr std::uint16_t lattice_vectors = 52;
static_assert(max_lattice_sources == 16); // as the list in the shader
static_assert(sizeof(LatticeVectors) == lattice_vectors * 16);

// One segment of a line, as an instance: both ends and their colours.
struct LineSegment {
    std::array<float, 4> start;
    std::array<float, 4> end;
    std::array<float, 4> start_color;
    std::array<float, 4> end_color;
};
static_assert(sizeof(LineSegment) == 64);
static_assert(sizeof(SphereInstance) == 48);
static_assert(sizeof(ShellVertex) == 28);
static_assert(max_shell_patches == 16); // as the array in the shader

// What bgfx reports to. It calls `fatal` for what it cannot recover from and, in builds with
// its checks compiled in (Debug), for every misuse of its interface.
struct Callbacks final : bgfx::CallbackI {
    int errors = 0;
    bool quiet = false; // while only looking for what there is to draw with

    void fatal(const char* file, std::uint16_t line, bgfx::Fatal::Enum code, const char* text) override {
        ++errors;
        if (!quiet) {
            std::println(stderr, "GPU error: {} (bgfx code {}, {}:{})", text != nullptr ? text : "",
                         static_cast<int>(code), file != nullptr ? file : "", line);
        }
    }
    void traceVargs(const char* /*file*/, std::uint16_t /*line*/, const char* format, va_list arguments) override {
        // What bgfx is doing, in great detail, in builds with its checks compiled in. Shown on request.
        static const bool wanted = std::getenv("STF_BGFX_TRACE") != nullptr;
        if (wanted && !quiet) {
            std::vfprintf(stderr, format, arguments);
        }
    }
    void screenShot(const char*, std::uint32_t, std::uint32_t, std::uint32_t, bgfx::TextureFormat::Enum, const void*,
                    std::uint32_t, bool) override {}
};

// bgfx is one per process.
bool context_alive = false;

GpuApi to_api(bgfx::RendererType::Enum type);

bgfx::RendererType::Enum to_type(GpuApi api);

// The APIs in the order they are tried when none is asked for.
inline constexpr std::array preference = {GpuApi::metal,  GpuApi::d3d12,  GpuApi::d3d11,
                                          GpuApi::vulkan, GpuApi::opengl, GpuApi::opengles};

bool compiled_in(GpuApi api);

bool is_software(std::uint16_t vendor);

std::string_view vendor_name(std::uint16_t vendor);

// bgfx tells who made the GPU and a number for it; neither its name nor its kind.
AdapterInfo describe(const bgfx::Caps& caps);

// How bgfx is started on `api`: without a window unless one is filled in afterwards.
bgfx::Init start_up(GpuApi api, bool software, Callbacks* callbacks);

// Starts bgfx on `api` without a window and stops it again, to see what it would draw with.
std::optional<AdapterInfo> probe(GpuApi api, bool software);

// Every adapter this build can use, best first; found once, and only while no renderer
// exists (bgfx cannot be started a second time to look).
struct KnownAdapters {
    bool looked = false;
    std::vector<AdapterInfo> adapters;
};

const std::vector<AdapterInfo>& known_adapters();

std::vector<AdapterInfo> matching_adapters(const RendererOptions& options);

// Metal compiles shaders with "fast" arithmetic unless told otherwise, and bgfx does not tell
// it: results may then be rearranged and rounded more freely than the arithmetic in the
// shaders was written for, which far from the centre of the sheet costs it pixels (three, in
// the tests of the sheet). The source of a shader can ask for arithmetic as written, in a
// line of its own; Metal's middle setting, "relaxed", does not help here.
//
// Nothing of the kind is done for the other APIs. Direct3D's shaders are compiled when the
// program is built, by bgfx's shaderc, which has no switch for IEEE strictness: they are exact
// by what they say themselves (STF_EXACT in frame.sh, HLSL's precise), whatever is asked.
// SPIR-V and GLSL let a multiplication and an addition be fused unless an operation is marked
// otherwise, which shaderc does not do: there the driver decides.
inline constexpr std::string_view metal_source_start = "#include <metal_stdlib>";

inline constexpr std::string_view metal_exact_arithmetic = "#pragma METAL fp math_mode(safe)\n";

// A shader compiled for Metal is its source with a description in front; the source is
// preceded by its length and followed by a zero. Returns the shader with `line` put before
// its source, or nothing if it is not laid out like that.
std::optional<std::vector<std::uint8_t>> with_line_before_metal_source(std::span<const std::uint8_t> shader,
                                                                       std::string_view line);

// Dear ImGui names a texture by a number, and none by 0; bgfx's numbers start at 0.
ImTextureID to_imgui(bgfx::TextureHandle texture);

bgfx::TextureHandle from_imgui(ImTextureID id);

// Marks, in Dear ImGui's list of what to draw, where the scene picture goes (see show_scene)
// and where ImGui asks for its own state back, which nothing here takes away.
void scene_picture_marker(const ImDrawList*, const ImDrawCmd*);

void reset_state_marker(const ImDrawList*, const ImDrawCmd*);

template <typename Handle>
void destroy_if_valid(Handle& handle) {
    if (bgfx::isValid(handle)) {
        bgfx::destroy(handle);
        handle = BGFX_INVALID_HANDLE;
    }
}

class BgfxRenderer final : public Renderer {
public:
    BgfxRenderer() = default;
    BgfxRenderer(const BgfxRenderer&) = delete;
    BgfxRenderer& operator=(const BgfxRenderer&) = delete;

    ~BgfxRenderer() override;

    std::expected<void, std::string> initialise(GLFWwindow* window, const RendererOptions& options);

    [[nodiscard]] std::string_view name() const noexcept override { return "bgfx"; }
    [[nodiscard]] const AdapterInfo& adapter() const noexcept override { return adapter_info_; }
    [[nodiscard]] ShaderMath shader_math() const noexcept override { return shader_math_; }
    [[nodiscard]] int error_count() const noexcept override { return callbacks_->errors; }

    // --- The scene ------------------------------------------------------------------------

    void render_scene(const SceneFrame& frame) override;

    [[nodiscard]] std::expected<Image, std::string> read_scene() override;

    // --- The window and the user interface ------------------------------------------------

    [[nodiscard]] bool begin_frame(std::uint32_t width, std::uint32_t height) override;

    void begin_ui() override;

    void show_scene(float x0, float y0, float x1, float y1) override;

    void end_frame() override;

    [[nodiscard]] std::expected<Image, std::string> read_window() override;

private:
    // --- Set-up -----------------------------------------------------------------------------

    void failed(std::string_view what);

    // The compiled shader of that name for the API in use.
    [[nodiscard]] bgfx::ShaderHandle shader(std::string_view name);

    [[nodiscard]] bgfx::ProgramHandle program(std::string_view vertex, std::string_view fragment);

    void create_scene_resources();

    // Installs this renderer as Dear ImGui's.
    void attach_ui();

    void detach_ui();

    // --- The scene, per frame ---------------------------------------------------------------

    // (Re)creates the textures of the scene picture when its size changes.
    void ensure_scene_target(std::uint16_t width, std::uint16_t height);

    // The shells add their light to the finished picture, wherever no body is in front of them.
    void draw_shells(const ShellFrame& shells);

    void draw_spheres(const SceneFrame& frame);

    // The segments of one line among the instances.
    struct SegmentRange {
        std::uint32_t first = 0;
        std::uint32_t count = 0;
        bool on_sheet = false;
    };

    // Turns the lines of the frame into one instance for each segment. bgfx reads instances
    // from one list only, so the two ends of a segment cannot come from the list of points
    // read twice, as the Dawn renderer does it; they are written out here.
    [[nodiscard]] std::vector<SegmentRange> upload_lines(const SceneFrame& frame, bgfx::InstanceDataBuffer& segments);

    // Fills in what the sheet's shaders read, and makes sure the mesh's triangles are there.
    // Returns the number of patches to draw.
    std::uint32_t upload_sheet(const SceneFrame& frame);

    // Fills in what the lattice's shader reads. Returns the number of pieces of line to draw.
    std::uint32_t upload_lattice(const LatticeFrame& lattice);

    // --- The user interface, per frame ------------------------------------------------------

    void create_or_update_texture(ImTextureData& texture);

    static void destroy_texture(ImTextureData& texture);

    // Clears `target` (the window, if the handle is not a valid one) and draws the current
    // ImGui frame into it.
    void draw_ui(bgfx::ViewId view, bgfx::FrameBufferHandle target, std::uint32_t width, std::uint32_t height);

    // --- Reading back -----------------------------------------------------------------------

    // Copies `texture` to where the CPU can read it, waits for the copy and returns the
    // picture as rows of RGBA bytes.
    [[nodiscard]] std::expected<Image, std::string> read_back(bgfx::TextureHandle texture, std::uint16_t width,
                                                              std::uint16_t height);

    // What bgfx reports to; it must outlive bgfx's last moment.
    std::unique_ptr<Callbacks> callbacks_ = std::make_unique<Callbacks>();
    bool started_ = false;
    ShaderMath shader_math_ = ShaderMath::exact; // see RendererOptions
    AdapterInfo adapter_info_;
    bool bottom_up_ = false; // pictures are kept with the bottom row first (OpenGL)

    // The scene.
    bgfx::ProgramHandle sphere_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle line_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle line_on_sheet_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle lattice_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle sheet_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle flat_grid_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle shell_program_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle shell_balls_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle shell_look_ = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout shell_layout_;
    bgfx::DynamicVertexBufferHandle shell_vertices_ = BGFX_INVALID_HANDLE;
    bgfx::DynamicIndexBufferHandle shell_indices_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle view_rotation_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle projection_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle light_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle viewport_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sheet_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sheet_patches_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle lattice_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle patch_ = BGFX_INVALID_HANDLE;
    std::vector<SheetPatchVectors> sheet_patch_vectors_;
    bgfx::IndexBufferHandle sheet_indices_ = BGFX_INVALID_HANDLE;
    std::uint32_t sheet_vertex_count_ = 0;
    std::uint32_t sheet_rings_ = 0;
    std::uint32_t sheet_sectors_ = 0;
    bgfx::VertexBufferHandle sphere_vertices_ = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle sphere_indices_ = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle scene_target_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle scene_color_ = BGFX_INVALID_HANDLE; // owned by scene_target_
    std::uint16_t scene_width_ = 0;
    std::uint16_t scene_height_ = 0;

    // Reading back.
    bgfx::TextureHandle copy_ = BGFX_INVALID_HANDLE;
    std::uint16_t copy_width_ = 0;
    std::uint16_t copy_height_ = 0;
    // Where reads that did not arrive in time may still be written by bgfx: kept, and never
    // used again, until bgfx is shut down.
    std::vector<std::unique_ptr<std::uint8_t[]>> abandoned_reads_;

    // The window and the user interface.
    bool ui_ = false;
    std::uint32_t window_width_ = 0;
    std::uint32_t window_height_ = 0;
    std::uint32_t reset_flags_ = BGFX_RESET_NONE;
    bgfx::ProgramHandle blit_program_ = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle ui_program_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle placement_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle picture_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle screen_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle scene_sampler_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle texture_sampler_ = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout ui_layout_;
    std::vector<std::array<float, 4>> placements_; // of the scene picture, in the ImGui frame being built
    bgfx::FrameBufferHandle window_picture_target_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle window_picture_ = BGFX_INVALID_HANDLE; // owned by window_picture_target_
    std::uint16_t window_picture_width_ = 0;
    std::uint16_t window_picture_height_ = 0;
};

} // namespace stf::gfx
