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
#include <charconv>
#include <cmath>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

module stf.scenario;

import stf.core;
import stf.dynamics;

// Scenarios as text: what is saved when a scenario of the user's own is kept.
//
//   # anything after a hash sign is a comment
//   scenario = moon-faster            (its key: letters, digits and hyphens)
//   name = Earth and Moon, changed
//   description = ...
//   epoch = 2451545                   (Julian date, TDB)
//   step = 3600                       (seconds)
//   source = ...                      (where the numbers come from; may be left out)
//   framed = 2                        (the first view takes in the first two bodies only; may be left out: all)
//
//   [body]
//   key = earth
//   name = Earth
//   kind = ordinary                   (or star, white-dwarf, neutron-star, black-hole, spacecraft)
//   gm = 398600435507022.62           (m^3/s^2)
//   radius = 6371008.4                (m)
//   color = 0.27 0.52 0.95            (red, green and blue, 0 to 1)
//   position = x y z                  (m)
//   velocity = x y z                  (m/s)
//   figure = 6378136.6 0.00108262539 -2.53241e-06    (the field of its shape, may be left out: the
//                                     reference radius in m, then the zonal harmonics J2, J3, ...)
//   pole = earth                      (the axis of that field: 'earth' for the Earth's as it turns,
//                                     or x y z, a fixed direction; the z axis if left out)
//
// Numbers are written with as many digits as it takes to read them back unchanged.

namespace stf {

namespace {

constexpr std::array<std::pair<BodyKind, std::string_view>, 6> kinds = {{
    {BodyKind::ordinary, "ordinary"},
    {BodyKind::star, "star"},
    {BodyKind::white_dwarf, "white-dwarf"},
    {BodyKind::neutron_star, "neutron-star"},
    {BodyKind::black_hole, "black-hole"},
    {BodyKind::spacecraft, "spacecraft"},
}};

std::string_view trimmed(std::string_view text) {
    constexpr std::string_view blank = " \t\r";
    const std::size_t first = text.find_first_not_of(blank);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(blank) - first + 1);
}

template <typename Number>
std::optional<Number> number(std::string_view text) {
    Number value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    if constexpr (std::is_floating_point_v<Number>) {
        if (!std::isfinite(value)) {
            return std::nullopt; // "inf", "nan", and numbers too large for a double
        }
    }
    return value;
}

// Three numbers separated by blanks.
template <typename Number>
std::optional<std::array<Number, 3>> three(std::string_view text) {
    std::array<Number, 3> values{};
    for (Number& value : values) {
        text = trimmed(text);
        const std::size_t end = text.find_first_of(" \t");
        const auto parsed = number<Number>(text.substr(0, end));
        if (!parsed) {
            return std::nullopt;
        }
        value = *parsed;
        text = end == std::string_view::npos ? std::string_view() : text.substr(end);
    }
    if (!trimmed(text).empty()) {
        return std::nullopt;
    }
    return values;
}

// Any number of numbers separated by blanks.
std::optional<std::vector<double>> numbers(std::string_view text) {
    std::vector<double> values;
    text = trimmed(text);
    while (!text.empty()) {
        const std::size_t end = text.find_first_of(" \t");
        const auto parsed = number<double>(text.substr(0, end));
        if (!parsed) {
            return std::nullopt;
        }
        values.push_back(*parsed);
        text = end == std::string_view::npos ? std::string_view() : trimmed(text.substr(end));
    }
    return values;
}

// One line of text: no line breaks, and no hash sign, which would end it when read back.
std::string on_one_line(std::string_view text) {
    std::string line(text);
    for (char& character : line) {
        if (character == '\n' || character == '\r' || character == '#') {
            character = ' ';
        }
    }
    return std::string(trimmed(line));
}

} // namespace

