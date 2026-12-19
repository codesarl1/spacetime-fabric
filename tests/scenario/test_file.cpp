// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

import stf.core;
import stf.dynamics;
import stf.scenario;

using Catch::Matchers::ContainsSubstring;
using stf::Scenario;
using stf::Vec3;

namespace {

constexpr std::string_view two_bodies = R"(# A star and a planet
scenario = toy
name = A toy system   # with a comment after it
epoch = 2460000.5
step = 120

[body]
key = star
name = The star
kind = star
gm = 1.0e20
radius = 5.0e8
color = 1 0.9 0.5
position = 0 0 0
velocity = 0 0 0

[body]
gm = 4.0e14
position = 1.0e11 -2.5e10 3
velocity = 0 3.0e4 -1.5
)";

std::string without(std::string_view text, std::string_view line) {
    std::string result(text);
    const std::size_t at = result.find(line);
    REQUIRE(at != std::string::npos);
    result.erase(at, line.size());
    return result;
}

std::string with(std::string_view text, std::string_view old, std::string_view replacement) {
    std::string result(text);
    const std::size_t at = result.find(old);
    REQUIRE(at != std::string::npos);
    result.replace(at, old.size(), replacement);
    return result;
}

} // namespace

TEST_CASE("a scenario written as text is read back to the same numbers, bit for bit", "[scenario][file]") {
    const std::string_view key = GENERATE("earth-moon", "sun-earth-moon", "solar-system");
    CAPTURE(key);
    Scenario scenario = *stf::make_scenario(key);
    // With some of everything a scenario of the user's own may have.
    scenario.bodies[0].kind = stf::BodyKind::black_hole;
    scenario.bodies[1].kind = stf::BodyKind::neutron_star;
    scenario.suggested_step = 1.0 / 3.0;
    scenario.epoch_jd_tdb = 2451545.0 + 1.0 / 7.0;
    scenario.state.velocity.set(1, Vec3(1.0 / 3.0, -2.0e-300, 1.7976931348623157e308));
    // A shape about a fixed axis, written as given (not made a unit vector).
    scenario.bodies[1].figure = {.radius = 1.0 / 3.0,
                                 .zonal = {1.0 / 7.0, -2.0e-300, 0.0},
                                 .pole_model = stf::PoleModel::fixed,
                                 .pole = Vec3(1.0 / 3.0, -0.5, 2.0)};

    const std::string text = stf::format_scenario(scenario);
    const auto read = stf::parse_scenario(text);
    REQUIRE(read.has_value());
    CHECK(read->key == scenario.key);
    CHECK(read->name == scenario.name);
    CHECK(read->description == scenario.description);
    CHECK(read->epoch_jd_tdb == scenario.epoch_jd_tdb);
    CHECK(read->suggested_step == scenario.suggested_step);
    CHECK(read->gm == scenario.gm);
    REQUIRE(read->bodies.size() == scenario.bodies.size());
    REQUIRE(read->state.size() == scenario.state.size());
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        CAPTURE(i);
        CHECK(read->bodies[i].key == scenario.bodies[i].key);
        CHECK(read->bodies[i].name == scenario.bodies[i].name);
        CHECK(read->bodies[i].kind == scenario.bodies[i].kind);
        CHECK(read->bodies[i].gm == scenario.gm[i]);
        CHECK(read->bodies[i].radius == scenario.bodies[i].radius);
        CHECK(read->bodies[i].color == scenario.bodies[i].color);
        CHECK(read->state.position[i] == scenario.state.position[i]);
        CHECK(read->state.velocity[i] == scenario.state.velocity[i]);
        const stf::Figure& figure = scenario.bodies[i].figure;
        CHECK(read->bodies[i].figure.empty() == figure.empty());
        if (!figure.empty()) {
            CHECK(read->bodies[i].figure.radius == figure.radius);
            CHECK(read->bodies[i].figure.zonal == figure.zonal);
            CHECK(read->bodies[i].figure.pole_model == figure.pole_model);
            if (figure.pole_model == stf::PoleModel::fixed) {
                CHECK(read->bodies[i].figure.pole == figure.pole);
            }
        }
    }
    // Written again, the text is the same.
    CHECK(stf::format_scenario(*read) == text);
}

