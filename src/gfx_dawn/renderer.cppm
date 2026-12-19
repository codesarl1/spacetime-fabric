// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The Dawn implementation of stf::gfx::Renderer.
//
// What the files of the Dawn renderer share: the layouts of what the shaders read, the
// helpers, and the renderer's class. Its member functions are defined in setup.cpp,
// pipelines.cpp, scene.cpp and window.cpp.

module;

#include <GLFW/glfw3.h>
#include <dawn/native/DawnNative.h>
#include <imgui.h>
#include <imgui_impl_wgpu.h>
#include <webgpu/webgpu_cpp.h>
#include <webgpu/webgpu_glfw.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <vector>

module stf.gfx_dawn:renderer;

import stf.gfx;

namespace stf::gfx {

// The scene picture: 8 bits per channel holding non-linear sRGB values, like the window, so
// that it can be shown in the user interface as it is. Drawn with four samples per pixel to
// smooth edges, into a 32-bit floating-point depth buffer (reversed: see OrbitCamera).
inline constexpr wgpu::TextureFormat scene_format = wgpu::TextureFormat::RGBA8Unorm;
inline constexpr wgpu::TextureFormat depth_format = wgpu::TextureFormat::Depth32Float;
inline constexpr std::uint32_t scene_samples = 4;
inline constexpr std::uint32_t max_picture_size = 8192; // what every WebGPU device supports

// Layout of the Frame structure in shaders/frame.wgsl.
struct FrameUniforms {
    Matrix4f view_rotation;
    Matrix4f projection;
    std::array<float, 4> light;
    std::array<float, 4> viewport;
};
static_assert(sizeof(FrameUniforms) == 160);
static_assert(sizeof(SphereInstance) == 48);
static_assert(sizeof(LinePoint) == 16);

// Layout of the Sheet structure in shaders/sheet_field.wgsl.
inline constexpr std::size_t max_sheet_patches = max_sheet_sources + 1;
struct SheetPatchUniforms {
    std::array<float, 4> place;
    std::array<float, 4> baseline;
    std::array<std::array<float, 4>, max_sheet_sources> sources;
    std::array<float, max_sheet_sources> edges;
};
struct SheetUniforms {
    std::array<float, 4> origin;
    std::array<float, 4> normal;
    std::array<float, 4> axis_u;
    std::array<float, 4> axis_v;
    std::array<float, 4> grid;
    std::array<float, 4> tilt;
    std::array<float, 4> background;
    std::array<std::uint32_t, 4> counts;
    std::array<std::uint32_t, 4> flags;
    std::array<float, max_sheet_sources> radii;
    std::array<float, max_sheet_sources> drawn;
    std::array<float, 4> anchor;
    std::array<SheetPatchUniforms, max_sheet_patches> patches;
};
static_assert(max_sheet_sources == 16); // the arrays in the shader are written out for sixteen
static_assert(sizeof(SheetPatchUniforms) == 352);
static_assert(sizeof(SheetUniforms) == 6272);

// Layout of the Lattice structure in shaders/lattice.wgsl.
struct LatticeSourceUniforms {
    std::array<float, 4> pull;
    std::array<float, 4> shape;
    std::array<float, 4> place;
};
struct LatticeUniforms {
    std::array<float, 4> center;
    std::array<float, 4> lines;
    std::array<float, 4> color;
    std::array<std::uint32_t, 4> counts;
    std::array<LatticeSourceUniforms, max_lattice_sources> sources;
};
static_assert(max_lattice_sources == 16); // as the array in the shader
static_assert(sizeof(LatticeUniforms) == 832);

// Layout of the Shells structure in shaders/shells.wgsl.
struct ShellUniforms {
    std::array<std::array<float, 4>, max_shell_patches> balls;
    std::array<float, 4> plane_origin; // w: how many patches there are
    std::array<float, 4> plane_normal; // w: 1 if the shells are cut open
    std::array<float, 4> look;         // x: opacity; y: how strongly the line on the plane is drawn
};
static_assert(max_shell_patches == 16); // as the array in the shader
static_assert(sizeof(ShellUniforms) == 304);
static_assert(sizeof(ShellVertex) == 28);

// Counted from Dawn's callbacks, which may come on a thread of its own (a device lost
// "spontaneously", errors in some backends).
struct ErrorLog {
    std::atomic<int> count = 0;
};

// Compiled shaders kept in files for the next start: Dawn's cache of what it compiles, which
// it asks for by a key of bytes that names the shader, the adapter, its driver, the settings
// and Dawn's own version, so that what was compiled for another of them is never taken. One
// file a key; a file is written whole or not at all. Dawn calls it from its own threads too.
class ShaderCache {
public:
    // Kept in `directory`, which is created if it is not there. If it holds more than
    // `most_bytes`, the files used longest ago go first, until half that is left.
    explicit ShaderCache(std::filesystem::path directory, std::uintmax_t most_bytes = std::uintmax_t{64} << 20U);

    // Usable: the folder exists.
    [[nodiscard]] bool usable() const noexcept { return usable_; }

