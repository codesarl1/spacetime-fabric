// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.control:types;

import stf.view;

// What the interface of stf.control is made of: see control.cppm.

export namespace stf::control {

/// The size of a picture [pixels].
struct PictureSize {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

/// What preferences can be chosen from, by the names they are chosen by.
struct PreferenceChoices {
    std::vector<std::string> renderers{};
    std::vector<std::string> gpu_apis{}; ///< for the rendering library in use
    std::vector<std::string> kernels{};
    std::vector<std::string> typefaces{};
};

/// What the commands act on, and what only the program around the session can do for
/// them. A function left empty is something that program cannot do: the commands that need
/// it are then not offered (commands(), and the lists the protocols give).
struct Host {
    view::Session* session = nullptr; ///< never null while commands are run

    /// Where scenarios of the user's own are kept; empty: nowhere.
    std::filesystem::path scenario_directory{};
    /// The size of the picture [pixels]: what is composed when a command describes the
    /// picture without saying how large.
    std::uint32_t width = 1280;
    std::uint32_t height = 720;

    /// Draws the picture as it is now, `width` by `height` pixels, and writes it to a PNG file.
    std::function<std::expected<void, std::string>(const std::filesystem::path& file, std::uint32_t width,
                                                   std::uint32_t height)>
        save_picture{};
    /// Brings a panel of the interface to the front by its name; false if there is none of that name.
    std::function<bool(std::string_view name)> show_panel{};
    /// Closes a panel by its name; false if there is none of that name.
    std::function<bool(std::string_view name)> hide_panel{};
    /// The names of those panels.
    std::function<std::span<const std::string_view>()> panel_names{};
    /// Whether the panel of that name is open (it may be a tab behind another).
    std::function<bool(std::string_view name)> panel_open{};
    /// Ends the program, at the end of the frame.
    std::function<void()> quit{};
    /// Draws the window as it is now, panels and all, and writes it to a PNG file; gives
    /// the size it has [pixels].
    std::function<std::expected<PictureSize, std::string>(const std::filesystem::path& file)> save_window{};

    /// The guide to what the fabric is, and where the program is in it. Null: the program
    /// has none, and the commands about it are not offered.
    view::Guide* guide = nullptr;

    /// How the program runs: the rendering library, the graphics interface, the shaders'
    /// arithmetic, the pacing, the inner loops and the typeface in use.
    std::function<view::Preferences()> preferences{};
    /// What there is to choose from for each of those, in this build and on this machine.
    std::function<PreferenceChoices()> preference_choices{};
    /// Asks for other preferences, as the Preferences panel does: in use from the next frame
    /// on, as far as they can be had. For this run of the program: nothing is remembered.
    std::function<void(const view::Preferences&)> set_preferences{};
};

/// A command as a list of them shows it.
struct CommandInfo {
    std::string_view name;        ///< "scenario_load": letters, digits and underscores
    std::string_view title;       ///< "Load a scenario"
    std::string_view description; ///< what it does and gives back, in a few sentences
    std::string_view arguments;   ///< what it takes: a JSON Schema, as text
    bool changes = false;         ///< it changes something: the system, the view, a file
    bool writes_files = false;    ///< what it changes outlasts the program: it writes a file, or ends the program
    bool needs_display = false;   ///< only a program with a display can do it (see Host)
    bool needs_guide = false;     ///< only a program that has the guide can do it (see Host)
};

/// Why a command was not run, or what came of it.
struct Failure {
    enum class Kind {
        unknown_command, ///< there is none of that name (or this host does not offer it)
        bad_arguments,   ///< the arguments are not what the command takes
        refused,         ///< it could not be done: the message says why
    };
    Kind kind = Kind::refused;
    std::string message;
};

} // namespace stf::control