TEST_CASE("each kind of body has its word in a scenario file", "[scenario][file][spacecraft]") {
    // The words are what a person writes and reads: fixed, each for its kind.
    const std::array<std::pair<stf::BodyKind, std::string_view>, 6> words = {
        {{stf::BodyKind::ordinary, "ordinary"},
         {stf::BodyKind::star, "star"},
         {stf::BodyKind::white_dwarf, "white-dwarf"},
         {stf::BodyKind::neutron_star, "neutron-star"},
         {stf::BodyKind::black_hole, "black-hole"},
         {stf::BodyKind::spacecraft, "spacecraft"}}};
    for (const auto& [kind, word] : words) {
        CAPTURE(word);
        // Read,
        const auto read = stf::parse_scenario(with(two_bodies, "kind = star", std::format("kind = {}", word)));
        REQUIRE(read.has_value());
        CHECK(read->bodies[0].kind == kind);
        // and written.
        Scenario scenario = *stf::make_scenario("earth-moon");
        scenario.bodies[1].kind = kind;
        CHECK(stf::format_scenario(scenario).contains(std::format("key = moon\nname = Moon\nkind = {}\n", word)));
    }
    // The spacecraft of the built-in scenario is written as one.
    CHECK(stf::format_scenario(*stf::make_scenario("ulysses"))
              .contains("key = ulysses\nname = Ulysses\nkind = spacecraft\n"));
}

TEST_CASE("a scenario can be written by hand, with comments and with things left out", "[scenario][file]") {
    const auto scenario = stf::parse_scenario(two_bodies);
    REQUIRE(scenario.has_value());
    CHECK(scenario->key == "toy");
    CHECK(scenario->name == "A toy system");
    CHECK(scenario->description.empty());
    CHECK(scenario->epoch_jd_tdb == 2460000.5);
    CHECK(scenario->suggested_step == 120.0);
    REQUIRE(scenario->bodies.size() == 2);
    CHECK(scenario->bodies[0].key == "star");
    CHECK(scenario->bodies[0].name == "The star");
    CHECK(scenario->bodies[0].kind == stf::BodyKind::star);
    CHECK(scenario->bodies[0].radius == 5.0e8);
    CHECK(scenario->bodies[0].color == std::array<float, 3>{1.0F, 0.9F, 0.5F});
    CHECK(scenario->gm == std::vector<double>{1.0e20, 4.0e14});
    // The second body says only what it must: it gets a key, its key for a name, no size,
    // and a grey to be drawn in.
    CHECK(scenario->bodies[1].key == "body-2");
    CHECK(scenario->bodies[1].name == "body-2");
    CHECK(scenario->bodies[1].kind == stf::BodyKind::ordinary);
    CHECK(scenario->bodies[1].radius == 0.0);
    CHECK(scenario->bodies[1].color == std::array<float, 3>{0.8F, 0.8F, 0.8F});
    CHECK(scenario->state.position[1] == Vec3(1.0e11, -2.5e10, 3.0));
    CHECK(scenario->state.velocity[1] == Vec3(0.0, 3.0e4, -1.5));

    // Without a step, the one suited to the system as it is; without an epoch, J2000.
    const auto bare = stf::parse_scenario(without(without(two_bodies, "step = 120\n"), "epoch = 2460000.5\n"));
    REQUIRE(bare.has_value());
    CHECK(bare->suggested_step == stf::suggest_step(bare->gm, bare->state));
    CHECK(bare->suggested_step > 0.0);
    CHECK(bare->epoch_jd_tdb == stf::epochs::j2000);
    // Without a key or a name: "custom".
    const auto nameless = stf::parse_scenario(
        without(without(two_bodies, "scenario = toy\n"), "name = A toy system   # with a comment after it\n"));
    REQUIRE(nameless.has_value());
    CHECK(nameless->key == "custom");
    CHECK(nameless->name == "custom");
    // Lines may end as they do on Windows.
    std::string windows;
    for (const char character : two_bodies) {
        windows += character == '\n' ? std::string("\r\n") : std::string(1, character);
    }
    const auto from_windows = stf::parse_scenario(windows);
    REQUIRE(from_windows.has_value());
    CHECK(from_windows->name == "A toy system");
    CHECK(from_windows->state.velocity[1] == Vec3(0.0, 3.0e4, -1.5));
}

