// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;

namespace stf::view {

namespace {

using namespace std::string_view_literals;

constexpr std::string_view introduction =
    "The sheet with wells in it is the best-known picture of gravity, and the easiest to "
    "misread: it looks like a surface that bodies rest on, in a space with an up and a down.\n\n"
    "These six steps take the picture apart and put it together again. Each changes the view "
    "to show one thing; the simulation goes on running underneath, and the numbers quoted are "
    "its own. Your view is put back when you leave."sv;

constexpr std::array<GuideStep, 6> steps = {{
    {"Space, and nothing else",
     "Here are {big} and {small} where they are, {distance} apart, with nothing drawn but the two of "
     "them and the path {small} has taken.\n\n"
     "There is no sheet in space. There is no up or down either, and nothing for a body to rest on or "
     "sink into. Whatever the sheet turns out to be, it is not something {big} sits on.\n\n"
     "Drag to turn the view. It looks much the same from every side."},

    {"A number at every place",
     "What a mass does to the space around it is, first of all, this: clocks near it run slow. Not by "
     "much. Where {small} is, a clock loses {lost} a day compared with one far away, because of {big}. "
     "But how much depends on where the clock is, so there is a number, the clock slowing, at every "
     "point of space: in all three dimensions of it.\n\n"
     "Each surface drawn here joins the places where that number is the same: least on the outermost, "
     "most on the innermost, and the Fabric panel says how much on each (as the fraction of each "
     "second that a clock there loses). Around {big} the number is "
     "the same in every direction and falls off with distance, so these are spheres around the body, "
     "one inside the other like the layers of an onion, and there are as many more between them as "
     "one cares to draw. {Small} has its own as well, as much smaller as it is lighter. Nothing here "
     "is exaggerated or bent: "
     "the shells are in space, where the bodies are. Drag to look at them from any side.\n\n"
     "The bright ring on each shell is where it crosses one flat plane, the one through {big} and "
     "{small}. Keep it in mind for the next step.\n\n"
     "That field of numbers is real: clocks have been measured to run at different rates at different "
     "heights, and the GPS satellites must be corrected for it. Everything in the following steps is a "
     "way of drawing it."},

    {"One slice of it",
     "Numbers filling three dimensions cannot be drawn as a surface, so the usual picture gives one "
     "dimension up. It takes a single flat slice through space (here the plane through {big} and "
     "{small}) and keeps only the numbers on that slice. A weather map does the same with the air: it "
     "shows the pressure at one level, though there is air above and below it.\n\n"
     "This is that slice, seen from straight above: a map, coloured by the number, from dark blue "
     "far away to purple where clocks run slowest. The bright rings of the last step lay in this "
     "plane: they are the lines along which the map has one colour. Nothing is bent yet. The grid is square, and "
     "lengths on it are true: the scale at the bottom left gives the size of the small and the large "
     "squares."},

    {"Draw the number as depth",
     "Now the same numbers are drawn a second way: every point of the map is pushed down by its "
     "number. A place where clocks run slower is drawn lower. That is the whole construction of the "
     "famous sheet, as this program draws it. (Physicists also draw a picture that looks much the "
     "same but shows something else: the curving of space itself, called an embedding diagram.)\n\n"
     "The amber grid is the map of the last step, left where it was; the sheet hangs below it. The "
     "gap between the two grows with the clock slowing at each place. It is enormously exaggerated, "
     "since in true proportion nothing could be seen, and squeezed so that the deep middle of a well "
     "and its shallow edge both fit: the legend at the top of the picture gives the scale. Press Side at the "
     "bottom right to see the gap in profile.\n\n"
     "So down, in this picture, is not a direction in space. It is the axis of a graph, like the "
     "height of a column in a chart. {Big} did not fall onto a sheet and dent it. The well is the "
     "graph of what {big} does to clocks around it, along this one slice."},

    {"Why {small} neither leaves nor falls in",
     "If you took the well for a barrier that needs energy to climb out of, that part of the picture "
     "is right. The depth of a well at a place, times the speed of light squared, is the energy it "
     "takes to carry a kilogram from that place out of the well altogether. {Small} pulls on {big} "
     "too, so for the two to part it is both wells together that count: {energy} for every kilogram. "
     "To have that much, {small} would have to move at {escape}, the escape speed there. It moves at "
     "{speed}, which gives it {share} percent of that energy. So it stays.\n\n"
     "What is wrong is the ball rolling down the slope. A ball on a real rubber sheet rolls inwards "
     "because the ground under the table pulls it down. Here nothing pulls anything down the "
     "picture. The slope of the sheet stands for the pull itself: the steeper it is, the stronger "
     "the pull (roughly, since the scale is squeezed), and it points downhill. And {small} does not fall in for the "
     "reason a stone "
     "whirled on a string does not: it is moving sideways, and the pull only bends its path. At "
     "{speed}, {distance} out, the bend is the curve of its orbit.\n\n"
     "The Cross-section panel shows this slice in profile, along the white line in the picture, "
     "and what each body adds to it."},

    {"The other slices",
     "The slice was our choice, and space has no end of others. So yes: there is one in which "
     "{small} is straight above {big}. This is it. The sheet now stands square to the line between "
     "the two, through the middle of {big}, and is drawn as a true slice: what is off it is left "
     "where it is, joined by a thin line to the place of the sheet it is over.\n\n"
     "The well of {big} has the same shape as before. It has to: the clock slowing depends only on the distance "
     "from {big}, so every flat slice through its middle shows the same well. And {small} is not "
     "on this sheet at all. It is where it always was, {distance} from {big}, which in this picture "
     "is straight above the well. Nothing rests on anything. Whether a body is beside a well or "
     "above it is a matter of which slice we chose to draw, and changes nothing about where the "
     "two are or how they move.\n\n"
     "That is the answer to the puzzle. The sheet is one slice, out of endlessly many, through the "
     "numbers of step 2, with the number drawn as depth. The well belongs to the drawing. The "
     "numbers, and the orbit they cause, belong to space."},
}};

// How many of the camera's distances the two bodies are apart in the guide's scenes: both are
// well inside the picture, from any side. In the last the small one is high above the sheet,
// and the camera stands farther back and lower to have it in the picture with the well.
constexpr double apart_in_view = 1.0 / 3.2;
constexpr double apart_in_last_view = 1.0 / 5.0;
constexpr double last_pitch = 0.35; // 20 degrees

bool is_body(int index, std::size_t count) {
    return index >= 0 && static_cast<std::size_t>(index) < count;
}

// The name of a body as it reads in a sentence: "the Moon", "Mercury".
std::string in_a_sentence(std::string_view name, bool at_the_start) {
    for (const std::string_view with_article : {"Sun"sv, "Earth"sv, "Moon"sv}) {
        if (name == with_article) {
            return std::string(at_the_start ? "The " : "the ") + std::string(name);
        }
    }
    return std::string(name);
}

// A number with three significant digits, without the exponent std::format would give it.
std::string three_digits(double value) {
    // Rounded first, so that 99.97 is written "100", not "100.0".
    if (value != 0.0 && std::isfinite(value)) {
        const double unit = std::pow(10.0, std::floor(std::log10(std::abs(value))) - 2.0);
        value = std::round(value / unit) * unit;
    }
    const double size = std::abs(value);
    return std::format("{:.{}f}", value, size >= 100.0 ? 0 : size >= 10.0 ? 1 : 2);
}

} // namespace

std::span<const GuideStep> guide_steps() noexcept {
    return steps;
}

std::string_view guide_introduction() noexcept {
    return introduction;
}

std::string describe_speed(double metres_per_second) {
    return std::abs(metres_per_second) < 999.5 ? three_digits(metres_per_second) + " m/s"
                                               : three_digits(metres_per_second / 1.0e3) + " km/s";
}

std::string describe_energy(double joules) {
    // Joules with the prefix that keeps the number below a thousand: J, kJ, MJ, ... YJ.
    constexpr std::array<std::string_view, 9> prefixes = {"", "k", "M", "G", "T", "P", "E", "Z", "Y"};
    double value = joules;
    std::size_t prefix = 0;
    while (std::abs(value) >= 999.5 && prefix + 1 < prefixes.size()) {
        value /= 1.0e3;
        ++prefix;
    }
    return std::format("{} {}J", three_digits(value), prefixes[prefix]);
}

std::string describe_time_lost_daily(double slowing) {
    const double seconds = slowing * constants::day;
    const double size = std::abs(seconds);
    // Two significant digits: "0.3", "2.2", "60", "990".
    const auto two_digits = [](double value) {
        if (std::abs(value) >= 99.5) {
            return std::format("{:.0f}", 10.0 * std::round(value / 10.0));
        }
        return std::format("{:.{}f}", value, std::abs(value) >= 9.95 ? 0 : 1);
    };
    // In the largest unit of which there is one or more, counting a value that two digits
    // round up to one (999 ns is "1.0 \u00b5s"): up to hours, as a day holds 24 of them.
    struct Step {
        double size;
        std::string_view name;
    };
    constexpr std::array<Step, 6> units = {
        {{1.0e-9, "ns"}, {1.0e-6, "\u00b5s"}, {1.0e-3, "ms"}, {1.0, "s"}, {60.0, "min"}, {3600.0, "h"}}};
    const Step* chosen = &units.front();
    for (const Step& step : units) {
        if (size >= 0.995 * step.size) {
            chosen = &step;
        }
    }
    return std::format("{} {}", two_digits(seconds / chosen->size), chosen->name);
}

GuideFacts guide_facts(const Session& session) {
    const Simulation& simulation = session.simulation();
    const std::span<const BodyInfo> bodies = simulation.bodies();
    const std::span<const double> gm = simulation.scenario().gm;
    const State& shown = session.shown();
    const std::size_t count = std::min({bodies.size(), gm.size(), shown.size()});
    GuideFacts facts;
    if (count < 2) {
        return facts;
    }

    // The orbit the diagnostics follow; failing that, the heaviest body and its nearest neighbour.
    int big = session.settings().orbit_around;
    int small = session.settings().orbit_body;
    if (!is_body(big, count) || !is_body(small, count) || big == small) {
        big = 0;
        for (std::size_t i = 1; i < count; ++i) {
            if (gm[i] > gm[static_cast<std::size_t>(big)]) {
                big = static_cast<int>(i);
            }
        }
        small = -1;
        double nearest = 0.0;
        for (std::size_t i = 0; i < count; ++i) {
            const double distance = (shown.position[i] - shown.position[static_cast<std::size_t>(big)]).norm();
            if (static_cast<int>(i) != big && (small < 0 || distance < nearest)) {
                small = static_cast<int>(i);
                nearest = distance;
            }
        }
    }
    const auto b = static_cast<std::size_t>(big);
    const auto s = static_cast<std::size_t>(small);
    facts.big = big;
    facts.small = small;
    facts.big_name = bodies[b].name;
    facts.small_name = bodies[s].name;
    facts.distance = (shown.position[s] - shown.position[b]).norm();
    facts.speed = (shown.velocity[s] - shown.velocity[b]).norm();
    if (facts.distance > 0.0) {
        // Each pulls on the other, so the energy to part them is that of the two wells
        // together: (GM + Gm) / r for each kilogram of their motion relative to each other.
        // For the Moon and the Earth, the Moon's own adds 1.2 percent; for two stars of the
        // same mass it doubles it. The escape speed and the share of the energy the small one
        // has in its motion (v^2 / 2 of it) follow from the same number.
        facts.energy_to_leave = (gm[b] + gm[s]) / facts.distance;
        facts.escape_speed = std::sqrt(2.0 * facts.energy_to_leave);
        facts.energy_share = 0.5 * facts.speed * facts.speed / facts.energy_to_leave;
        facts.slowing = gm[b] / (constants::c2 * facts.distance);
    }
    return facts;
}

std::string fill(std::string_view text, const GuideFacts& facts) {
    struct Word {
        std::string_view key;
        std::string value;
    };
    const std::array<Word, 10> words = {{
        {"{big}", in_a_sentence(facts.big_name, false)},
        {"{Big}", in_a_sentence(facts.big_name, true)},
        {"{small}", in_a_sentence(facts.small_name, false)},
        {"{Small}", in_a_sentence(facts.small_name, true)},
        {"{distance}", describe_length(facts.distance)},
        {"{speed}", describe_speed(facts.speed)},
        {"{escape}", describe_speed(facts.escape_speed)},
        {"{energy}", describe_energy(facts.energy_to_leave)},
        {"{share}", std::format("{:.0f}", 100.0 * facts.energy_share)},
        {"{lost}", describe_time_lost_daily(facts.slowing)},
    }};
    std::string filled;
    filled.reserve(text.size() + 64);
    for (std::size_t at = 0; at < text.size();) {
        const auto word =
            text[at] == '{'
                ? std::ranges::find_if(words, [&](const Word& w) { return text.substr(at).starts_with(w.key); })
                : words.end();
        if (word != words.end()) {
            filled += word->value;
            at += word->key.size();
        } else {
            filled += text[at];
            ++at;
        }
    }
    return filled;
}

void Guide::start(Session& session, std::size_t step) {
    if (!saved_) {
        saved_ = Saved{.scenario = std::string(session.simulation().scenario().key),
                       .settings = session.settings(),
                       .camera = session.camera()};
    }
    go(session, step);
}

void Guide::leave(Session& session) {
    if (!saved_) {
        return;
    }
    if (saved_->scenario == session.simulation().scenario().key) {
        session.settings() = saved_->settings;
        session.camera() = saved_->camera;
        session.refocus(); // on where the body it followed is by now
    }
    saved_.reset();
    step_ = 0;
}

bool Guide::stale(const Session& session) const {
    return saved_.has_value() && saved_->scenario != session.simulation().scenario().key;
}

void Guide::go(Session& session, std::size_t step) {
    if (stale(session)) {
        saved_ = Saved{.scenario = std::string(session.simulation().scenario().key),
                       .settings = session.settings(),
                       .camera = session.camera()};
    }
    step_ = std::min(step, steps.size() - 1);
    const GuideFacts facts = guide_facts(session);
    if (facts.big < 0) {
        return; // nothing to tell it with
    }

    // Every scene starts from the scenario's own view of the two bodies, with the sizes of
    // things as the user has them.
    ViewSettings settings = default_settings(session.simulation().scenario());
    const ViewSettings& before = session.settings();
    settings.body_scale = before.body_scale;
    settings.min_body_pixels = before.min_body_pixels;
    settings.line_width = before.line_width;
    settings.orbit_body = facts.small;
    settings.orbit_around = facts.big;
    settings.focus_body = facts.big;
    settings.trail_frame = facts.big; // the small one's path around the large one
    settings.section = {.shown = false, .body_a = facts.big, .body_b = facts.small};
    FabricSettings& fabric = settings.fabric;
    fabric.plane = SheetPlane::two_bodies;
    fabric.plane_body_a = facts.big;
    fabric.plane_body_b = facts.small;

    Outlook outlook = Outlook::oblique;
    switch (step_) {
    case 0: // the bodies in bare space
        fabric.form = FabricForm::none;
        break;
    case 1: // the number at every place: the surfaces in space on which it is the same
        fabric.form = FabricForm::shells;
        break;
    case 2: // one slice: the sheet without its depth, from above
        fabric.depth = 0.0;
        fabric.show_flat_grid = false;
        outlook = Outlook::above;
        break;
    case 3: // the number as depth, beside the map it was
        outlook = Outlook::isometric;
        break;
    case 4: // what the depth means: with the cut through both bodies
        settings.section.shown = true;
        break;
    default: // another slice: square to the line between the two, the small one straight above
        fabric.plane = SheetPlane::across_two_bodies;
        fabric.flatten = false;
        break;
    }

    session.settings() = settings;
    session.refocus();
    const bool last = step_ + 1 == steps.size();
    session.camera().distance = std::clamp(facts.distance / (last ? apart_in_last_view : apart_in_view),
                                           gfx::OrbitCamera::min_distance, gfx::OrbitCamera::max_distance);
    session.look_from(outlook);
    if (step_ == 2) {
        // The map the right way up: the sheet's first axis to the right, its second upwards,
        // so that the lines of the grid run across the picture and up it.
        session.camera().yaw = -1.5707963267948966;
    } else if (last) {
        session.camera().pitch = last_pitch;
    }
}

} // namespace stf::view