std::string format_scenario(const Scenario& scenario) {
    std::string text = "# Spacetime Fabric scenario. SI units: metres, seconds; gm is G times the mass.\n";
    text += std::format("scenario = {}\n", on_one_line(scenario.key));
    text += std::format("name = {}\n", on_one_line(scenario.name));
    text += std::format("description = {}\n", on_one_line(scenario.description));
    text += std::format("epoch = {}\n", scenario.epoch_jd_tdb);
    text += std::format("step = {}\n", scenario.suggested_step);
    if (!scenario.source.empty()) {
        text += std::format("source = {}\n", on_one_line(scenario.source));
    }
    if (scenario.framed > 0) {
        text += std::format("framed = {}\n", scenario.framed);
    }
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        const BodyInfo& body = scenario.bodies[i];
        const Vec3 position = scenario.state.position[i];
        const Vec3 velocity = scenario.state.velocity[i];
        std::string_view kind = kinds.front().second;
        for (const auto& [value, word] : kinds) {
            if (value == body.kind) {
                kind = word;
            }
        }
        text += "\n[body]\n";
        text += std::format("key = {}\n", on_one_line(body.key));
        text += std::format("name = {}\n", on_one_line(body.name));
        text += std::format("kind = {}\n", kind);
        text += std::format("gm = {}\n", scenario.gm[i]);
        text += std::format("radius = {}\n", body.radius);
        text += std::format("color = {} {} {}\n", body.color[0], body.color[1], body.color[2]);
        text += std::format("position = {} {} {}\n", position.x(), position.y(), position.z());
        text += std::format("velocity = {} {} {}\n", velocity.x(), velocity.y(), velocity.z());
        if (!body.figure.empty()) {
            text += std::format("figure = {}", body.figure.radius);
            for (const double coefficient : body.figure.zonal) {
                text += std::format(" {}", coefficient);
            }
            text += '\n';
            if (body.figure.pole_model == PoleModel::earth) {
                text += "pole = earth\n";
            } else {
                const Vec3 pole = body.figure.pole;
                text += std::format("pole = {} {} {}\n", pole.x(), pole.y(), pole.z());
            }
        }
    }
    return text;
}

namespace {

// The scenario a text describes, with the key `unnamed` if the text gives it none.
std::expected<Scenario, std::string> parse(std::string_view text, std::string_view unnamed) {
    // A byte-order mark, which some editors put at the start of a file of UTF-8, is no text.
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
    }
    Scenario scenario;
    scenario.suggested_step = 0.0;
    bool in_body = false;
    bool has_epoch = false;
    // What the body being read has been given, to say what is missing when it ends.
    struct Given {
        bool gm = false;
        bool position = false;
        bool velocity = false;
    } given;
    Vec3 position = Vec3::Zero();
    Vec3 velocity = Vec3::Zero();
    int body_line = 0;

    const auto finish_body = [&]() -> std::optional<std::string> {
        if (!in_body) {
            return std::nullopt;
        }
        BodyInfo& body = scenario.bodies.back();
        for (const auto& [has, what] : {std::pair{given.gm, "gm"}, std::pair{given.position, "position"},
                                        std::pair{given.velocity, "velocity"}}) {
            if (!has) {
                return std::format("line {}: the body has no {}", body_line, what);
            }
        }
        if (body.key.empty()) {
            body.key = std::format("body-{}", scenario.bodies.size());
        }
        if (body.name.empty()) {
            body.name = body.key;
        }
        if (reserved_body_key(body.key)) {
            return std::format("line {}: '{}' names {}, so a body needs another key", body_line, body.key,
                               body.key == "every" ? "all the bodies" : "the centre of mass of all of them");
        }
        if (body.kind == BodyKind::black_hole && body.radius == 0.0) {
            body.radius = horizon_radius(body.gm); // a black hole's size is its horizon
        }
        for (std::size_t other = 0; other + 1 < scenario.bodies.size(); ++other) {
            if (scenario.bodies[other].key == body.key) {
                return std::format("line {}: there are two bodies with the key '{}'", body_line, body.key);
            }
            if (scenario.state.position[other] == position) {
                return std::format("line {}: the body '{}' is at the same place as '{}'", body_line, body.key,
                                   scenario.bodies[other].key);
            }
        }
        scenario.gm.push_back(body.gm);
        scenario.state.add(position, velocity);
        return std::nullopt;
    };