TEST_CASE("what is wrong with a scenario's text is said with its line", "[scenario][file]") {
    const auto error_of = [](const std::string& text) {
        const auto result = stf::parse_scenario(text);
        REQUIRE_FALSE(result.has_value());
        return result.error();
    };
    CHECK(error_of("") == "the scenario has no body");
    CHECK(error_of("# nothing but a comment\nname = Empty\n") == "the scenario has no body");
    CHECK(error_of(with(two_bodies, "step = 120", "step = fast")) ==
          "line 5: step needs a positive number of seconds, got 'fast'");
    CHECK(error_of(with(two_bodies, "step = 120", "step = 0")) ==
          "line 5: step needs a positive number of seconds, got '0'");
    CHECK(error_of(with(two_bodies, "epoch = 2460000.5", "epoch = today")) ==
          "line 4: epoch needs a Julian date, got 'today'");
    CHECK(error_of(with(two_bodies, "step = 120", "colour = red")) == "line 5: a scenario has no 'colour'");
    CHECK(error_of(with(two_bodies, "step = 120", "what is this")) ==
          "line 5: expected 'name = value' or '[body]', got 'what is this'");
    CHECK(error_of(with(two_bodies, "kind = star", "kind = comet")) ==
          "line 10: kind needs ordinary, star, white-dwarf, neutron-star, black-hole or spacecraft, got 'comet'");
    CHECK(error_of(with(two_bodies, "gm = 1.0e20", "gm = -1")) ==
          "line 11: gm needs a number that is not negative, got '-1'");
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "radius = big")) ==
          "line 12: radius needs a number that is not negative, got 'big'");
    CHECK(error_of(with(two_bodies, "color = 1 0.9 0.5", "color = 1 0.9")) ==
          "line 13: color needs three numbers from 0 to 1, got '1 0.9'");
    CHECK(error_of(with(two_bodies, "color = 1 0.9 0.5", "color = 1 0.9 2")) ==
          "line 13: color needs three numbers from 0 to 1, got '1 0.9 2'");
    // Numbers that are not numbers, or too large for one, are not taken for any.
    CHECK(error_of(with(two_bodies, "gm = 1.0e20", "gm = inf")) ==
          "line 11: gm needs a number that is not negative, got 'inf'");
    CHECK(error_of(with(two_bodies, "step = 120", "step = infinity")) ==
          "line 5: step needs a positive number of seconds, got 'infinity'");
    CHECK(error_of(with(two_bodies, "epoch = 2460000.5", "epoch = nan")) ==
          "line 4: epoch needs a Julian date, got 'nan'");
    CHECK(error_of(with(two_bodies, "position = 0 0 0", "position = 0 nan 0")) ==
          "line 14: position needs three numbers, got '0 nan 0'");
    CHECK(error_of(with(two_bodies, "velocity = 0 3.0e4 -1.5", "velocity = 0 1e999 0")) ==
          "line 20: velocity needs three numbers, got '0 1e999 0'");
    CHECK(error_of(with(two_bodies, "position = 0 0 0", "position = 0 0 0 0")) ==
          "line 14: position needs three numbers, got '0 0 0 0'");
    CHECK(error_of(with(two_bodies, "velocity = 0 3.0e4 -1.5", "velocity = 0, 3.0e4, -1.5")) ==
          "line 20: velocity needs three numbers, got '0, 3.0e4, -1.5'");
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "mass = 5.0e8")) == "line 12: a body has no 'mass'");
    // A shape needs its radius and at least J2; its axis, a direction.
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "figure = 6.4e6")) ==
          "line 12: figure needs a radius above zero and at least one zonal harmonic, got '6.4e6'");
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "figure = 0 1e-3")) ==
          "line 12: figure needs a radius above zero and at least one zonal harmonic, got '0 1e-3'");
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "figure = 6.4e6 flat")) ==
          "line 12: figure needs a radius above zero and at least one zonal harmonic, got '6.4e6 flat'");
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "pole = 0 0 0")) ==
          "line 12: pole needs 'earth' or three numbers, not all zero, got '0 0 0'");
    CHECK(error_of(with(two_bodies, "radius = 5.0e8", "pole = north")) ==
          "line 12: pole needs 'earth' or three numbers, not all zero, got 'north'");
    // A body has to say how heavy it is, where it is and how it moves.
    CHECK(error_of(without(two_bodies, "gm = 1.0e20\n")) == "line 7: the body has no gm");
    CHECK(error_of(without(two_bodies, "position = 0 0 0\n")) == "line 7: the body has no position");
    CHECK(error_of(without(two_bodies, "velocity = 0 3.0e4 -1.5\n")) == "line 17: the body has no velocity");
    // And each a key of its own.
    CHECK(error_of(with(two_bodies, "[body]\ngm = 4.0e14", "[body]\nkey = star\ngm = 4.0e14")) ==
          "line 17: there are two bodies with the key 'star'");
}

