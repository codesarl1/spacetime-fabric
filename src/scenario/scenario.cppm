// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.scenario - what to simulate: the bodies, where they are at the start, and the reference
// data from JPL that the simulation is checked against.
module;

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module stf.scenario;

import stf.core;
import stf.dynamics;

export namespace stf {

// ---------------------------------------------------------------------------------------------
// Reference ephemeris data
// ---------------------------------------------------------------------------------------------

/// Position and velocity of a body at one instant. SI units.
struct EphemerisRecord {
    double jd_tdb = 0.0;          ///< Julian date, barycentric dynamical time
    Vec3 position = Vec3::Zero(); ///< [m]
    Vec3 velocity = Vec3::Zero(); ///< [m/s]
};

/// A table of state vectors of one body, as returned by the JPL Horizons system.
struct EphemerisTable {
    std::string target_name; ///< e.g. "Sun"
    int target_id = 0;       ///< Horizons / NAIF id, e.g. 10
    std::string source;      ///< the ephemeris the numbers come from, e.g. "DE441"
    std::vector<EphemerisRecord> records;

    /// The record at the given epoch, if the table has one (matched to within a millisecond).
    [[nodiscard]] const EphemerisRecord* at(double jd_tdb) const noexcept;
};

/// Parses the text of a Horizons "VECTORS" response (see tools/fetch_horizons.sh for the query).
///
/// To rule out mixing frames or units, the response is rejected unless it states: centre =
/// solar-system barycentre, frame = ecliptic of J2000.0, units = km and km/s, geometric states
/// (no light-time or aberration corrections). Values are converted to metres and m/s.
[[nodiscard]] std::expected<EphemerisTable, std::string> parse_horizons_vectors(std::string_view text);

// ---------------------------------------------------------------------------------------------
// Bodies
// ---------------------------------------------------------------------------------------------

/// What kind of thing a body is. The dynamics treat every kind alike, as a point with a mass
/// and, if it has one, the field of its shape (BodyInfo::figure); the kind says how the body
/// is shown and what its radius is the radius of.
enum class BodyKind {
    ordinary,     ///< a planet, a moon or anything else that is a ball of rock, ice or gas
    star,         ///< a ball of gas that shines
    white_dwarf,  ///< the remains of a star like the Sun, the size of the Earth
    neutron_star, ///< the remains of a heavier star, some 12 km in radius: pulsars and magnetars are these
    black_hole,   ///< no surface: its radius is that of its horizon in the coordinates used here, GM/c^2
    /// A machine sent out from the Earth. It has no mass to speak of: it moves in the field
    /// of the others and changes nothing for them (a test particle). Its radius is half its
    /// largest size.
    spacecraft,
};

/// A body: one of those the project knows about, or one of a scenario.
struct BodyInfo {
    std::string key;     ///< short identifier, e.g. "earth"
    std::string name;    ///< display name, e.g. "Earth"
    int horizons_id = 0; ///< id of the body (or of its system's barycentre) in JPL Horizons; 0 if it has none
    double gm = 0.0;     ///< gravitational parameter [m^3/s^2]
    /// Mean radius [m]. For drawing, and to tell when two bodies touch; never for the dynamics.
    double radius = 0.0;
    std::array<float, 3> color{}; ///< display colour, sRGB in 0..1
    BodyKind kind = BodyKind::ordinary;
    /// The field of its shape beyond a point mass, used when the effect "figures" is on.
    /// Empty for most bodies: the Earth and the Sun have one.
    Figure figure{};
};

/// The radius of a black hole's horizon in the harmonic coordinates the equations of motion
/// are written in: GM/c^2 [m], half the Schwarzschild radius, which measures the horizon's
/// circumference instead.
[[nodiscard]] double horizon_radius(double gm) noexcept;

/// All known bodies: the Sun, the planets (those with moons as the barycentre of their system,
/// except the Earth), the Moon and the Pluto system.
[[nodiscard]] std::span<const BodyInfo> body_catalogue() noexcept;

/// The spacecraft whose flown paths are built in. They have no mass (gm is 0): bodies of a
/// scenario like any other, which the others do not notice.
[[nodiscard]] std::span<const BodyInfo> spacecraft_catalogue() noexcept;

/// The body or the spacecraft with the given key, or nullptr.
[[nodiscard]] const BodyInfo* find_body(std::string_view key) noexcept;

/// The reference ephemeris built into the program for the given body or spacecraft, or
/// nullptr. It holds the states at J2000.0 and at later epochs used for validation (see
/// data/horizons/).
[[nodiscard]] const EphemerisTable* reference_ephemeris(std::string_view body_key);

/// Julian dates (TDB) of the epochs in the built-in reference ephemeris.
namespace epochs {
inline constexpr double j2000 = 2'451'545.0;
inline constexpr double j2000_plus_30_days = 2'451'575.0;
inline constexpr double j2000_plus_1_year = 2'451'910.25;
inline constexpr double j2000_plus_10_years = 2'455'197.5;
} // namespace epochs

// ---------------------------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------------------------

/// A system of bodies with its initial state, ready to be simulated.
struct Scenario {
    std::string key;  ///< e.g. "sun-earth-moon"
    std::string name; ///< e.g. "Sun, Earth and Moon"
    std::string description;
    double epoch_jd_tdb = 0.0; ///< instant of the initial state
    std::vector<BodyInfo> bodies;
    std::vector<double> gm;         ///< gravitational parameter of each body [m^3/s^2]
    State state;                    ///< initial positions and velocities
    double suggested_step = 3600.0; ///< integration step [s] suited to the fastest orbit
    std::string source;             ///< where its numbers come from, in a sentence or two
    /// How many of the bodies, counted from the first, the first view takes in: for a system
    /// with a far companion that would shrink the rest to a dot. 0: all of them.
    std::size_t framed = 0;
};

/// Short description of a built-in scenario, for menus and --help.
struct ScenarioInfo {
    std::string_view key;
    std::string_view name;
    std::string_view description;
    std::string_view group;  ///< the heading it is listed under, e.g. "Solar system"
    std::string_view source; ///< where its numbers come from
};

/// The built-in scenarios; the first is the default.
[[nodiscard]] std::span<const ScenarioInfo> scenario_catalogue() noexcept;

/// Builds a built-in scenario by key.
[[nodiscard]] std::expected<Scenario, std::string> make_scenario(std::string_view key);

/// Where the origin of a scenario's coordinates is.
enum class Origin {
    solar_system_barycenter, ///< as in the JPL data: needed to compare with JPL positions
    own_barycenter,          ///< the barycentre of the chosen bodies, at rest: an isolated system
};

/// Builds a scenario from any subset of the catalogue at an epoch of the reference ephemeris.
[[nodiscard]] std::expected<Scenario, std::string> make_scenario(std::span<const std::string_view> body_keys,
                                                                 double epoch_jd_tdb, Origin origin);

/// The step [s] suited to a system as it is now: a five-hundredth of the period the closest
/// pair would have on a circle, rounded down to a round number.
[[nodiscard]] double suggest_step(std::span<const double> gm, const State& state);

/// A pace [simulated seconds per second] at which a scenario is worth watching: its quickest
/// orbit, among the bodies of its first view, takes some 25 seconds. A round number: a day a
/// second for the Moon, a year a second for the star S2.
[[nodiscard]] double suggest_pace(const Scenario& scenario);

/// The group of the catalogue the built-in scenario with this key is in ("Solar system",
/// "Stars, pulsars and black holes"), or nothing if there is none: a scenario from a file.
[[nodiscard]] std::string_view scenario_group(std::string_view key);

// ---------------------------------------------------------------------------------------------
// Changing a scenario
// ---------------------------------------------------------------------------------------------

/// The scenario that goes on from where a simulation of `scenario` has got to: the same
/// bodies with the positions and velocities `now`, `elapsed` seconds after its epoch. That
/// instant is the epoch of the new one.
[[nodiscard]] Scenario continued(const Scenario& scenario, const State& now, double elapsed);

/// The position and velocity of one body of a scenario relative to another.
[[nodiscard]] RelativeState relative_state(const Scenario& scenario, std::size_t body, std::size_t around);

/// The bodies that go around `body` rather than around the heavier `around`: lighter than
/// `body` and within the distance up to which its pull holds them against the tide of
/// `around` (its Hill radius, d (m / 3M)^(1/3)). The Moon, for the Earth around the Sun; none
/// if `body` is the heavier of the two.
[[nodiscard]] std::vector<std::size_t> satellites(const Scenario& scenario, std::size_t body, std::size_t around);

/// The body that `body` goes around: the lightest body that holds it as a satellite against
/// the heaviest body of the scenario (see satellites()); failing that, the heaviest body; and
/// for the heaviest itself, the body that pulls on it most. `body` if it is alone.
[[nodiscard]] std::size_t primary_of(const Scenario& scenario, std::size_t body);

/// Puts `body` at `relative.position` from `around`, moving at `relative.velocity` relative
/// to it. The satellites of either go with it. The centre of mass of the two, and its
/// velocity, stay what they are: `around` is moved the other way, in proportion to the
/// masses, so that the rest of the system sees the pair as before. (If neither has mass, only
/// `body` moves.)
void set_relative_state(Scenario& scenario, std::size_t body, std::size_t around, const RelativeState& relative);

/// Multiplies the velocity of `body` relative to `around` by `factor`, in the same way. With
/// nothing it stops there, to fall straight in; with the square root of two a body on a
/// circle has the speed of escape.
void scale_relative_velocity(Scenario& scenario, std::size_t body, std::size_t around, double factor);

/// Gives a body another mass, as its gravitational parameter GM [m^3/s^2]. Its radius stays,
/// except a black hole's, which is its mass.
void set_gm(Scenario& scenario, std::size_t body, double gm);

/// Words that name something other than a body wherever a body can be named ("barycentre",
/// "barycenter": the centre of mass of all of them; "every": all of them), so no body has one
/// of them as its key.
[[nodiscard]] bool reserved_body_key(std::string_view key) noexcept;

/// Adds a body at a position and with a velocity given relative to body `around`, or to the
/// origin of the coordinates if there is no such body. The others stay as they are. Its key
/// is made to differ from theirs and from the reserved words, and to read back from a
/// scenario's text as it is: on one line, without '#' and blanks at either end ("body" if
/// nothing is left). Returns its index.
std::size_t add_body(Scenario& scenario, BodyInfo body, const RelativeState& relative,
                     std::optional<std::size_t> around = std::nullopt);

/// Takes a body out. The others stay as they are.
void remove_body(Scenario& scenario, std::size_t body);

// ---------------------------------------------------------------------------------------------
// Scenarios as text
// ---------------------------------------------------------------------------------------------

/// A scenario written out as text that parse_scenario reads back to the same numbers, bit
/// for bit: a line "name = value" for each of its properties, then the same for each body
/// under a line "[body]". SI units; '#' starts a comment.
[[nodiscard]] std::string format_scenario(const Scenario& scenario);

/// Reads such a text. What is wrong with it is said with the number of the line. A text that
/// gives the scenario no key ("scenario = ...") gets "custom"; one without a name, its key.
/// A black hole given no radius gets that of its horizon. Two bodies at the same place are
/// refused: the pull between them has no value.
[[nodiscard]] std::expected<Scenario, std::string> parse_scenario(std::string_view text);

/// The ending of a scenario's file: ".stf".
inline constexpr std::string_view scenario_file_ending = ".stf";

/// The largest scenario file that is read [bytes]: 16 MiB, room for some 200 000 bodies.
inline constexpr std::uintmax_t scenario_file_limit = std::uintmax_t{16} << 20U;

/// Reads a scenario from a file of such text. One that gives itself no key gets the name of
/// its file, without the ending. What is wrong is said with the name of the file. Only an
/// ordinary file of at most scenario_file_limit bytes is read.
[[nodiscard]] std::expected<Scenario, std::string> read_scenario_file(const std::filesystem::path& file);

/// Writes a scenario to a file as such text, in place of what the file held, making the
/// directory it is to be in if need be. One with the key of a built-in scenario is written
/// with a key of its own, from the name of the file, so as not to be taken for the built-in
/// one when it is read back.
[[nodiscard]] std::expected<void, std::string> write_scenario_file(const Scenario& scenario,
                                                                   const std::filesystem::path& file);

/// The scenario files of a directory (those ending in ".stf"), in the order of their names.
/// None if there is no such directory.
[[nodiscard]] std::vector<std::filesystem::path> scenario_files(const std::filesystem::path& directory);

/// A name for the file of a scenario called `name`: its letters in lower case and its digits,
/// with a dash for each run of anything else: "My pulsar, 2nd try" gives "my-pulsar-2nd-try".
/// "scenario" if nothing is left.
[[nodiscard]] std::string scenario_file_stem(std::string_view name);

} // namespace stf

namespace stf::detail {

// The scenarios beyond the solar system (systems.cpp), for scenario_catalogue and make_scenario.
[[nodiscard]] std::span<const ScenarioInfo> systems_catalogue() noexcept;
[[nodiscard]] std::optional<Scenario> make_system(std::string_view key);

} // namespace stf::detail