    // How many bytes are kept under `key` (0: none) if `value` is empty; otherwise copies them
    // into `value`, which must be that large, and returns how many were copied.
    std::size_t load(std::span<const std::byte> key, std::span<std::byte> value) const;
    // Keeps `value` under `key`.
    void store(std::span<const std::byte> key, std::span<const std::byte> value) const;

private:
    [[nodiscard]] std::filesystem::path file_for(std::span<const std::byte> key) const;

    std::filesystem::path directory_;
    bool usable_ = false;
};

GpuApi to_api(wgpu::BackendType type);

wgpu::BackendType to_backend(GpuApi api);

std::string_view kind_name(wgpu::AdapterType type);

AdapterInfo describe(const wgpu::Adapter& adapter);

// A Dawn instance on which waiting for a GPU operation with a timeout is allowed.
wgpu::InstanceDescriptor instance_descriptor();

// Whether the environment variable STF_DAWN_TRACE is set, which asks for how long each step of
// setting the renderer up, of compiling what it draws with and of reading a picture back takes,
// on the error stream. Dawn translates the shaders for the GPU and compiles them while the
// renderer starts, which on some systems takes long; this says which step the time goes to.
inline bool tracing_steps() {
    static const bool wanted = std::getenv("STF_DAWN_TRACE") != nullptr;
    return wanted;
}

// The time since the last step, said when STF_DAWN_TRACE asks for it.
class StepTimes {
public:
    void operator()(std::string_view step) {
        const auto now = std::chrono::steady_clock::now();
        if (wanted_) {
            std::println(stderr, "dawn: {} took {:.3f} s", step, std::chrono::duration<double>(now - last_).count());
        }
        last_ = now;
    }

private:
    bool wanted_ = tracing_steps();
    std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
};

// All adapters (GPU x API combinations) the compiled-in APIs can find, best first.
std::vector<wgpu::Adapter> find_adapters(const dawn::native::Instance& instance, const RendererOptions& options);

std::string_view shader_text(std::string_view key);

wgpu::TextureFormat choose_surface_format(const wgpu::SurfaceCapabilities& capabilities);

wgpu::PresentMode choose_present_mode(const wgpu::SurfaceCapabilities& capabilities, bool vsync);

class DawnRenderer final : public Renderer {
public:
    DawnRenderer() = default;
    DawnRenderer(const DawnRenderer&) = delete;
    DawnRenderer& operator=(const DawnRenderer&) = delete;

    ~DawnRenderer() override;

    std::expected<void, std::string> initialise(GLFWwindow* window, const RendererOptions& options);

    [[nodiscard]] std::string_view name() const noexcept override { return "dawn"; }
    [[nodiscard]] const AdapterInfo& adapter() const noexcept override { return adapter_info_; }
    [[nodiscard]] ShaderMath shader_math() const noexcept override { return shader_math_; }
    [[nodiscard]] int error_count() const noexcept override { return errors_->count; }

    // --- The scene ------------------------------------------------------------------------

    [[nodiscard]] std::optional<Preparation> preparing() override;

    void finish_preparing() override;
    void let_go_of_window() override;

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

    // A shader as its two stages are given it: the one that places things and the one that
    // colours them. They are one module unless only the first is to compute as written
    // (ShaderMath::exact_geometry): strictness belongs to a module, so the text is then
    // compiled twice.
    struct Shader {
        wgpu::ShaderModule vertex;
        wgpu::ShaderModule fragment;
    };

    // A shader made of the named pieces of text, one after the other.
    [[nodiscard]] Shader compile(std::initializer_list<std::string_view> keys) const;

    [[nodiscard]] wgpu::Buffer make_buffer(wgpu::BufferUsage usage, std::uint64_t size) const;

    void create_scene_resources();

    void create_shell_pipeline(const wgpu::PipelineLayout& layout);

    void create_sphere_pipeline(const wgpu::PipelineLayout& layout);

    // What makes a see-through surface or line: blended over what is there. The picture itself
    // stays opaque.
    [[nodiscard]] static wgpu::BlendState blend_over();

    void create_sheet_pipelines(const wgpu::PipelineLayout& layout);

    // Fills in what the sheet's shaders read, and makes sure the mesh's triangles are there.
    // Returns the number of patches to draw.
    std::uint32_t upload_sheet(const SceneFrame& frame);

    // Sends the shells to the GPU. Returns the number of indices to draw.
    std::uint32_t upload_shells(const ShellFrame& shells);

    // Fills in what the lattice's shader reads. Returns the number of pieces of line to draw.
    std::uint32_t upload_lattice(const LatticeFrame& lattice);

    void create_line_pipeline(const wgpu::PipelineLayout& layout, std::string_view vertex_entry,
                              wgpu::RenderPipeline& pipeline, std::string_view what);

    // Has Dawn make a pipeline that draws the scene on threads of its own: compiling the
    // shaders for the GPU is what takes the time. It is put in `pipeline` when it is made (see
    // preparing()); `what` it draws is said meanwhile.
    void prepare(const wgpu::RenderPipelineDescriptor& descriptor, wgpu::RenderPipeline& pipeline,
                 std::string_view what);