TEST_CASE("text that would break a scenario's lines is not written into them", "[scenario][file]") {
    Scenario scenario = *stf::make_scenario("earth-moon");
    scenario.name = "Moon #2\nfaster";
    scenario.description = "  two lines\r\nof it  ";
    scenario.bodies[1].name = "Moon # the second";
    const auto read = stf::parse_scenario(stf::format_scenario(scenario));
    REQUIRE(read.has_value());
    CHECK(read->name == "Moon  2 faster");
    CHECK(read->description == "two lines  of it");
    CHECK(read->bodies[1].name == "Moon   the second");
    CHECK(read->bodies.size() == 2);
}

TEST_CASE("a scenario's file says where its numbers come from and which bodies its first view is of",
          "[scenario][file][systems]") {
    // Written only when there is something to say.
    const std::string plain = stf::format_scenario(*stf::parse_scenario(std::string(two_bodies)));
    CHECK(plain.find("source") == std::string::npos);
    CHECK(plain.find("framed") == std::string::npos);

    const std::string text = with(two_bodies, "step = 120", "step = 120\nsource = Measured by hand, 2026.\nframed = 2");
    const auto scenario = stf::parse_scenario(text);
    REQUIRE(scenario.has_value());
    CHECK(scenario->source == "Measured by hand, 2026.");
    CHECK(scenario->framed == 2);
    const std::string written = stf::format_scenario(*scenario);
    CHECK(written.find("source = Measured by hand, 2026.\n") != std::string::npos);
    CHECK(written.find("framed = 2\n") != std::string::npos);
    const auto again = stf::parse_scenario(written);
    REQUIRE(again.has_value());
    CHECK(again->source == scenario->source);
    CHECK(again->framed == 2);

    // The built-in ones keep both through a file.
    for (const std::string_view key : {"alpha-centauri", "sgr-a-star", "earth-moon"}) {
        CAPTURE(key);
        const stf::Scenario built = *stf::make_scenario(key);
        const auto read = stf::parse_scenario(stf::format_scenario(built));
        REQUIRE(read.has_value());
        CHECK(read->source == built.source);
        CHECK(read->framed == built.framed);
        CHECK_FALSE(built.source.empty());
    }

    const auto error_of = [](const std::string& broken) {
        const auto result = stf::parse_scenario(broken);
        REQUIRE_FALSE(result.has_value());
        return result.error();
    };
    CHECK(error_of(with(two_bodies, "step = 120", "framed = 3")) == "framed = 3, but the scenario has 2 bodies");
    CHECK(error_of(with(two_bodies, "step = 120", "framed = two")) ==
          "line 5: framed needs a number of bodies, got 'two'");
    CHECK(error_of(with(two_bodies, "step = 120", "framed = -1")) ==
          "line 5: framed needs a number of bodies, got '-1'");
    CHECK(error_of(with(two_bodies, "step = 120", "framed = 1.5")) ==
          "line 5: framed needs a number of bodies, got '1.5'");
    // None at all, or as many as there are, is all of them.
    CHECK(stf::parse_scenario(with(two_bodies, "step = 120", "framed = 0"))->framed == 0);
    CHECK(stf::parse_scenario(with(two_bodies, "step = 120", "framed = 2"))->framed == 2);
}

