// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the program remembers between runs: as a value, as text and as a file.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

import stf.gfx;
import stf.view;

using stf::gfx::GpuApi;
using stf::gfx::ShaderMath;
using stf::view::Preferences;

namespace {

// A directory of its own for a test, removed with it.
struct Scratch {
    Scratch()
        : path(
              std::filesystem::temp_directory_path() /
              ("stf-test-preferences-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        std::filesystem::create_directories(path);
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    std::filesystem::path path;
};

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// What a build might start with.
const Preferences build{.renderer = "dawn", .kernels = "eigen", .typeface = "plex"};

} // namespace

TEST_CASE("preferences start exact, automatic and in step with the display", "[view][preferences]") {
    const Preferences preferences;
    CHECK(preferences.renderer.empty());
    CHECK(preferences.gpu_api == GpuApi::automatic);
    CHECK(preferences.shader_math == ShaderMath::exact);
    CHECK(preferences.vsync);
    CHECK(preferences.frame_limit == 0); // no limit but the display's
    CHECK(preferences.kernels.empty());
    CHECK(preferences.typeface.empty());
    CHECK(preferences == Preferences{});
    CHECK_FALSE(preferences == build);
}

TEST_CASE("preferences say what a renderer is asked for", "[view][preferences]") {
    Preferences preferences = build;
    preferences.gpu_api = GpuApi::vulkan;
    preferences.shader_math = ShaderMath::exact_geometry;
    preferences.vsync = false;
    const stf::gfx::RendererOptions options = stf::view::renderer_options(preferences, {.software = true});
    CHECK(options.api == GpuApi::vulkan);
    CHECK(options.shader_math == ShaderMath::exact_geometry);
    CHECK_FALSE(options.vsync);
    CHECK(options.software); // what the preferences do not cover is the caller's

    const stf::gfx::RendererOptions plain = stf::view::renderer_options(build);
    CHECK(plain.api == GpuApi::automatic);
    CHECK(plain.shader_math == ShaderMath::exact);
    CHECK(plain.vsync);
    CHECK_FALSE(plain.software);
}

TEST_CASE("preferences are written as the lines that differ from the program's own choices", "[view][preferences]") {
    // Nothing chosen: nothing but the comment at the top.
    const std::string nothing = stf::view::preferences_text(build, build);
    CHECK(nothing.starts_with("# "));
    CHECK(nothing.find('=') == std::string::npos);
    for (std::size_t at = 0; at < nothing.size(); at = nothing.find('\n', at) + 1) {
        CHECK(nothing[at] == '#'); // every line of it a comment
    }

    Preferences chosen = build;
    chosen.shader_math = ShaderMath::exact_geometry;
    const std::string one = stf::view::preferences_text(chosen, build);
    CHECK(one == nothing + "shader-arithmetic = geometry\n");

    chosen.renderer = "bgfx";
    chosen.gpu_api = GpuApi::metal;
    chosen.shader_math = ShaderMath::fast;
    chosen.vsync = false;
    chosen.frame_limit = 60;
    chosen.kernels = "highway";
    chosen.typeface = "b612";
    CHECK(stf::view::preferences_text(chosen, build) == nothing + "renderer = bgfx\n"
                                                                  "gpu-api = metal\n"
                                                                  "shader-arithmetic = fast\n"
                                                                  "vsync = off\n"
                                                                  "frame-limit = 60\n"
                                                                  "kernels = highway\n"
                                                                  "typeface = b612\n");

    // What differs is counted from the defaults given, not from an empty set.
    Preferences other_build = build;
    other_build.kernels = "highway";
    other_build.vsync = false;
    other_build.frame_limit = 60;
    CHECK(stf::view::preferences_text(chosen, other_build) == nothing + "renderer = bgfx\n"
                                                                        "gpu-api = metal\n"
                                                                        "shader-arithmetic = fast\n"
                                                                        "typeface = b612\n");
    CHECK(stf::view::preferences_text(build, other_build) ==
          nothing + "vsync = on\nframe-limit = off\nkernels = eigen\n");
    // So with the arithmetic: a build whose own choice is the fast one is told of exact, not of fast.
    Preferences fast_build = build;
    fast_build.shader_math = ShaderMath::fast;
    CHECK(stf::view::preferences_text(fast_build, fast_build) == nothing);
    CHECK(stf::view::preferences_text(build, fast_build) == nothing + "shader-arithmetic = exact\n");
    chosen = fast_build;
    chosen.shader_math = ShaderMath::exact_geometry;
    CHECK(stf::view::preferences_text(chosen, fast_build) == nothing + "shader-arithmetic = geometry\n");
}

TEST_CASE("preferences are read back from their text", "[view][preferences]") {
    Preferences chosen = build;
    chosen.renderer = "bgfx";
    chosen.gpu_api = GpuApi::d3d12;
    chosen.shader_math = ShaderMath::exact_geometry;
    chosen.vsync = false;
    chosen.frame_limit = 144;
    chosen.kernels = "xsimd";
    chosen.typeface = "classic";
    const auto read = stf::view::parse_preferences(stf::view::preferences_text(chosen, build), build);
    CHECK(read.preferences == chosen);
    CHECK(read.ignored.empty());

    // What is not in the text is the default given; so a text with nothing is the defaults.
    const auto nothing = stf::view::parse_preferences("", build);
    CHECK(nothing.preferences == build);
    CHECK(nothing.ignored.empty());
    const auto partial = stf::view::parse_preferences("kernels = scalar\n", build);
    CHECK(partial.preferences.kernels == "scalar");
    CHECK(partial.preferences.renderer == "dawn");
    CHECK(partial.preferences.typeface == "plex");
    CHECK(partial.preferences.vsync);

    // Spaces, comments, empty lines, Windows line ends and a last line without an end.
    const auto loose = stf::view::parse_preferences(
        "  # a comment\r\n\r\n   vsync=off  \r\n\tgpu-api\t=\tauto\r\nshader-arithmetic =fast", chosen);
    CHECK(loose.ignored.empty());
    CHECK_FALSE(loose.preferences.vsync);
    CHECK(loose.preferences.gpu_api == GpuApi::automatic);
    CHECK(loose.preferences.shader_math == ShaderMath::fast);
    CHECK(loose.preferences.renderer == "bgfx");

    // Each value has its words.
    CHECK(stf::view::parse_preferences("vsync = on\n", chosen).preferences.vsync);
    CHECK(stf::view::parse_preferences("shader-arithmetic = exact\n", chosen).preferences.shader_math ==
          ShaderMath::exact);
    CHECK(stf::view::parse_preferences("gpu-api = opengles\n", build).preferences.gpu_api == GpuApi::opengles);
    // The later line of two counts.
    CHECK(stf::view::parse_preferences("kernels = scalar\nkernels = highway\n", build).preferences.kernels ==
          "highway");
}

TEST_CASE("a line of preferences that cannot be understood changes nothing and is reported", "[view][preferences]") {
    const auto read = stf::view::parse_preferences("renderer = bgfx\n"
                                                   "colour = blue\n"              // 2: no such preference
                                                   "vsync = maybe\n"              // 3
                                                   "gpu-api = glide\n"            // 4
                                                   "shader-arithmetic = sloppy\n" // 5
                                                   "just some words\n"            // 6: no key = value
                                                   "kernels =\n"                  // 7: no name
                                                   "typeface = two words\n"       // 8: not one name
                                                   "renderer = \n"                // 9
                                                   "kernels = scalar\n",
                                                   build);
    CHECK(read.preferences.renderer == "bgfx"); // what can be understood counts
    CHECK(read.preferences.kernels == "scalar");
    CHECK(read.preferences.vsync);
    CHECK(read.preferences.gpu_api == GpuApi::automatic);
    CHECK(read.preferences.shader_math == ShaderMath::exact);
    CHECK(read.preferences.typeface == "plex");
    REQUIRE(read.ignored.size() == 8);
    CHECK(read.ignored[0] == "line 2: 'colour = blue' is not a preference this program knows");
    CHECK(read.ignored[1].starts_with("line 3: 'vsync = maybe'"));
    CHECK(read.ignored[2].starts_with("line 4: 'gpu-api = glide'"));
    CHECK(read.ignored[3].starts_with("line 5: 'shader-arithmetic = sloppy'"));
    CHECK(read.ignored[4] == "line 6: 'just some words' is not of the form key = value");
    CHECK(read.ignored[5].starts_with("line 7: 'kernels = '"));
    CHECK(read.ignored[6].starts_with("line 8: 'typeface = two words'"));
    CHECK(read.ignored[7].starts_with("line 9: 'renderer = '"));
}

TEST_CASE("preferences are kept in a file and found there again", "[view][preferences][disk]") {
    const Scratch scratch;
    const std::filesystem::path file = scratch.path / "deeper" / "still" / "preferences.ini";

    // No file: the defaults, and nothing to report.
    const auto none = stf::view::read_preferences(file, build);
    CHECK(none.preferences == build);
    CHECK(none.ignored.empty());
    CHECK_FALSE(std::filesystem::exists(file)); // reading leaves nothing behind

    Preferences chosen = build;
    chosen.shader_math = ShaderMath::exact_geometry;
    chosen.kernels = "highway";
    REQUIRE(stf::view::write_preferences(chosen, build, file).has_value()); // its directories are made
    CHECK(contents(file) == stf::view::preferences_text(chosen, build));
    const auto read = stf::view::read_preferences(file, build);
    CHECK(read.preferences == chosen);
    CHECK(read.ignored.empty());

    // Written again, the file holds the new choices and nothing of the old.
    REQUIRE(stf::view::write_preferences(build, build, file).has_value());
    CHECK(contents(file) == stf::view::preferences_text(build, build));
    CHECK(stf::view::read_preferences(file, build).preferences == build);

    // A file written by hand, with a mistake in it.
    std::ofstream(file) << "typeface = b612\nrenderer: bgfx\n";
    const auto mended = stf::view::read_preferences(file, build);
    CHECK(mended.preferences.typeface == "b612");
    CHECK(mended.preferences.renderer == "dawn");
    REQUIRE(mended.ignored.size() == 1);
    CHECK(mended.ignored[0].starts_with("line 2: "));

    // Where nothing can be written, that is said, with the file's name.
    const std::filesystem::path blocked = scratch.path / "a-file";
    std::ofstream(blocked) << "in the way\n";
    const auto failed = stf::view::write_preferences(chosen, build, blocked / "preferences.ini");
    REQUIRE_FALSE(failed.has_value());
    CHECK(failed.error() == "cannot write the preferences to '" + (blocked / "preferences.ini").string() + "'");
    // And what is there in place of a file is reported, not taken for preferences.
    const auto directory = stf::view::read_preferences(scratch.path, build);
    CHECK(directory.preferences == build);
    REQUIRE(directory.ignored.size() == 1);
    CHECK(directory.ignored[0] == "cannot read '" + scratch.path.string() + "'");
    // Nor a file larger than any file of preferences (it is sparse, and costs no disk).
    const std::filesystem::path huge = scratch.path / "huge.ini";
    std::ofstream(huge).put('#');
    std::filesystem::resize_file(huge, 2U << 20U);
    const auto large = stf::view::read_preferences(huge, build);
    CHECK(large.preferences == build);
    REQUIRE(large.ignored.size() == 1);
    CHECK(large.ignored[0] == "cannot read '" + huge.string() + "'");
    // A byte-order mark at the start is not taken for part of the first line.
    const std::filesystem::path marked = scratch.path / "marked.ini";
    std::ofstream(marked, std::ios::binary) << "\xEF\xBB\xBF" << "frame-limit = 30\n";
    const auto with_mark = stf::view::read_preferences(marked, build);
    CHECK(with_mark.ignored.empty());
    CHECK(with_mark.preferences.frame_limit == 30);
}

TEST_CASE("a limit on pictures a second is a whole number from 1 to 1000, or off", "[view][preferences]") {
    Preferences limited = build;
    limited.frame_limit = 120;
    CHECK(stf::view::parse_preferences("frame-limit = 30\n", build).preferences.frame_limit == 30);
    CHECK(stf::view::parse_preferences("frame-limit = 1\n", build).preferences.frame_limit == 1);
    CHECK(stf::view::parse_preferences("frame-limit = 1000\n", build).preferences.frame_limit == 1000);
    CHECK(stf::view::parse_preferences("frame-limit = off\n", limited).preferences.frame_limit == 0);
    CHECK(stf::view::most_frames_a_second == 1000);

    // Anything else changes nothing and is reported.
    for (const char* const value : {"0", "1001", "-60", "60fps", "60.5", "fast", "on", ""}) {
        CAPTURE(value);
        const auto read = stf::view::parse_preferences(std::string("frame-limit = ") + value + "\n", limited);
        CHECK(read.preferences.frame_limit == 120);
        REQUIRE(read.ignored.size() == 1);
        CHECK(read.ignored[0].starts_with("line 1: 'frame-limit = "));
    }
}

TEST_CASE("what the mouse does is kept as lines of its own, and read back", "[view][preferences][mouse]") {
    const std::string nothing = stf::view::preferences_text(build, build);
    Preferences chosen = build;
    chosen.controls.left = stf::view::Drag::move;
    chosen.controls.right = stf::view::Drag::zoom;
    chosen.controls.middle = stf::view::Drag::turn;
    chosen.controls.shift = stf::view::Drag::nothing;
    chosen.controls.invert_zoom = true;
    chosen.controls.zoom_step = 5;
    const std::string text = stf::view::preferences_text(chosen, build);
    CHECK(text == nothing + "drag-left = move\n"
                            "drag-right = zoom\n"
                            "drag-middle = turn\n"
                            "drag-shift = nothing\n"
                            "invert-zoom = on\n"
                            "zoom-step = 5\n");
    const auto read = stf::view::parse_preferences(text, build);
    CHECK(read.preferences == chosen);
    CHECK(read.ignored.empty());

    // As the program has it unless told otherwise: nothing to write.
    CHECK(build.controls == stf::view::MouseControls{});
    CHECK(stf::view::preferences_text(build, build) == nothing);

    // What cannot be understood changes nothing and is reported.
    for (const char* const line : {"drag-left = fly", "drag-shift = ", "drag-left = Turn", "drag-sideways = turn",
                                   "invert-zoom = yes", "zoom-step = 0", "zoom-step = 51", "zoom-step = 10%"}) {
        CAPTURE(line);
        const auto refused = stf::view::parse_preferences(std::string(line) + "\n", chosen);
        CHECK(refused.preferences == chosen);
        CHECK(refused.ignored.size() == 1);
    }
    CHECK(stf::view::parse_preferences("zoom-step = 1\n", build).preferences.controls.zoom_step == 1);
    CHECK(stf::view::parse_preferences("zoom-step = 50\n", build).preferences.controls.zoom_step == 50);
}

TEST_CASE("the mouse's settings say what a drag does and how far the wheel zooms", "[view][preferences][mouse]") {
    using stf::view::Drag;
    stf::view::MouseControls controls;
    // As before there were settings: the left button turns, the others and Shift move.
    CHECK(controls.drag(0, false) == Drag::turn);
    CHECK(controls.drag(1, false) == Drag::move);
    CHECK(controls.drag(2, false) == Drag::move);
    CHECK(controls.drag(0, true) == Drag::move);
    CHECK(controls.zoom_factor(1.0) == 0.85);
    CHECK(std::abs(controls.zoom_factor(-2.0) - 1.0 / (0.85 * 0.85)) < 1e-12);
    CHECK(controls.description() == "Left-drag to turn; right- or middle-drag to move.\n"
                                    "Shift-drag to move. Scroll to zoom. Double-click a body to follow it.");

    controls.left = Drag::move;
    controls.right = Drag::nothing;
    controls.middle = Drag::turn;
    controls.shift = Drag::nothing; // Shift changes nothing
    CHECK(controls.drag(0, true) == Drag::move);
    CHECK(controls.drag(1, true) == Drag::nothing);
    CHECK(controls.drag(2, true) == Drag::turn);
    controls.shift = Drag::zoom;
    CHECK(controls.drag(1, true) == Drag::zoom);
    CHECK(controls.description() == "Middle-drag to turn; left-drag to move.\n"
                                    "Shift-drag to zoom. Scroll to zoom. Double-click a body to follow it.");

    controls.invert_zoom = true;
    controls.zoom_step = 50;
    CHECK(controls.zoom_factor(1.0) == 2.0); // away from the user: further, by the same step
    CHECK(controls.zoom_factor(-1.0) == 0.5);
    controls.left = controls.right = controls.middle = Drag::zoom;
    CHECK(controls.description() == "Drag with any button to zoom.\n"
                                    "Shift-drag to zoom. Scroll to zoom (away to come closer). Double-click a body "
                                    "to follow it.");
}
