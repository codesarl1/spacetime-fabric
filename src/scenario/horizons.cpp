// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

module stf.scenario;

import stf.core;

namespace stf {

namespace {

constexpr std::string_view whitespace = " \t\r\n";

std::string_view trim(std::string_view text) {
    const std::size_t first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

// Removes and returns the first line of `text` (without its line ending).
std::string_view take_line(std::string_view& text) {
    const std::size_t end = text.find('\n');
    const std::string_view line = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    return line;
}

std::optional<double> parse_number(std::string_view text) {
    text = trim(text);
    if (text.starts_with('+')) {
        text.remove_prefix(1); // from_chars accepts a minus sign only
    }
    double value = 0.0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

// If `line` reads "<label> : <value>", returns the value.
std::optional<std::string_view> labelled_value(std::string_view line, std::string_view label) {
    if (!line.starts_with(label)) {
        return std::nullopt;
    }
    const std::string_view rest = trim(line.substr(label.size()));
    if (!rest.starts_with(':')) {
        return std::nullopt; // a longer label that begins with the same words
    }
    return trim(rest.substr(1));
}

// The parts of a line such as "Mars Barycenter (4)      {source: DE441}".
struct BodyReference {
    std::string_view name;
    int id = 0;
    std::string_view source;
};

std::optional<BodyReference> parse_body_reference(std::string_view value) {
    BodyReference result;
    const std::size_t brace = value.find('{');
    if (brace != std::string_view::npos) {
        std::string_view note = value.substr(brace + 1);
        note = note.substr(0, note.find('}'));
        constexpr std::string_view prefix = "source:";
        if (note.starts_with(prefix)) {
            result.source = trim(note.substr(prefix.size()));
        }
        value = trim(value.substr(0, brace));
    }

    // The id is in the last pair of parentheses; names may contain parentheses themselves.
    const std::size_t open = value.rfind('(');
    const std::size_t close = value.rfind(')');
    if (open == std::string_view::npos || close == std::string_view::npos || close < open) {
        return std::nullopt;
    }
    const std::string_view id_text = trim(value.substr(open + 1, close - open - 1));
    const auto [end, error] = std::from_chars(id_text.data(), id_text.data() + id_text.size(), result.id);
    if (error != std::errc{} || end != id_text.data() + id_text.size()) {
        return std::nullopt;
    }
    result.name = trim(value.substr(0, open));
    return result;
}

std::unexpected<std::string> failure(std::string message) {
    return std::unexpected("Horizons data: " + std::move(message));
}

} // namespace

const EphemerisRecord* EphemerisTable::at(double jd_tdb) const noexcept {
    constexpr double tolerance_days = 1.0e-8; // about a millisecond
    for (const EphemerisRecord& record : records) {
        if (std::abs(record.jd_tdb - jd_tdb) <= tolerance_days) {
            return &record;
        }
    }
    return nullptr;
}

std::expected<EphemerisTable, std::string> parse_horizons_vectors(std::string_view text) {
    constexpr double km = 1000.0;

    EphemerisTable table;
    std::optional<BodyReference> target;
    std::optional<BodyReference> center;
    std::optional<std::string_view> units;
    std::optional<std::string_view> output_type;
    std::optional<std::string_view> frame;
    bool time_is_tdb = false;

    enum class Section { header, data, done };
    Section section = Section::header;
    int line_number = 0;

    while (!text.empty() && section != Section::done) {
        const std::string_view line = trim(take_line(text));
        ++line_number;

        if (section == Section::header) {
            if (line == "$$SOE") {
                section = Section::data;
            } else if (const auto target_value = labelled_value(line, "Target body name")) {
                target = parse_body_reference(*target_value);
                if (!target) {
                    return failure(std::format("line {}: cannot read the target body from '{}'", line_number, line));
                }
            } else if (const auto center_value = labelled_value(line, "Center body name")) {
                center = parse_body_reference(*center_value);
                if (!center) {
                    return failure(std::format("line {}: cannot read the centre body from '{}'", line_number, line));
                }
            } else if (const auto units_value = labelled_value(line, "Output units")) {
                units = units_value;
            } else if (const auto type_value = labelled_value(line, "Output type")) {
                output_type = type_value;
            } else if (const auto frame_value = labelled_value(line, "Reference frame")) {
                frame = frame_value;
            } else if (line.starts_with("JDTDB,")) {
                time_is_tdb = true; // the column heading of the table
            }
            continue;
        }

        // Data section: "JDTDB, calendar date, X, Y, Z, VX, VY, VZ," per line.
        if (line == "$$EOE") {
            section = Section::done;
            continue;
        }
        if (line.empty()) {
            continue;
        }

        std::array<std::string_view, 8> fields;
        std::string_view rest = line;
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const std::size_t comma = rest.find(',');
            if (comma == std::string_view::npos && i + 1 < fields.size()) {
                return failure(std::format("line {}: expected 8 comma-separated fields", line_number));
            }
            fields[i] = rest.substr(0, comma);
            rest.remove_prefix(comma == std::string_view::npos ? rest.size() : comma + 1);
        }
        if (!trim(rest).empty()) {
            return failure(std::format("line {}: more than 8 fields; was a different table requested?", line_number));
        }

        std::array<double, 7> numbers{};
        constexpr std::array<std::size_t, 7> numeric_fields = {0, 2, 3, 4, 5, 6, 7};
        for (std::size_t i = 0; i < numbers.size(); ++i) {
            const std::optional<double> value = parse_number(fields[numeric_fields[i]]);
            if (!value) {
                return failure(
                    std::format("line {}: '{}' is not a number", line_number, trim(fields[numeric_fields[i]])));
            }
            numbers[i] = *value;
        }

        table.records.push_back({.jd_tdb = numbers[0],
                                 .position = Vec3(numbers[1], numbers[2], numbers[3]) * km,
                                 .velocity = Vec3(numbers[4], numbers[5], numbers[6]) * km});
    }

    // Everything the numbers depend on must be stated, and be what the project works in.
    if (section == Section::header) {
        return failure("no table found (missing the $$SOE marker)");
    }
    if (section == Section::data) {
        return failure("the table is cut short (missing the $$EOE marker)");
    }
    if (!target) {
        return failure("the target body is not stated");
    }
    if (!center) {
        return failure("the centre body is not stated");
    }
    if (center->id != 0) {
        return failure(std::format("positions are relative to '{}', not to the solar-system barycentre", center->name));
    }
    if (!units || *units != "KM-S") {
        return failure(std::format("units are '{}'; expected KM-S", units.value_or("not stated")));
    }
    if (!output_type || !output_type->starts_with("GEOMETRIC")) {
        return failure(std::format("states are '{}'; expected geometric states without corrections",
                                   output_type.value_or("not stated")));
    }
    if (!frame || *frame != "Ecliptic of J2000.0") {
        return failure(
            std::format("reference frame is '{}'; expected the ecliptic of J2000.0", frame.value_or("not stated")));
    }
    if (!time_is_tdb) {
        return failure("the time scale is not barycentric dynamical time (no JDTDB column)");
    }
    if (table.records.empty()) {
        return failure("the table is empty");
    }

    table.target_name = std::string(target->name);
    table.target_id = target->id;
    table.source = std::string(target->source);
    return table;
}

} // namespace stf