namespace {

// A directory of its own for a test, removed when the test ends.
struct Scratch {
    std::filesystem::path directory;
    explicit Scratch(std::string_view name)
        : directory(std::filesystem::temp_directory_path() / (std::string("stf-test-") + std::string(name))) {
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
};

} // namespace

TEST_CASE("a scenario's text without a key is called custom", "[scenario][file]") {
    const auto unnamed = stf::parse_scenario("[body]\ngm = 1e20\nposition = 0 0 0\nvelocity = 0 0 0\n");
    REQUIRE(unnamed.has_value());
    CHECK(unnamed->key == "custom");
    CHECK(unnamed->name == "custom");
    const auto named = stf::parse_scenario("name = A star\n[body]\ngm = 1e20\nposition = 0 0 0\nvelocity = 0 0 0\n");
    REQUIRE(named.has_value());
    CHECK(named->key == "custom");
    CHECK(named->name == "A star");
}

TEST_CASE("scenarios are kept in files and read back from them", "[scenario][file][disk]") {
    const Scratch scratch("scenario-files");
    const stf::Scenario pulsars = *stf::make_scenario("double-pulsar");

    // Written into a directory that is not there yet, and read back to the same numbers.
    const std::filesystem::path file = scratch.directory / "kept" / "pulsars.stf";
    REQUIRE(stf::write_scenario_file(pulsars, file).has_value());
    const auto read = stf::read_scenario_file(file);
    REQUIRE(read.has_value());
    // Known by the name of its file: a file is not the built-in scenario it was saved from.
    CHECK(read->key == "pulsars");
    CHECK(read->name == pulsars.name);
    CHECK(read->gm == pulsars.gm);
    for (std::size_t i = 0; i < pulsars.state.size(); ++i) {
        CHECK(read->state.position[i] == pulsars.state.position[i]);
        CHECK(read->state.velocity[i] == pulsars.state.velocity[i]);
    }
    // Writing again replaces what was there.
    REQUIRE(stf::write_scenario_file(*stf::make_scenario("earth-moon"), file).has_value());
    const auto replaced = stf::read_scenario_file(file);
    REQUIRE(replaced.has_value());
    CHECK(replaced->key == "pulsars");
    CHECK(replaced->state.size() == 2);
    // Nor when the file is named as a built-in scenario is.
    const std::filesystem::path same_name = scratch.directory / "named" / "earth-moon.stf";
    REQUIRE(stf::write_scenario_file(*stf::make_scenario("earth-moon"), same_name).has_value());
    CHECK(stf::read_scenario_file(same_name)->key == "earth-moon-own");
    CHECK(stf::scenario_group(stf::read_scenario_file(same_name)->key).empty());

    // A file that does not say what its scenario is called: it is called after the file.
    const std::filesystem::path bare = scratch.directory / "two-stars.stf";
    std::ofstream(bare) << "[body]\ngm = 1e20\nposition = 0 0 0\nvelocity = 0 0 0\n"
                           "[body]\ngm = 1e20\nposition = 1e11 0 0\nvelocity = 0 3e4 0\n";
    const auto named = stf::read_scenario_file(bare);
    REQUIRE(named.has_value());
    CHECK(named->key == "two-stars");
    CHECK(named->name == "two-stars");
    CHECK(named->state.size() == 2);

    // What is wrong is said with the file and the line.
    const std::filesystem::path broken = scratch.directory / "broken.stf";
    std::ofstream(broken) << "name = Broken\n[body]\ngm = heavy\n";
    const auto refused = stf::read_scenario_file(broken);
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error() == broken.string() + ": line 3: gm needs a number that is not negative, got 'heavy'");
    const auto missing = stf::read_scenario_file(scratch.directory / "none.stf");
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "cannot read the scenario file '" + (scratch.directory / "none.stf").string() + "'");
    // A directory cannot be written as a file.
    const auto unwritable = stf::write_scenario_file(pulsars, scratch.directory / "kept");
    REQUIRE_FALSE(unwritable.has_value());
    CHECK(unwritable.error() == "cannot write the scenario file '" + (scratch.directory / "kept").string() + "'");

    // The scenario files of a directory, by name; other files and directories are not among them.
    std::ofstream(scratch.directory / "notes.txt") << "not a scenario\n";
    std::ofstream(scratch.directory / "alpha.stf") << "";
    std::filesystem::create_directories(scratch.directory / "folder.stf");
    const auto files = stf::scenario_files(scratch.directory);
    REQUIRE(files.size() == 3);
    CHECK(files[0].filename() == "alpha.stf");
    CHECK(files[1].filename() == "broken.stf");
    CHECK(files[2].filename() == "two-stars.stf");
    CHECK(stf::scenario_files(scratch.directory / "kept").size() == 1);
    CHECK(stf::scenario_files(scratch.directory / "nowhere").empty());
}

