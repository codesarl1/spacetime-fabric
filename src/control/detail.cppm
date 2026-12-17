// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <nlohmann/json.hpp>

#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

module stf.control:detail;

import :types;

// What the parts of stf.control share among themselves and show to no one else: JSON as a
// type (the module's interface speaks text only, so that which JSON library is behind it is
// nobody else's business), the table of commands, and the rules arguments are held to.

namespace stf::control::detail {

// Objects keep the order their members were put in: what is listed reads in the order it
// was written in, and is the same text every time.
using Json = nlohmann::ordered_json;

// What a command throws when it cannot do what was asked: the reason, in a sentence.
struct Refused {
    std::string why;
};

// What is wrong with `value` by the rules of `schema`, or nothing. `where` is what the value
// is called in the message ("the arguments", then "depth", "fabric.depth", "points[3]").
//
// The rules are a part of JSON Schema, and nothing outside this part is used in the
// schemas of the commands (unsupported_in tells): type (one or a list of object, array,
// string, number, integer, boolean), enum, minimum, maximum, exclusiveMinimum, properties,
// required, additionalProperties (false), items, minItems, maxItems. title and description
// are for the reader.
[[nodiscard]] std::optional<std::string> wrong_with(const Json& value, const Json& schema, std::string_view where);

// The first thing in a schema that wrong_with does not hold values to, or nothing.
[[nodiscard]] std::optional<std::string> unsupported_in(const Json& schema, std::string_view where = "the schema");

// A command: what a list shows of it, and what it does. `run` is given arguments that
// `schema` (info.arguments, read once) has been held against, and gives back an object; it
// throws Refused if it cannot do what was asked.
struct Command {
    CommandInfo info;
    Json schema;
    std::function<Json(Host&, const Json&)> run;
};

// Every command, in the order they are listed in.
[[nodiscard]] const std::vector<Command>& table();
// The command of that name, if this host offers it.
[[nodiscard]] const Command* find(const Host& host, std::string_view name);
// Holds the arguments against the command's schema and runs it. Nothing is thrown.
[[nodiscard]] std::expected<Json, Failure> run(Host& host, const Command& command, const Json& arguments);

} // namespace stf::control::detail