    int line_number = 0;
    while (!text.empty()) {
        ++line_number;
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        line = trimmed(line.substr(0, line.find('#')));
        if (line.empty()) {
            continue;
        }
        if (line == "[body]") {
            if (auto wrong = finish_body()) {
                return std::unexpected(*wrong);
            }
            scenario.bodies.emplace_back();
            scenario.bodies.back().color = {0.8F, 0.8F, 0.8F};
            in_body = true;
            given = {};
            body_line = line_number;
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            return std::unexpected(
                std::format("line {}: expected 'name = value' or '[body]', got '{}'", line_number, line));
        }
        const std::string_view name = trimmed(line.substr(0, equals));
        const std::string_view value = trimmed(line.substr(equals + 1));
        const auto not_a = [&](std::string_view what) {
            return std::unexpected(std::format("line {}: {} needs {}, got '{}'", line_number, name, what, value));
        };

        if (!in_body) {
            if (name == "scenario") {
                scenario.key = std::string(value);
            } else if (name == "name") {
                scenario.name = std::string(value);
            } else if (name == "description") {
                scenario.description = std::string(value);
            } else if (name == "epoch") {
                const auto epoch = number<double>(value);
                if (!epoch) {
                    return not_a("a Julian date");
                }
                scenario.epoch_jd_tdb = *epoch;
                has_epoch = true;
            } else if (name == "step") {
                const auto step = number<double>(value);
                if (!step || !(*step > 0.0)) {
                    return not_a("a positive number of seconds");
                }
                scenario.suggested_step = *step;
            } else if (name == "source") {
                scenario.source = std::string(value);
            } else if (name == "framed") {
                const auto framed = number<std::size_t>(value);
                if (!framed) {
                    return not_a("a number of bodies");
                }
                scenario.framed = *framed;
            } else {
                return std::unexpected(std::format("line {}: a scenario has no '{}'", line_number, name));
            }
            continue;
        }

        BodyInfo& body = scenario.bodies.back();
        if (name == "key") {
            body.key = std::string(value);
        } else if (name == "name") {
            body.name = std::string(value);
        } else if (name == "kind") {
            bool known = false;
            for (const auto& [kind, word] : kinds) {
                if (word == value) {
                    body.kind = kind;
                    known = true;
                }
            }
            if (!known) {
                return not_a("ordinary, star, white-dwarf, neutron-star, black-hole or spacecraft");
            }
        } else if (name == "gm") {
            const auto gm = number<double>(value);
            if (!gm || !(*gm >= 0.0)) {
                return not_a("a number that is not negative");
            }
            body.gm = *gm;
            given.gm = true;
        } else if (name == "radius") {
            const auto radius = number<double>(value);
            if (!radius || !(*radius >= 0.0)) {
                return not_a("a number that is not negative");
            }
            body.radius = *radius;
        } else if (name == "color") {
            const auto color = three<float>(value);
            if (!color || std::ranges::any_of(*color, [](float part) { return part < 0.0F || part > 1.0F; })) {
                return not_a("three numbers from 0 to 1");
            }
            body.color = *color;
        } else if (name == "position" || name == "velocity") {
            const auto vector = three<double>(value);
            if (!vector) {
                return not_a("three numbers");
            }
            (name == "position" ? position : velocity) = Vec3((*vector)[0], (*vector)[1], (*vector)[2]);
            (name == "position" ? given.position : given.velocity) = true;
        } else if (name == "figure") {
            const auto values = numbers(value);
            if (!values || values->size() < 2 || !((*values)[0] > 0.0)) {
                return not_a("a radius above zero and at least one zonal harmonic");
            }
            body.figure.radius = values->front();
            body.figure.zonal.assign(values->begin() + 1, values->end());
        } else if (name == "pole") {
            if (value == "earth") {
                body.figure.pole_model = PoleModel::earth;
            } else {
                const auto pole = three<double>(value);
                const Vec3 axis = pole ? Vec3((*pole)[0], (*pole)[1], (*pole)[2]) : Vec3::Zero();
                if (!(axis.norm() > 0.0)) {
                    return not_a("'earth' or three numbers, not all zero");
                }
                body.figure.pole_model = PoleModel::fixed;
                body.figure.pole = axis; // as written: it is made a unit vector where it is used
            }
        } else {
            return std::unexpected(std::format("line {}: a body has no '{}'", line_number, name));
        }
    }
    if (auto wrong = finish_body()) {
        return std::unexpected(*wrong);
    }
    if (scenario.bodies.empty()) {
        return std::unexpected("the scenario has no body");
    }
    if (scenario.framed > scenario.bodies.size()) {
        return std::unexpected(std::format("framed = {}, but the scenario has {} bod{}", scenario.framed,
                                           scenario.bodies.size(), scenario.bodies.size() == 1 ? "y" : "ies"));
    }
    if (!has_epoch) {
        scenario.epoch_jd_tdb = epochs::j2000;
    }
    if (scenario.key.empty()) {
        scenario.key = std::string(unnamed);
    }
    if (scenario.name.empty()) {
        scenario.name = scenario.key;
    }
    if (!(scenario.suggested_step > 0.0)) {
        scenario.suggested_step = suggest_step(scenario.gm, scenario.state);
    }
    return scenario;
}

} // namespace