TEST_CASE("a scenario's file is named after it in plain letters", "[scenario][file][disk]") {
    CHECK(stf::scenario_file_stem("My pulsar, 2nd try") == "my-pulsar-2nd-try");
    CHECK(stf::scenario_file_stem("Earth and Moon (changed)") == "earth-and-moon-changed");
    CHECK(stf::scenario_file_stem("  --Sgr A*--  ") == "sgr-a");
    CHECK(stf::scenario_file_stem("../../etc/passwd") == "etc-passwd");
    CHECK(stf::scenario_file_stem("a") == "a");
    CHECK(stf::scenario_file_stem("Z9") == "z9");
    CHECK(stf::scenario_file_stem("") == "scenario");
    CHECK(stf::scenario_file_stem("***") == "scenario");
    CHECK(stf::scenario_file_stem("\xc3\x89toile") == "toile"); // letters beyond ASCII are left out
    CHECK(stf::scenario_file_ending == ".stf");
}

TEST_CASE("bodies at the same place, or keyed with a word for something else, are refused", "[scenario][file]") {
    const auto error_of = [](const std::string& text) {
        const auto result = stf::parse_scenario(text);
        REQUIRE_FALSE(result.has_value());
        return result.error();
    };
    // The pull between two bodies at the same place has no value, with mass or without.
    CHECK(error_of(with(two_bodies, "position = 1.0e11 -2.5e10 3", "position = 0 0 0")) ==
          "line 17: the body 'body-2' is at the same place as 'star'");
    CHECK(error_of(with(with(two_bodies, "position = 1.0e11 -2.5e10 3", "position = 0 0 0"), "gm = 4.0e14",
                        "gm = 0")) == "line 17: the body 'body-2' is at the same place as 'star'");
    // Words that name the centre of mass, or all the bodies, wherever a body can be named.
    CHECK(error_of(with(two_bodies, "key = star", "key = barycentre")) ==
          "line 7: 'barycentre' names the centre of mass of all of them, so a body needs another key");
    CHECK(error_of(with(two_bodies, "key = star", "key = barycenter")) ==
          "line 7: 'barycenter' names the centre of mass of all of them, so a body needs another key");
    CHECK(error_of(with(two_bodies, "key = star", "key = every")) ==
          "line 7: 'every' names all the bodies, so a body needs another key");
}

