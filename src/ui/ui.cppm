// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.ui - the user interface: dockable Dear ImGui panels around the 3D viewport.
//
// Immediate mode: every frame the whole interface is described again from the state of the
// session. The panels keep no copy of anything they show.
module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module stf.ui;

export import :plots; // (its names are not exported: the workspace keeps how its graphs are looked at)

import stf.gfx;
import stf.scenario;
import stf.view;

export namespace stf::ui {

/// Facts about the running program that the interface displays.
struct FrameInfo {
    double frame_seconds = 0.0;   ///< real time the previous frame took [s]
    double physics_seconds = 0.0; ///< of which the physics took this much [s]
    /// The graphics adapters the renderer's library can draw with, for choosing another; may
    /// be empty.
    std::span<const gfx::AdapterInfo> adapters;
    /// The names of the rendering libraries this build contains, for choosing another; may be
    /// empty.
    std::span<const std::string_view> renderers;
    /// The preferences in use, which the Preferences panel shows and offers to change. The
    /// names in them may be left empty: the panel shows what it finds in use.
    view::Preferences preferences{};
    /// What the preferences are when nothing was ever chosen, for going back to.
    view::Preferences default_preferences{};
    /// The file the preferences are remembered in, for the panel to say; empty: this run
    /// remembers none.
    std::string_view preferences_file{};
    /// The folder compiled shaders are kept in between runs, for the Preferences panel to say
    /// what it holds and to offer to empty; empty: this run keeps none.
    std::filesystem::path shader_cache{};
};

/// The application's window contents: a menu bar and a dock space holding the viewport and
/// the panels. Panels can be dragged, docked, stacked as tabs and floated; Dear ImGui stores
/// the arrangement between runs.
///
/// Create it after the Dear ImGui context and destroy it before: it brings the context of the
/// plotting library with it.
class Workspace {
public:
    Workspace();
    ~Workspace();
    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;

    /// Describes the interface for one frame; call between ImGui::NewFrame() and
    /// ImGui::Render(). The viewport panel composes the picture of `session`, has `renderer`
    /// draw it and places it; the other panels show and change the session.
    void draw(view::Session& session, gfx::Renderer& renderer, const FrameInfo& info);

    /// True once the user has chosen to quit from the menu.
    [[nodiscard]] bool wants_to_quit() const noexcept { return quit_; }

    /// The preferences the user has just asked for instead of those in use (in the
    /// Preferences panel, or the Typeface menu), once. The workspace changes nothing itself:
    /// the application answers by using another kernel set or typeface, and by replacing the
    /// renderer where the rendering library, the graphics API, the shaders' arithmetic or the
    /// pacing changed. Nothing of the scene is kept on the GPU, so the next frame is simply
    /// drawn by the new one.
    [[nodiscard]] std::optional<view::Preferences> take_preferences() noexcept {
        return std::exchange(requested_preferences_, std::nullopt);
    }

    /// Puts the panels back in their default arrangement at the next frame.
    void reset_layout() noexcept { rebuild_layout_ = true; }

    /// Starts the guide to what the sheet is at a step (0 is the first), or goes to that step
    /// if it is running; and brings its panel to the front, with the Cross-section panel in
    /// the step that is about the cut.
    void start_guide(view::Session& session, std::size_t step = 0);
    /// The guide: whether it is running, and at which step.
    [[nodiscard]] const view::Guide& guide() const noexcept { return guide_; }
    /// The same, for what drives the guide from outside its panel (a command of another
    /// program); show_guide() then brings the panel to the front.
    [[nodiscard]] view::Guide& guide() noexcept { return guide_; }
    /// Brings the guide's panel to the front, with the Cross-section panel in the step that
    /// is about the cut.
    void show_guide();

    /// The size of the picture in the viewport panel as last drawn [pixels]; 0 by 0 before
    /// the first.
    [[nodiscard]] std::array<std::uint32_t, 2> viewport_size() const noexcept { return viewport_size_; }

    /// The change being put together in the What if panel: which body, relative to which, and
    /// by how much. Made, and set back to no change, when the panel's Apply is pressed.
    [[nodiscard]] const view::BodyChange& what_if() const noexcept { return what_if_; }
    /// The body being put together under "Add a body" in the What if panel: which kind,
    /// around which body, and where.
    [[nodiscard]] const view::NewBody& new_body() const noexcept { return new_body_; }