    std::expected<void, std::string> attach_to_window(GLFWwindow* window, const RendererOptions& options);

    // What places the scene picture in the window: see shaders/blit.wgsl.
    void create_blit_pipeline();

    // --- Per frame --------------------------------------------------------------------------

    // (Re)creates the textures of the scene picture when its size changes.
    void ensure_scene_target(std::uint32_t width, std::uint32_t height);

    // Copies `bytes` of per-frame data into a vertex buffer, enlarging it first if necessary.
    void upload(wgpu::Buffer& buffer, std::uint64_t& capacity, const void* data, std::uint64_t bytes,
                wgpu::BufferUsage usage = wgpu::BufferUsage::Vertex) const;

    // Called by ImGui in the middle of the user interface's render pass.
    void blit_scene(const ImDrawCmd& command) const;

    // Encodes one render pass that clears `target` and draws the current ImGui frame into it.
    static void encode_ui_pass(const wgpu::CommandEncoder& encoder, const wgpu::TextureView& target);

    // Adds a copy of `texture` to a buffer to the commands in `encoder`, runs them, and returns
    // the picture as rows of RGBA bytes.
    [[nodiscard]] std::expected<Image, std::string> read_back(const wgpu::CommandEncoder& encoder,
                                                              const wgpu::Texture& texture, wgpu::TextureFormat format,
                                                              std::uint32_t width, std::uint32_t height) const;

    // Declared in the order they must be created; destroyed in reverse. The error log comes
    // first because the device reports into it until its last moment, and the cache of
    // shaders next because Dawn's threads keep what they compile in it until then.
    std::unique_ptr<ErrorLog> errors_ = std::make_unique<ErrorLog>();
    std::unique_ptr<ShaderCache> shader_cache_; // none unless one is asked for
    std::unique_ptr<dawn::native::Instance> native_instance_;
    wgpu::Instance instance_;
    wgpu::Adapter adapter_;
    AdapterInfo adapter_info_;
    wgpu::Device device_;
    ShaderMath shader_math_ = ShaderMath::fast; // which shaders are told to compute as written
    wgpu::Queue queue_;

    // The pipelines of the scene that are being made (see prepare).
    struct Step {
        std::string_view what;
        wgpu::Future future;
        bool done = false;
    };
    std::vector<Step> steps_;
    std::chrono::steady_clock::time_point preparation_began_{};

    // The scene.
    wgpu::Buffer frame_buffer_;
    wgpu::BindGroup frame_bind_group_;
    wgpu::RenderPipeline sphere_pipeline_;
    wgpu::RenderPipeline line_pipeline_;
    wgpu::RenderPipeline line_on_sheet_pipeline_;
    wgpu::RenderPipeline lattice_pipeline_;
    wgpu::Buffer lattice_buffer_;
    wgpu::BindGroup lattice_bind_group_;
    wgpu::RenderPipeline shell_pipeline_;
    wgpu::Buffer shell_buffer_;
    wgpu::BindGroup shell_bind_group_;
    wgpu::Buffer shell_vertices_;
    std::uint64_t shell_vertices_capacity_ = 0;
    wgpu::Buffer shell_indices_;
    std::uint64_t shell_indices_capacity_ = 0;
    wgpu::RenderPipeline sheet_depth_pipeline_;
    wgpu::RenderPipeline sheet_pipeline_;
    wgpu::RenderPipeline flat_grid_pipeline_;
    wgpu::Buffer sheet_buffer_;
    wgpu::BindGroup sheet_bind_group_;
    std::unique_ptr<SheetUniforms> sheet_uniforms_ = std::make_unique<SheetUniforms>();
    wgpu::Buffer sheet_indices_;
    std::uint32_t sheet_index_count_ = 0;
    std::uint32_t sheet_rings_ = 0;
    std::uint32_t sheet_sectors_ = 0;
    wgpu::Buffer sphere_vertices_;
    wgpu::Buffer sphere_indices_;
    std::uint32_t sphere_index_count_ = 0;
    wgpu::Buffer sphere_instances_;
    std::uint64_t sphere_instances_capacity_ = 0;
    wgpu::Buffer line_points_;
    std::uint64_t line_points_capacity_ = 0;
    wgpu::Texture scene_color_;
    wgpu::TextureView scene_color_view_;
    wgpu::TextureView scene_msaa_view_;
    wgpu::TextureView scene_depth_view_;
    std::uint32_t scene_width_ = 0;
    std::uint32_t scene_height_ = 0;

    // The window and the user interface.
    wgpu::Surface surface_;
    wgpu::SurfaceConfiguration surface_configuration_;
    bool surface_configured_ = false;
    wgpu::Texture surface_texture_; // the window's picture for the frame in progress
    bool imgui_ = false;
    wgpu::BindGroupLayout blit_layout_;
    wgpu::RenderPipeline blit_pipeline_;
    wgpu::Buffer placement_buffer_;
    wgpu::Sampler scene_sampler_;
    wgpu::BindGroup scene_bind_group_;
};

} // namespace stf::gfx