std::expected<Scenario, std::string> parse_scenario(std::string_view text) {
    return parse(text, "custom");
}

std::expected<Scenario, std::string> read_scenario_file(const std::filesystem::path& file) {
    // Not a pipe or a device, which could keep the reader waiting or fill the memory.
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::status(file, error);
    if (!std::filesystem::exists(status)) {
        return std::unexpected(std::format("cannot read the scenario file '{}'", file.string()));
    }
    if (!std::filesystem::is_regular_file(status)) {
        return std::unexpected(std::format("'{}' is not a file that can be read as a scenario", file.string()));
    }
    if (const std::uintmax_t size = std::filesystem::file_size(file, error); !error && size > scenario_file_limit) {
        return std::unexpected(std::format("'{}' is {} MB; a scenario file is at most {} MB", file.string(),
                                           size >> 20U, scenario_file_limit >> 20U));
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return std::unexpected(std::format("cannot read the scenario file '{}'", file.string()));
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const std::string stem = file.stem().string();
    auto scenario = parse(text, stem.empty() ? std::string("custom") : stem);
    if (!scenario) {
        return std::unexpected(std::format("{}: {}", file.string(), scenario.error()));
    }
    return scenario;
}

std::expected<void, std::string> write_scenario_file(const Scenario& scenario, const std::filesystem::path& file) {
    std::error_code error;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), error);
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!scenario_group(scenario.key).empty()) {
        // A file is not a built-in scenario, whatever it was saved from: it is known by the
        // name of the file instead ("-own" added if that is a built-in key too).
        Scenario own = scenario;
        own.key = scenario_file_stem(file.stem().string());
        if (!scenario_group(own.key).empty()) {
            own.key += "-own";
        }
        out << format_scenario(own);
    } else {
        out << format_scenario(scenario);
    }
    out.close();
    if (error || !out) {
        return std::unexpected(std::format("cannot write the scenario file '{}'", file.string()));
    }
    return {};
}

std::vector<std::filesystem::path> scenario_files(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator entry(directory, error), end; !error && entry != end;
         entry.increment(error)) {
        std::error_code unreadable;
        if (entry->is_regular_file(unreadable) && entry->path().extension() == scenario_file_ending) {
            files.push_back(entry->path());
        }
    }
    std::ranges::sort(files);
    return files;
}

std::string scenario_file_stem(std::string_view name) {
    std::string stem;
    for (const char character : name) {
        const bool letter = character >= 'a' && character <= 'z';
        const bool capital = character >= 'A' && character <= 'Z';
        const bool digit = character >= '0' && character <= '9';
        if (letter || digit) {
            stem += character;
        } else if (capital) {
            stem += static_cast<char>(character - 'A' + 'a');
        } else if (!stem.empty() && stem.back() != '-') {
            stem += '-';
        }
    }
    while (!stem.empty() && stem.back() == '-') {
        stem.pop_back();
    }
    return stem.empty() ? std::string("scenario") : stem;
}

} // namespace stf
