// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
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

/// The platform's place for what this user's runs of the program keep to be quicker and can
/// make again if it is gone (compiled shaders): under %LOCALAPPDATA% on Windows (this
/// machine's, not carried to another), ~/Library/Caches on macOS, and $XDG_CACHE_HOME or
/// ~/.cache elsewhere. Empty if there is none.
[[nodiscard]] std::filesystem::path cache_directory();

/// What dragging the mouse over the picture does to the camera.
enum class Drag : std::uint8_t {
    turn,    ///< turns the view about what it looks at
    move,    ///< moves the view: what is under the mouse goes with it
    zoom,    ///< brings the camera closer (dragged up) or takes it away (down), as the wheel does
    nothing, ///< nothing; for Shift: Shift changes nothing
};

/// Every kind of drag, in the order they are offered.
inline constexpr std::array<Drag, 4> all_drags{Drag::turn, Drag::move, Drag::zoom, Drag::nothing};

/// The drag's name in the preferences file: "turn", "move", "zoom" or "nothing".
[[nodiscard]] std::string_view to_string(Drag drag) noexcept;
/// The drag of that name, if there is one.
[[nodiscard]] std::optional<Drag> parse_drag(std::string_view name) noexcept;

/// The least and the most a notch of the wheel may zoom by [percent of the viewing distance].
inline constexpr int least_zoom_step = 1;
inline constexpr int most_zoom_step = 50;

/// How the mouse works the camera over the picture.
struct MouseControls {
    Drag left = Drag::turn;   ///< dragging with the left button
    Drag right = Drag::move;  ///< with the right button
    Drag middle = Drag::move; ///< with the middle button (the wheel pressed)
    Drag shift = Drag::move;  ///< with any button and Shift held; nothing: as without Shift
    /// the wheel turned away from the user, or a drag up, takes the camera away, not closer
    bool invert_zoom = false;
    /// how much closer a notch of the wheel brings the camera [percent of the viewing distance]
    int zoom_step = 15;

    /// What a drag begun with `button` (0 left, 1 right, 2 middle) does, with Shift held or not.
    [[nodiscard]] Drag drag(int button, bool shift) const noexcept;
    /// What the viewing distance is multiplied by for `notches` of the wheel turned away from
    /// the user (negative: towards): less than 1 is closer.
    [[nodiscard]] double zoom_factor(double notches) const noexcept;
    /// What they do, in two lines for the View panel: "Left-drag to turn; right- or
    /// middle-drag to move.\nShift-drag to move. Scroll to zoom. ..."
    [[nodiscard]] std::string description() const;

    [[nodiscard]] bool operator==(const MouseControls&) const = default;
};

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
    /// pictures drawn a second at most, with or without vsync; 0: no limit but the display's
    /// (or, without vsync, none at all)
    int frame_limit = 0;
    /// the implementation of the inner loops ("scalar", "highway", ...)
    std::string kernels{};
    std::string typeface{};   ///< the typeface of the interface ("plex", ...)
    MouseControls controls{}; ///< how the mouse works the camera over the picture

    [[nodiscard]] bool operator==(const Preferences&) const = default;
};

/// The renderer's options under these preferences; what they do not cover is taken from
/// `others`.
[[nodiscard]] gfx::RendererOptions renderer_options(const Preferences& preferences, gfx::RendererOptions others = {});

/// The preferences as text: a line `key = value` for each that differs from `defaults`, so
/// that what was never chosen follows the program when its defaults change. The keys are
/// renderer, gpu-api, shader-arithmetic, vsync, frame-limit (a number, or off), kernels,
/// typeface, and for the mouse drag-left, drag-right, drag-middle, drag-shift (turn, move,
/// zoom or nothing), invert-zoom (on or off) and zoom-step (a percentage).
[[nodiscard]] std::string preferences_text(const Preferences& preferences, const Preferences& defaults);

/// Preferences as they were read, and what was left out on the way.
struct PreferencesRead {
    Preferences preferences;
    std::vector<std::string> ignored; ///< a sentence for each line that could not be used
};

/// The most pictures a second a limit may be set to; a limit is a whole number from 1 to this.
inline constexpr int most_frames_a_second = 1000;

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
