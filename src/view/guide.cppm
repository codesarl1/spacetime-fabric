// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

export module stf.view:guide;

import stf.core;
import stf.gfx;
import :session;
import :settings;

// A guide to what the sheet is, in steps. The picture of masses denting a sheet is easy to
// take for the thing itself: a surface that bodies rest on, in a space that has an up and a
// down. The steps take it apart: the bodies in bare space; the clock slowing as a number at
// every place of that space; one slice of it; the number drawn as depth, which is the sheet;
// what the depth means for an orbit; and another slice, in which the small body is straight
// above the large one. Each step is a text and a view of the running simulation.

export namespace stf::view {

/// One step of the guide.
struct GuideStep {
    std::string_view title;
    /// Paragraphs separated by blank lines. Words in braces stand for facts of the scene and
    /// are filled in by fill(): {big}, {Big}, {small}, {Small} (the two bodies, with "the"
    /// where English wants it), {distance}, {speed}, {escape}, {energy}, {share}, {lost}.
    std::string_view text;
};

/// The steps, in order.
[[nodiscard]] std::span<const GuideStep> guide_steps() noexcept;

/// What the guide says before it starts.
[[nodiscard]] std::string_view guide_introduction() noexcept;

/// The two bodies the guide is told with and the numbers it quotes about them.
struct GuideFacts {
    int big = -1;   ///< the body the other goes round; -1 if the scenario has no two bodies to tell it with
    int small = -1; ///< the one that goes round it
    std::string_view big_name;
    std::string_view small_name;
    double distance = 0.0; ///< between them [m]
    double speed = 0.0;    ///< of the small one relative to the large one [m/s]
    /// The speed at which the small one would leave for good from where it is [m/s]:
    /// sqrt(2 G (M + m) / r), the escape speed of two bodies' motion about each other.
    double escape_speed = 0.0;
    /// What it takes to part the two for good, from rest, for each kilogram of their motion
    /// about each other [J/kg]: G (M + m) / r, the depth of the two wells together where the
    /// small one is, times c^2. Half the square of the escape speed.
    double energy_to_leave = 0.0;
    /// The part of it the small one has in its motion: (v^2 / 2) / energy_to_leave, which is
    /// also (speed / escape speed) squared. Below 1 the two stay together.
    double energy_share = 0.0;
    /// how slow clocks run where the small one is, because of the large one: GM / (c^2 r)
    double slowing = 0.0;
};

/// The facts for the session as it is now: about the orbit its diagnostics follow, or else
/// about the heaviest body and the one nearest to it.
[[nodiscard]] GuideFacts guide_facts(const Session& session);

/// A text of the guide with the facts filled in.
[[nodiscard]] std::string fill(std::string_view text, const GuideFacts& facts);

/// A speed in the unit that suits it: "29.8 km/s", "410 m/s".
[[nodiscard]] std::string describe_speed(double metres_per_second);
/// An energy in the unit that suits it: "1.05 MJ", "62.6 kJ".
[[nodiscard]] std::string describe_energy(double joules);
/// The time a clock loses in a day when it runs slow by the given fraction, to two digits:
/// "990 ns", "60 \u00b5s", "2.2 ms".
[[nodiscard]] std::string describe_time_lost_daily(double slowing);

/// Walks a session through the guide: sets the view to the scene of each step, and puts the
/// user's own view back at the end.
class Guide {
public:
    [[nodiscard]] bool running() const noexcept { return saved_.has_value(); }
    /// The step being shown, counted from 0; meaningless unless running.
    [[nodiscard]] std::size_t step() const noexcept { return step_; }
    /// Running, and another scenario has been loaded since the scene was last set: the scene
    /// on show is not the step's. go() sets it again, for the new scenario.
    [[nodiscard]] bool stale(const Session& session) const;

    /// Starts at the given step (0 is the first), remembering the view as it is. If already
    /// running, only goes to the step.
    void start(Session& session, std::size_t step = 0);
    /// Goes to a step (the last if there are not that many): sets the view to its scene.
    /// The time, the time warp and the law of gravity are left alone. If another scenario
    /// has been loaded since the guide started, its view as it is now becomes the one to put
    /// back.
    void go(Session& session, std::size_t step);
    /// Ends the guide and puts the view back as it was at start(), unless another scenario
    /// has been loaded since: then that scenario's view stays.
    void leave(Session& session);

private:
    struct Saved {
        std::string scenario;
        ViewSettings settings;
        gfx::OrbitCamera camera;
    };
    std::optional<Saved> saved_;
    std::size_t step_ = 0;
};

} // namespace stf::view
