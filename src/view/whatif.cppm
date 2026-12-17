// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.view:whatif;

import stf.core;
import stf.dynamics;
import stf.scenario;
import :session;

// "What if": one body of the running system given another speed, distance or mass, and what
// two bodies alone would then do, in words. The simulation says what really happens, with
// every body in it; the forecast is there to choose a change by, and to compare with.
//
// And scenarios of one's own: bodies put into the running system and taken out of it, and
// the system kept under a name, in a file, to come back to.

export namespace stf::view {

/// A change to one body, asked for relative to another.
struct BodyChange {
    int body = -1;         ///< the body to change
    int around = -1;       ///< the body its speed and distance are counted from
    double speed = 1.0;    ///< its speed relative to `around`, as a multiple of what it is
    double distance = 1.0; ///< its distance from `around`, as a multiple of what it is
    double mass = 1.0;     ///< its mass, as a multiple of what it is

    /// Whether it names two different bodies of a system of `count` bodies.
    [[nodiscard]] bool valid(std::size_t count) const noexcept;
    /// Whether it changes anything.
    [[nodiscard]] bool changes() const noexcept { return speed != 1.0 || distance != 1.0 || mass != 1.0; }
};

/// The change to begin with, with nothing changed yet: to a moon around its planet if the
/// scenario has one, otherwise to its lightest body around the one that body goes around.
/// Not valid if the scenario has fewer than two bodies.
[[nodiscard]] BodyChange suggest_change(const Scenario& scenario);

/// The scenario with that change made: the mass first, then the distance, then the speed, the
/// last two as stf::set_relative_state makes them. The scenario itself if the change is not valid.
[[nodiscard]] Scenario changed(const Scenario& scenario, const BodyChange& change);

/// What becomes of a body on the path two bodies alone would follow.
enum class Fate {
    orbits,  ///< it goes around the other, for ever
    escapes, ///< it leaves and does not come back
    hits,    ///< its path leads into the other
};

/// What two bodies alone would do: the Kepler orbit of one around the other through where it
/// is and how it moves now.
struct Forecast {
    double distance = 0.0;       ///< between the two now [m]
    double speed = 0.0;          ///< of one relative to the other now [m/s]
    double circular_speed = 0.0; ///< the speed that keeps a body on a circle at that distance [m/s]
    /// the least speed that takes it away for good [m/s]: the square root of two times that
    double escape_speed = 0.0;
    double touching = 0.0; ///< the distance at which the two touch [m]: the sum of their radii
    Fate fate = Fate::orbits;
    double nearest = 0.0;  ///< the least distance on the path [m]; where it would be, were the two points, if it hits
    double farthest = 0.0; ///< the greatest [m]; infinite if it escapes
    double period = 0.0;   ///< once around [s]; infinite if it escapes
    /// If it hits and is on a closed path: how long until the two touch [s].
    std::optional<double> until_impact;
    /// If a third, heavier body is there to compete: the body, and the distance up to which
    /// the pull of `around` holds a satellite against its tide [m] (the Hill radius).
    int rival = -1;
    double reach = 0.0;
};

/// The forecast for body `body` of a scenario around body `around`. Both have to be bodies
/// of it, and different.
[[nodiscard]] Forecast forecast(const Scenario& scenario, std::size_t body, std::size_t around);

/// The forecast in sentences: what the body has and what it would need, and what becomes of
/// it. Names are those of the scenario's bodies.
[[nodiscard]] std::string describe(const Forecast& forecast, const Scenario& scenario, std::size_t body,
                                   std::size_t around);

/// A mass in the unit that suits it, from its gravitational parameter: "7.35e22 kg (0.0123
/// Earth masses)", "1.99e30 kg (1 solar mass)".
[[nodiscard]] std::string describe_mass(double gm);

/// Where two bodies met, in a sentence: "The Moon and the Earth met 5 d 3 h after the start."
[[nodiscard]] std::string describe(const Impact& impact, const Scenario& scenario);

/// Makes the change to the system a session is running, as it is now, and carries on from
/// there with the view kept (Session::change). Returns whether anything was changed.
bool apply(Session& session, const BodyChange& change);

// ---------------------------------------------------------------------------------------------
// Scenarios of one's own
// ---------------------------------------------------------------------------------------------

/// A kind of body that can be put into a scenario: a typical one of its kind.
struct BodyTemplate {
    std::string_view name; ///< "Star like the Sun"
    std::string_view note; ///< a line about it
    BodyKind kind = BodyKind::ordinary;
    double gm = 0.0;     ///< [m^3/s^2]
    double radius = 0.0; ///< [m]; a black hole's is its horizon's (stf::horizon_radius)
    std::array<float, 3> color{};
};

/// The kinds on offer, from the lightest to the heaviest.
[[nodiscard]] std::span<const BodyTemplate> body_templates();

/// A body to put in: which kind, and where.
struct NewBody {
    std::size_t kind = 0;  ///< of body_templates()
    std::string name{};    ///< the kind's own name if empty
    int around = 0;        ///< the body it is to go around
    double distance = 0.0; ///< from that body [m]
    /// The direction it lies in from that body: from the x axis towards y, in the plane z = 0 [rad].
    double bearing = 0.0;
};

/// How far from body `around` to suggest putting a new one: half as far as its nearest
/// neighbour is; around a body alone, fifty times its size.
[[nodiscard]] double suggest_distance(const Scenario& scenario, std::size_t around);

/// A scenario with a body put into it, and where the two are in it.
struct AddedBody {
    Scenario scenario{};
    std::size_t body = 0;   ///< the new one
    std::size_t around = 0; ///< the one it goes around
};

/// The scenario with such a body in it, on a circle around `around` (anticlockwise seen from
/// +z) at the speed that keeps two bodies alone on one, and the whole brought back to rest at
/// its centre of mass. Its name is made to differ from the others'. It is in the scenario's
/// first view: after the bodies that view is of, if that is not all of them. The step is the
/// one that suits the new set of bodies (stf::suggest_step). Nothing if there is no such kind
/// or body, or the two would touch.
[[nodiscard]] std::optional<AddedBody> with_body(const Scenario& scenario, const NewBody& body);

/// The scenario without one of its bodies, brought back to rest at the centre of mass of the
/// others, with the step that suits them. Nothing if it is the only one, or there is no such
/// body.
[[nodiscard]] std::optional<Scenario> without_body(const Scenario& scenario, std::size_t body);

/// Puts a body into the running system as it is at this moment, or takes one out, and carries
/// on from there (Session::change); Session::revert undoes it. False if with_body or
/// without_body refuse.
bool add(Session& session, const NewBody& body);
bool remove(Session& session, std::size_t body);

/// The file a scenario called `name` is kept in, in a directory: named after it
/// (stf::scenario_file_stem), and not as a built-in scenario is.
[[nodiscard]] std::filesystem::path kept_file(std::string_view name, const std::filesystem::path& directory);

/// Keeps the running system as it is at this moment as a scenario called `name`, in
/// kept_file(name, directory), in place of what that file held. Its key is the file's name
/// and its step the one in use. Returns the file, or what went wrong.
[[nodiscard]] std::expected<std::filesystem::path, std::string> keep(const Session& session, std::string_view name,
                                                                     const std::filesystem::path& directory);

/// A scenario file of the user's, as a menu lists it.
struct KeptScenario {
    std::filesystem::path file{};
    std::string key{};  ///< of the scenario; the file's name if it cannot be read
    std::string name{}; ///< likewise
    std::string description{};
    std::string error{}; ///< what is wrong with it, if it cannot be read
};

/// The scenario files of a directory, in the order of their files' names, each read to see
/// what it is called and whether it can be used.
[[nodiscard]] std::vector<KeptScenario> kept_scenarios(const std::filesystem::path& directory);

} // namespace stf::view