TEST_CASE("a black hole given no radius is as large as its horizon", "[scenario][file]") {
    const auto read =
        stf::parse_scenario(with(without(two_bodies, "radius = 5.0e8\n"), "kind = star", "kind = black-hole"));
    REQUIRE(read.has_value());
    CHECK(read->bodies[0].radius == stf::horizon_radius(1.0e20));
    CHECK(read->bodies[0].radius > 0.0);
    // A radius given is kept.
    const auto given = stf::parse_scenario(with(two_bodies, "kind = star", "kind = black-hole"));
    REQUIRE(given.has_value());
    CHECK(given->bodies[0].radius == 5.0e8);
}

TEST_CASE("a byte-order mark at the start is no part of a scenario's text", "[scenario][file]") {
    const auto read = stf::parse_scenario("\xEF\xBB\xBF" + std::string(two_bodies));
    REQUIRE(read.has_value());
    CHECK(read->key == "toy");
}

TEST_CASE("a step is suggested even for bodies at the same place", "[scenario][file]") {
    // Not zero, which would never get anywhere: the simulation refuses the first step instead.
    const std::array gm = {1.0e20, 1.0e20};
    stf::State state;
    state.add(Vec3(1.0, 2.0, 3.0), Vec3::Zero());
    state.add(Vec3(1.0, 2.0, 3.0), Vec3::Zero());
    CHECK(stf::suggest_step(gm, state) > 0.0);
    state.position.set(1, Vec3(1.0 + 1e-200, 2.0, 3.0)); // r^3 is below the smallest number
    CHECK(stf::suggest_step(gm, state) > 0.0);
}

TEST_CASE("the keys of bodies put in read back from the scenario's text as they are", "[scenario][file]") {
    Scenario scenario = *stf::make_scenario("earth-moon");
    const auto add = [&](std::string key, double x) {
        stf::BodyInfo body;
        body.key = std::move(key);
        body.kind = stf::BodyKind::spacecraft;
        return scenario.bodies[stf::add_body(scenario, body, {.position = Vec3(x, 0.0, 0.0), .velocity = Vec3::Zero()})]
            .key;
    };
    CHECK(add("moon#2", 1.0e9) == "moon 2"); // '#' would start a comment
    CHECK(add("moon 2", 2.0e9) == "moon 2-2");
    CHECK(add("  probe\n", 3.0e9) == "probe");
    CHECK(add("###", 4.0e9) == "body");
    CHECK(add("every", 5.0e9) == "every-2"); // the words for all the bodies and for their centre
    CHECK(add("barycentre", 6.0e9) == "barycentre-2");
    const auto read = stf::parse_scenario(stf::format_scenario(scenario));
    REQUIRE(read.has_value());
    REQUIRE(read->bodies.size() == scenario.bodies.size());
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        CHECK(read->bodies[i].key == scenario.bodies[i].key);
    }
}

TEST_CASE("only an ordinary file of a scenario's size is read", "[scenario][file][disk]") {
    const Scratch scratch("scenario-limits");
    // A directory (as a pipe or a device would be): not read at all, so nothing can wait on it.
    const auto directory = stf::read_scenario_file(scratch.directory);
    REQUIRE_FALSE(directory.has_value());
    CHECK_THAT(directory.error(), ContainsSubstring("is not a file that can be read as a scenario"));
    // A file larger than any scenario: refused before it is read (it is sparse, and costs no disk).
    const std::filesystem::path huge = scratch.directory / "huge.stf";
    std::ofstream(huge).put('#');
    std::filesystem::resize_file(huge, stf::scenario_file_limit + 1);
    const auto large = stf::read_scenario_file(huge);
    REQUIRE_FALSE(large.has_value());
    CHECK_THAT(large.error(), ContainsSubstring("a scenario file is at most 16 MB"));
}