    /// Where scenarios of the user's own are kept and looked for: the What if panel keeps
    /// them there, and the lists of scenarios show what is there. Nowhere to begin with, and
    /// then nothing can be kept.
    void set_scenario_directory(std::filesystem::path directory);

    /// The names of the panels, as on their tabs: "Simulation", "Diagnostics", "What if", ...
    [[nodiscard]] static std::span<const std::string_view> panel_names() noexcept;
    /// Whether two names of a panel are the same: letter case does not matter, and a hyphen
    /// stands for a space ("what-if").
    [[nodiscard]] static bool same_panel_name(std::string_view a, std::string_view b) noexcept;
    /// Opens the panel with that name (as same_panel_name() compares) and brings its tab to
    /// the front. False if there is no such panel.
    bool show_panel(std::string_view name);
    /// Closes the panel with that name, as its close button does. False if there is no such
    /// panel.
    bool hide_panel(std::string_view name);
    /// Whether the panel with that name is open (it may be a tab behind another); nothing
    /// if there is no such panel.
    [[nodiscard]] std::optional<bool> panel_open(std::string_view name) const;

    /// One axis of the Graph panel, or one series on it: time, or a quantity of a body measured
    /// from another (or the barycentre).
    struct GraphAxis {
        bool time = true;
        view::TrailColor quantity = view::TrailColor::distance;
        int body = 0;
        int from = view::barycenter;
    };

    /// What the Graph panel plots: across, and up (one series each).
    [[nodiscard]] const GraphAxis& graph_across() const noexcept { return graph_x_; }
    [[nodiscard]] std::span<const GraphAxis> graph_series() const noexcept { return graph_y_; }

private:
    // The flag that says whether the panel with that name is open; null if there is none.
    [[nodiscard]] static bool Workspace::* panel_flag(std::string_view name, const char** title = nullptr);
    void note_frame(const view::Session& session, const FrameInfo& info);
    void draw_menu_bar(view::Session& session, gfx::Renderer& renderer, const FrameInfo& info);
    void draw_viewport(view::Session& session, gfx::Renderer& renderer);
    void draw_simulation_panel(view::Session& session);
    void draw_view_panel(view::Session& session);
    void draw_fabric_panel(view::Session& session);
    void draw_bodies_panel(view::Session& session);
    void draw_diagnostics_panel(view::Session& session);
    void draw_performance_panel(view::Session& session, gfx::Renderer& renderer, const FrameInfo& info);
    void draw_physics_panel(view::Session& session);
    void draw_section_panel(view::Session& session);
    void draw_guide_panel(view::Session& session);
    void draw_what_if_panel(view::Session& session);
    void draw_graph_panel(view::Session& session);
    void draw_preferences_panel(gfx::Renderer& renderer, const FrameInfo& info);
    void draw_about_window();
    // The preferences in use: those of `info`, with the names it leaves empty, or that are
    // not what is running, taken from what is.
    [[nodiscard]] static view::Preferences preferences_in_use(const gfx::Renderer& renderer, const FrameInfo& info);
    // The part of it that changes one body of the system `now`. True when Apply was pressed
    // with something to apply.
    bool draw_body_change(view::Session& session, const Scenario& now);
    // The user's own scenarios, in a menu or a list, after the built-in ones. True if one
    // was chosen and loaded.
    bool draw_kept_scenarios(view::Session& session, bool in_menu);

    bool quit_ = false;
    bool rebuild_layout_ = false;
    std::array<std::uint32_t, 2> viewport_size_{}; // of the picture as last drawn [pixels]
    int section_coming_ = 0;            // frames left for the Cross-section panel, asked to the front, to get there
    std::vector<const char*> to_front_; // panels whose tabs are to be brought to the front
    bool show_simulation_ = true;
    bool show_view_ = true;
    bool show_fabric_ = true;
    bool show_bodies_ = true;
    bool show_diagnostics_ = true;
    bool show_performance_ = true;
    bool show_physics_ = true;
    bool show_section_ = true;
    bool show_guide_ = true;
    bool show_what_if_ = true;
    bool show_preferences_ = true;
    bool show_graph_ = true;
    bool show_about_ = false;
    bool owns_plot_context_ = false;
    view::MouseControls mouse_{}; // how the mouse works the camera, as this frame's preferences say
    // What the folder of compiled shaders holds, counted now and then rather than at every frame.
    gfx::KeptShaders kept_shaders_{};
    double kept_shaders_counted_at_ = -1.0e9; // ImGui's clock

