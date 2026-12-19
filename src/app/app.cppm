// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The application spacetime_fabric: the command line, the window and the frame loop.
//
// Everything of substance lives in the modules: stf.view holds the running session, stf.ui
// describes the interface, and a renderer behind the stf.gfx interface draws it. This module
// is the program around them, and is no part of the engine.

module;

#include <array>
#include <chrono>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct GLFWwindow; // a window of GLFW's (<GLFW/glfw3.h>)

export module stf.app;

import stf.gfx;
import stf.view;

export namespace stf::app {

// What the command line asks for.
struct Options {
    bool list_gpu = false;
    bool list_scenarios = false;
    bool list_simd = false;
    stf::gfx::RendererOptions renderer; // of which the API (unless automatic) and vsync (unless on) were asked for
    std::optional<int> frame_limit;     // pictures a second at most (0: no limit); none: as the preferences have it
    // how exactly the shaders compute; none: as the preferences have it
    std::optional<stf::gfx::ShaderMath> shader_math;
    std::string renderer_name; // the rendering library to draw with; empty: as the preferences have it
    std::string preferences;   // the file the preferences are kept in; empty: the per-user one
    // where compiled shaders are kept between runs; empty: the per-user cache (none for an automated run)
    std::string shader_cache;
    bool keep_shaders = true;        // compiled shaders are kept between runs at all
    bool clear_shader_cache = false; // delete the compiled shaders kept, then exit
    // a built-in one's key, one of the user's by its file's name, or a file; empty: the default
    std::string scenario;
    std::string scenarios_dir;       // where the user's own scenarios are; empty: the per-user place
    std::optional<double> time_warp; // simulated seconds per real second
    bool paused = false;
    std::string focus;                        // key of the body to follow; empty: the scenario's default
    std::optional<double> body_scale;         // bodies drawn this many times their true size
    std::string fabric;                       // "off", "log", "linear", "shells" or "lattice"; empty: the default
    std::string lattice_color;                // "curvature" or "slowing"; empty: the default
    bool flat_grid = true;                    // the flat grid drawn with the sheet, to compare it with
    bool cut_shells = false;                  // the shells cut open along the sheet's plane
    std::string field;                        // "local" or "whole"; empty: the default
    std::optional<double> zoom;               // the camera this many times closer than its starting distance
    std::optional<double> pitch;              // the camera this many degrees above the plane
    std::string look_from;                    // "oblique", "above", "side" or "isometric"; empty: the default
    bool orthographic = false;                // a parallel projection instead of perspective
    std::optional<std::array<double, 2>> pan; // look this far right of and above the body followed, in picture heights
    std::string simd;                         // name of the kernel set to use; empty: as the preferences have it
    std::vector<std::string> panels;          // panels to bring to the front
    std::vector<std::string> cut; // keys of the bodies to cut the sheet through, and of one to compare without
    std::vector<std::string>
        trail_color; // the quantity trails are coloured by, the body it is measured from, whose trail
    struct WhatIf {
        std::string body;   // key of the body to change
        std::string around; // key of the body its speed and distance are counted from
        double speed = 1.0; // multiples of what they are
        double distance = 1.0;
        double mass = 1.0;
    };
    std::vector<WhatIf> what_ifs; // changes to make to the scenario before it starts, in this order
    std::optional<int> guide;     // start the guide to the sheet at this step, counted from 1
    std::string font;             // the typeface of the interface; empty: as the preferences have it
    bool list_fonts = false;
    std::optional<int> renew_renderer;  // replace the renderer after this many frames (for automated runs)
    std::optional<int> switch_renderer; // go over to the build's next rendering library after this many frames
    std::optional<int> frames;          // exit after this many frames of 1/60 s (for automated runs)
    std::optional<double> run_for;      // exit after this many seconds of real time
    std::string screenshot;             // write the last frame to this PNG file, then exit
    bool serve = false;                 // another program drives this one through the standard input and output
};

// The text --help shows.
[[nodiscard]] std::string_view usage();

// The options of a command line, or what is wrong with it.
[[nodiscard]] std::expected<Options, std::string> parse_arguments(int argc, char** argv);

// The lists the program prints and exits after (each returns the status to exit with).
int list_gpus(const Options& options);
int list_scenarios(const Options& options);
int list_simd();
int list_fonts();
int clear_shader_cache(const Options& options);

// What the preferences of a run are made of.
struct RunPreferences {
    stf::view::Preferences in_use;   // what the run starts with, and then what it is using
    stf::view::Preferences defaults; // what this build uses when nothing was ever chosen
    std::filesystem::path file;      // where they are remembered; empty: nowhere
    bool from_file = false;          // the file changed something about how the picture is drawn
};

// The preferences a run starts with: this build's own choices, changed by what the user's
// file holds, changed by what the command line asks for. An automated run (--frames,
// --run-for) neither reads nor leaves preferences unless it is told where; the kernel set in
// use when this is called counts as the build's.
[[nodiscard]] RunPreferences start_preferences(const Options& options);

// The session the options ask for, or what is wrong with them.
[[nodiscard]] std::expected<stf::view::Session, std::string> make_session(const Options& options);

// Opens the window and runs the program until it is closed or the options say to stop; the
// status to exit with.
int run(const Options& options, stf::view::Session& session, RunPreferences preferences);

} // namespace stf::app

// What the parts of the application share among themselves.
namespace stf::app {

// Where the user's own scenarios are kept and looked for: the directory asked for, or
// "scenarios" in the per-user place. Empty if there is neither.
[[nodiscard]] std::filesystem::path scenario_directory(const Options& options);

// Where the arrangement of the panels is kept between runs: the platform's place for per-user
// settings. Empty if there is none or it cannot be created; the arrangement is then not kept.
[[nodiscard]] std::string layout_file();

// Where the shaders a renderer compiles are kept between runs: the directory asked for, or
// "shaders" in the per-user cache. Empty if none is to be kept: when asked not to, and in an
// automated run (--frames, --run-for) unless it is told where.
[[nodiscard]] std::filesystem::path shader_cache_directory(const Options& options);

// Returns at `deadline`, or as soon after it as the system's clock allows: within about a
// millisecond, where a plain sleep may take until the next tick of a coarse clock (15.6 ms on
// Windows).
void wait_until(std::chrono::steady_clock::time_point deadline);

// Half the time between two pictures on the fastest display connected (GLFW must be
// initialised): a frame that waited for a display took longer. 4 ms, 250 pictures a second,
// if no display says: GLFW leaves out displays that are asleep, and nobody sees them.
[[nodiscard]] std::chrono::steady_clock::duration shortest_wait_for_a_display();

// Writes a picture to a PNG file.
[[nodiscard]] std::expected<void, std::string> write_png(const stf::gfx::Image& image, const std::string& path);

// Names the windows to come after the program, for the desktops of Linux: they find its
// installed icon and its entry in their menus (spacetime-fabric.desktop) by that name.
void name_windows_for_the_desktop();

// Shows the program's icon where the system takes it from the running program: in the Dock
// on macOS, and on the window on Linux with X11. On Windows the window has the icon built into
// the program; on Linux with Wayland the desktop has the installed one.
void show_icon(GLFWwindow* window);

} // namespace stf::app
