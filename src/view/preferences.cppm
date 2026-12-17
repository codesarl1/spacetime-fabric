// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

export module stf.view:preferences;

import stf.gfx;

export namespace stf::view {

/// The platform's place for what this user of the program keeps between runs (preferences,
/// the arrangement of the panels, scenarios of their own under "scenarios"): under
/// %APPDATA% on Windows, ~/Library/Application Support on macOS, and $XDG_CONFIG_HOME or
/// ~/.config elsewhere. Empty if there is none.
[[nodiscard]] std::filesystem::path user_directory();

/// What the program remembers between runs about how it runs: which of the alternatives it
/// is built with it uses. All of them can be changed while it runs (the Preferences panel);
/// which alternatives exist at all is decided when it is built (the STF_... switches).
///
/// Libraries, kernel sets and typefaces are known by their names, which this module does not
/// interpret: whoever applies preferences knows what the build contains.
struct Preferences {
    std::string renderer{}; ///< the rendering library that draws ("dawn", "bgfx")
    /// the graphics interface it draws through; automatic: the best the system offers
    gfx::GpuApi gpu_api = gfx::GpuApi::automatic;
    gfx::ShaderMath shader_math = gfx::ShaderMath::exact; ///< which shaders compute exactly as written
    bool vsync = true;                                    ///< pictures are presented in step with the display
    /// the implementation of the inner loops ("scalar", "highway", ...)
    std::string kernels{};
    std::string typeface{}; ///< the typeface of the interface ("plex", ...)

    [[nodiscard]] bool operator==(const Preferences&) const = default;
};

/// The renderer's options under these preferences; what they do not cover is taken from
/// `others`.
[[nodiscard]] gfx::RendererOptions renderer_options(const Preferences& preferences, gfx::RendererOptions others = {});

/// The preferences as text: a line `key = value` for each that differs from `defaults`, so
/// that what was never chosen follows the program when its defaults change. The keys are
/// renderer, gpu-api, shader-arithmetic, vsync, kernels and typeface.
[[nodiscard]] std::string preferences_text(const Preferences& preferences, const Preferences& defaults);

/// Preferences as they were read, and what was left out on the way.
struct PreferencesRead {
    Preferences preferences;
    std::vector<std::string> ignored; ///< a sentence for each line that could not be used
};

/// Reads preferences from text like preferences_text() writes: `defaults`, changed by every
/// line that can be understood. Empty lines and lines starting with '#' say nothing. A line
/// that cannot be understood (an unknown key, a value that is not one) changes nothing and
/// is reported: preferences are never a reason not to start.
[[nodiscard]] PreferencesRead parse_preferences(std::string_view text, const Preferences& defaults);

/// The preferences kept in `file`; `defaults` if there is no such file. A file that is there
/// and cannot be read is reported like a line that cannot be understood.
[[nodiscard]] PreferencesRead read_preferences(const std::filesystem::path& file, const Preferences& defaults);

/// Keeps the preferences in `file`, whose directory is made if it is not there.
[[nodiscard]] std::expected<void, std::string>
write_preferences(const Preferences& preferences, const Preferences& defaults, const std::filesystem::path& file);

} // namespace stf::view
