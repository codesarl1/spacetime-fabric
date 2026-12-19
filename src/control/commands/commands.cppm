// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands: everything that can be done to a session, each under a name, with what it
// takes (a JSON Schema, which the arguments are held against before the command sees
// them) and what it gives back (a JSON object).
//
// A command does nothing the modules below do not do: it reads its arguments, calls what
// the interface's panels call, and writes down what came of it.
//
// This partition is what the files of the commands share: the helpers, the words for the
// choices, and a declaration of every command; table.cpp lists them.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

module stf.control:commands;

import :detail;
import :types;
import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

namespace stf::control::detail {

// --- Helpers (support.cpp) ---------------------------------------------------------------------

[[noreturn]] void refuse(std::string why);
Json numbers(const Vec3& vector);
Vec3 vector_of(const Json& three);

// A number as JSON has it: what is no number (a period without end, say) is null there.
Json number_or_null(double value);

// A name or a key given by command has to be one a scenario file holds as it is, so that
// what is given is what a file gives back: one line of text, without '#' (where a comment
// starts in a file) and without blanks at its ends. (Written to a file, a line break in a
// name would be made a blank: nothing could be slipped into a file with it. But the name
// read back would not be the name given.)
void one_line(std::string_view text, std::string_view what);

std::size_t body_of(const Simulation& simulation, const Json& named);

// The same, or the barycentre ("barycentre"; view::barycenter is its number).
int body_or_barycentre(const Simulation& simulation, const Json& named);

Json body_or_barycentre(const Simulation& simulation, int body);
/// A body, or "every" (view::every_body): whose trails are coloured.
int body_or_every(const Simulation& simulation, const Json& named);
Json body_or_every(const Simulation& simulation, int body);

// The system as it is at this moment, to change and go on from.
Scenario as_it_is(const Simulation& simulation);

Json impact_of(const Simulation& simulation);
// The effects beyond point masses this build has: for each, whether it is on.
Json effects_of(const Simulation& simulation);
Json state_of(const view::Session& session);

// A short account of the system, for the commands that change it.
Json outcome_of(const view::Session& session);

Json camera_of(const gfx::OrbitCamera& camera);
Json view_of(const view::Session& session);

// A file a command is to write: refused unless its name ends as files of that kind do, and
// unless there is none of that name yet or the caller says to write over it.
//
// A command that wrote whatever name it was given could be made to write a script: what a
// scenario is called and described as is the caller's own text, and a caller may be a
// language model reading text that someone else wrote for it. A file ending in .stf or
// .png is run by nothing.
void may_write(const std::filesystem::path& file, std::string_view ending, std::string_view what,
               const Json& arguments);

// The file an argument names, read as UTF-8 on every system. Refused if the name has a
// control character in it: a NUL would end the name where the system reads it, after the
// check of its ending ("x.sh\u0000.stf" would be written as x.sh), and a line break is in
// no name a person means.
std::filesystem::path file_argument(const Json& arguments, std::string_view key = "file");

// --- Words for the choices ---------------------------------------------------------------------

template <typename Choice>
struct Word {
    Choice choice;
    std::string_view word;
};

inline constexpr std::array<Word<BodyKind>, 6> kinds = {{{BodyKind::ordinary, "ordinary"},
                                                         {BodyKind::star, "star"},
                                                         {BodyKind::white_dwarf, "white-dwarf"},
                                                         {BodyKind::neutron_star, "neutron-star"},
                                                         {BodyKind::black_hole, "black-hole"},
                                                         {BodyKind::spacecraft, "spacecraft"}}};
inline constexpr std::array<Word<GravityModel>, 2> laws = {
    {{GravityModel::relativistic, "relativity"}, {GravityModel::newtonian, "newton"}}};
inline constexpr std::array<Word<view::FabricForm>, 4> forms = {{{view::FabricForm::none, "none"},
                                                                 {view::FabricForm::sheet, "sheet"},
                                                                 {view::FabricForm::lattice, "lattice"},
                                                                 {view::FabricForm::shells, "shells"}}};
inline constexpr std::array<Word<view::FieldFrame>, 2> fields = {
    {{view::FieldFrame::local, "local"}, {view::FieldFrame::barycentric, "whole"}}};
inline constexpr std::array<Word<view::SheetPlane>, 3> planes = {
    {{view::SheetPlane::ecliptic, "ecliptic"},
     {view::SheetPlane::two_bodies, "two_bodies"},
     {view::SheetPlane::across_two_bodies, "across_two_bodies"}}};
inline constexpr std::array<Word<DepthTransform>, 2> transforms = {
    {{DepthTransform::logarithmic, "logarithmic"}, {DepthTransform::linear, "linear"}}};
inline constexpr std::array<Word<view::LatticeColor>, 2> lattice_colors = {
    {{view::LatticeColor::curvature, "curvature"}, {view::LatticeColor::clock_slowing, "slowing"}}};
inline constexpr std::array<Word<view::TrailColor>, 10> trail_colors = {
    {{view::TrailColor::body, "body"},
     {view::TrailColor::distance, "distance"},
     {view::TrailColor::speed, "speed"},
     {view::TrailColor::radial_speed, "radial_speed"},
     {view::TrailColor::acceleration, "acceleration"},
     {view::TrailColor::kinetic_energy, "kinetic_energy"},
     {view::TrailColor::potential_energy, "potential_energy"},
     {view::TrailColor::orbital_energy, "orbital_energy"},
     {view::TrailColor::eccentricity, "eccentricity"},
     {view::TrailColor::clock_slowing, "clock_slowing"}}};
inline constexpr std::array<Word<view::Outlook>, 4> outlooks = {{{view::Outlook::oblique, "oblique"},
                                                                 {view::Outlook::above, "above"},
                                                                 {view::Outlook::side, "side"},
                                                                 {view::Outlook::isometric, "isometric"}}};
inline constexpr std::array<Word<view::Fate>, 3> fates = {
    {{view::Fate::orbits, "orbits"}, {view::Fate::escapes, "escapes"}, {view::Fate::hits, "hits"}}};

template <typename Choice, std::size_t Count>
std::string_view word_of(const std::array<Word<Choice>, Count>& words, Choice choice) {
    for (const Word<Choice>& one : words) {
        if (one.choice == choice) {
            return one.word;
        }
    }
    return "";
}

// The choice a word stands for. (That it is one of the words, the schema has seen to.)
template <typename Choice, std::size_t Count>
Choice choice_of(const std::array<Word<Choice>, Count>& words, const Json& word) {
    for (const Word<Choice>& one : words) {
        if (one.word == word.get<std::string_view>()) {
            return one.choice;
        }
    }
    refuse(std::format("{} is not one of the choices", word.dump()));
}

// --- The commands, each given its arguments held against its schema ----------------------------

// scenarios.cpp
Json scenarios_list(Host& host, const Json&);
Json scenario_load(Host& host, const Json& arguments);
Json scenario_text(Host& host, const Json&);
Json scenario_save(Host& host, const Json& arguments);
Json scenario_keep(Host& host, const Json& arguments);
Json scenario_restart(Host& host, const Json&);
Json scenario_revert(Host& host, const Json&);

// simulation.cpp
Json state(Host& host, const Json&);
Json simulation_set(Host& host, const Json& arguments);
Json simulation_step(Host& host, const Json& arguments);
Json history(Host& host, const Json& arguments);

// bodies.cpp
Json body_set(Host& host, const Json& arguments);
Json body_change(Host& host, const Json& arguments);
Json body_templates(Host&, const Json&);
Json body_add(Host& host, const Json& arguments);
Json body_remove(Host& host, const Json& arguments);
Json forecast(Host& host, const Json& arguments);

// view.cpp
Json field_at(Host& host, const Json& arguments);
Json view_get(Host& host, const Json&);
Json view_set(Host& host, const Json& arguments);
Json view_look_from(Host& host, const Json& arguments);
Json view_frame_all(Host& host, const Json&);
Json picture_describe(Host& host, const Json& arguments);

// program.cpp
Json guide_steps(Host& host, const Json&);
Json guide_go(Host& host, const Json& arguments);
Json guide_leave(Host& host, const Json&);
Json preferences_get(Host& host, const Json&);
Json preferences_set(Host& host, const Json& arguments);
Json picture_save(Host& host, const Json& arguments);
Json panel_list(Host& host, const Json&);
Json panel_show(Host& host, const Json& arguments);
Json panel_hide(Host& host, const Json& arguments);
Json quit(Host& host, const Json&);

} // namespace stf::control::detail