    std::optional<view::Preferences> requested_preferences_;
    view::Guide guide_;
    view::BodyChange what_if_; // the change being put together in the What if panel
    std::string what_if_for_;  // the scenario (by its key) it is a change to

    // Scenarios of the user's own.
    std::filesystem::path scenario_directory_; // where they are kept; empty: nowhere
    std::vector<view::KeptScenario> kept_;     // what is there, as last read
    bool kept_listed_ = false;                 // kept_ has been read since a list of them was last opened
    bool kept_shown_ = false;                  // a list of them was drawn this frame
    view::NewBody new_body_;                   // the body being put together in "Add a body"
    std::string new_body_for_;                 // the scenario (by its key) and the number of bodies
    std::size_t new_body_count_ = 0;           //   it was last suggested a place in
    std::array<char, 48> new_body_name_{};     // as typed
    float new_body_bearing_ = 0.0F;            // as the slider has it [rad]
    int remove_body_ = -1;                     // the body "Remove a body" is about to take out
    std::array<char, 64> keep_name_{};         // the name to keep the scenario under, as typed
    std::string keep_suggested_;               // the name last filled in for the user
    std::string keep_message_;                 // what came of keeping it, and for which name
    std::string keep_message_for_;
    bool keep_failed_ = false;
    std::string keep_taken_; // the name that is taken, while replacing is offered
    bool open_keep_ = false; // open "Keep this scenario" at the next frame

    // Smoothed so that the numbers can be read.
    double smoothed_frame_seconds_ = 0.0;
    double smoothed_step_seconds_ = 0.0; // real time one physics step takes
    double smoothed_steps_per_second_ = 0.0;

    // The last few seconds of frame times [ms], oldest first once full.
    std::vector<float> frame_times_;
    std::size_t next_frame_time_ = 0;

    // How each graph is looked at: following its data, or held where it was zoomed or moved.
    PlotView conservation_view_, barycentre_view_, orbit_view_, frames_view_, profile_view_, graph_view_;
    PlotView momentum_view_, angular_momentum_view_;
    std::array<std::vector<double>, 8> plotted_; // series in the units their plots are marked in
    // What the diagnostics plot, worked out again every frame; kept to reuse the memory.
    view::ConservationSeries conservation_;
    // The Graph panel: what it plots against what, for which system, and the numbers.
    GraphAxis graph_x_;
    std::vector<GraphAxis> graph_y_;
    std::string graph_for_;
    std::size_t graph_bodies_ = 0;
    bool graph_logarithmic_ = false;
    std::vector<double> graph_xs_;
    std::vector<std::vector<double>> graph_ys_;
    std::vector<std::string> graph_labels_;
    view::OrbitSeries orbit_;
    std::vector<double> plot_scratch_;

    struct LabelBox {
        float x0, y0, x1, y1;
    };
    std::vector<LabelBox> label_boxes_; // where this frame's body labels went
};

/// Applies the application's look to the current Dear ImGui context, for a display whose
/// pixels are `scale` times denser than standard: its colours and sizes, and the typefaces
/// of this build, of which the interface is set in `font` (see font_names; the first of them
/// if `font` names none).
void apply_style(float scale, std::string_view font = {});

/// The typefaces this build can set the interface in, by the names `--font` and STF_FONTS
/// know them by: those compiled in, in the order of STF_FONTS, then "classic", which is
/// Dear ImGui's own and always there.
[[nodiscard]] std::span<const std::string_view> font_names() noexcept;
/// What a typeface is called: "IBM Plex Sans" for "plex". Empty if this build has none of that name.
[[nodiscard]] std::string_view font_title(std::string_view name) noexcept;
/// Sets the interface in that typeface from the next frame on; the layout stays as it is.
/// False, and nothing changes, if this build has none of that name. After apply_style.
bool set_font(std::string_view name);
/// The name of the typeface the interface is set in.
[[nodiscard]] std::string_view current_font() noexcept;

} // namespace stf::ui
