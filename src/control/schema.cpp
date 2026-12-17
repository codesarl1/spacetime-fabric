// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>

module stf.control;

import :detail;

// The rules arguments are held to: see detail.cppm.

namespace stf::control::detail {

namespace {

constexpr std::array<std::string_view, 6> types = {"object", "array", "string", "number", "integer", "boolean"};

constexpr std::array<std::string_view, 14> keywords = {
    "type",       "enum",        "minimum",  "maximum",  "exclusiveMinimum",
    "properties", "required",    "items",    "minItems", "additionalProperties",
    "title",      "description", "maxItems", "default"};

bool is_a(const Json& value, std::string_view type) {
    if (type == "object") {
        return value.is_object();
    }
    if (type == "array") {
        return value.is_array();
    }
    if (type == "string") {
        return value.is_string();
    }
    if (type == "boolean") {
        return value.is_boolean();
    }
    if (type == "number") {
        return value.is_number();
    }
    if (type == "integer") {
        // 3.0 is a whole number too, as JSON Schema has it; one beyond what a double counts
        // exactly is not taken for one.
        if (value.is_number_integer()) {
            return true;
        }
        if (value.is_number_float()) {
            const double number = value.get<double>();
            return std::trunc(number) == number && std::abs(number) <= 9007199254740992.0;
        }
        return false;
    }
    return false;
}

// "a number", "a whole number or a text": for messages.
std::string in_words(std::string_view type) {
    if (type == "object") {
        return "an object";
    }
    if (type == "array") {
        return "a list";
    }
    if (type == "string") {
        return "a text";
    }
    if (type == "boolean") {
        return "true or false";
    }
    if (type == "integer") {
        return "a whole number";
    }
    return "a number";
}

std::string in_words(const Json& type) {
    if (type.is_string()) {
        return in_words(type.get<std::string_view>());
    }
    std::string result;
    for (std::size_t i = 0; i < type.size(); ++i) {
        if (i > 0) {
            result += i + 1 == type.size() ? " or " : ", ";
        }
        result += in_words(type[i].get<std::string_view>());
    }
    return result;
}

// What the arguments as a whole are called in messages; everything in them goes by its name.
constexpr std::string_view whole = "the arguments";

// "depth has", "the arguments have".
std::string said(std::string_view where, std::string_view of_one, std::string_view of_many) {
    return std::format("{} {}", where, where == whole ? of_many : of_one);
}

// A value as a message shows it: short.
std::string shown(const Json& value) {
    std::string text = value.dump();
    if (text.size() > 60) {
        text.resize(57);
        text += "...";
    }
    return text;
}

} // namespace

std::optional<std::string> wrong_with(const Json& value, const Json& schema, std::string_view where) {
    if (const auto type = schema.find("type"); type != schema.end()) {
        bool fits = false;
        if (type->is_string()) {
            fits = is_a(value, type->get<std::string_view>());
        } else {
            for (const Json& one : *type) {
                fits = fits || is_a(value, one.get<std::string_view>());
            }
        }
        if (!fits) {
            return std::format("{} to be {}; got {}", said(where, "has", "have"), in_words(*type), shown(value));
        }
    }
    if (const auto among = schema.find("enum"); among != schema.end()) {
        bool found = false;
        std::string choice;
        for (const Json& one : *among) {
            found = found || one == value;
            choice += std::format("{}{}", choice.empty() ? "" : ", ", one.dump());
        }
        if (!found) {
            return std::format("{} has to be one of {}; got {}", where, choice, shown(value));
        }
    }
    if (value.is_number()) {
        const double number = value.get<double>();
        if (const auto least = schema.find("minimum"); least != schema.end() && !(number >= least->get<double>())) {
            return std::format("{} has to be at least {}; got {}", where, least->dump(), shown(value));
        }
        if (const auto most = schema.find("maximum"); most != schema.end() && !(number <= most->get<double>())) {
            return std::format("{} has to be at most {}; got {}", where, most->dump(), shown(value));
        }
        if (const auto above = schema.find("exclusiveMinimum");
            above != schema.end() && !(number > above->get<double>())) {
            return std::format("{} has to be more than {}; got {}", where, above->dump(), shown(value));
        }
    }
    if (value.is_object()) {
        const auto properties = schema.find("properties");
        if (const auto required = schema.find("required"); required != schema.end()) {
            for (const Json& name : *required) {
                if (!value.contains(name.get<std::string_view>())) {
                    return std::format("{} '{}'", said(where, "needs", "need"), name.get<std::string_view>());
                }
            }
        }
        const auto others = schema.find("additionalProperties");
        const bool closed = others != schema.end() && others->is_boolean() && !others->get<bool>();
        for (const auto& [name, member] : value.items()) {
            const bool known = properties != schema.end() && properties->contains(name);
            if (!known) {
                if (closed) {
                    std::string choice;
                    if (properties != schema.end()) {
                        for (const auto& [one, unused] : properties->items()) {
                            choice += std::format("{}{}", choice.empty() ? "" : ", ", one);
                        }
                    }
                    return std::format("{} nothing called '{}'{}", said(where, "has", "have"), name,
                                       choice.empty() ? std::string(": nothing is taken")
                                                      : std::format(": what is taken is {}", choice));
                }
                continue;
            }
            const std::string inner = where == whole ? name : std::format("{}.{}", where, name);
            if (auto wrong = wrong_with(member, (*properties)[name], inner)) {
                return wrong;
            }
        }
    }
    if (value.is_array()) {
        if (const auto least = schema.find("minItems");
            least != schema.end() && value.size() < least->get<std::size_t>()) {
            return std::format("{} has to have at least {} in it; it has {}", where, least->get<std::size_t>(),
                               value.size());
        }
        if (const auto most = schema.find("maxItems");
            most != schema.end() && value.size() > most->get<std::size_t>()) {
            return std::format("{} has to have at most {} in it; it has {}", where, most->get<std::size_t>(),
                               value.size());
        }
        if (const auto items = schema.find("items"); items != schema.end()) {
            for (std::size_t i = 0; i < value.size(); ++i) {
                if (auto wrong = wrong_with(value[i], *items, std::format("{}[{}]", where, i))) {
                    return wrong;
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> unsupported_in(const Json& schema, std::string_view where) {
    if (!schema.is_object()) {
        return std::format("{} is not an object", where);
    }
    for (const auto& [keyword, rule] : schema.items()) {
        bool known = false;
        for (const std::string_view one : keywords) {
            known = known || keyword == one;
        }
        if (!known) {
            return std::format("{} uses '{}', which nothing is held to", where, keyword);
        }
    }
    if (const auto type = schema.find("type"); type != schema.end()) {
        const auto is_type = [](const Json& one) {
            if (!one.is_string()) {
                return false;
            }
            for (const std::string_view known : types) {
                if (one.get<std::string_view>() == known) {
                    return true;
                }
            }
            return false;
        };
        bool fine = is_type(*type);
        if (type->is_array() && !type->empty()) {
            fine = true;
            for (const Json& one : *type) {
                fine = fine && is_type(one);
            }
        }
        if (!fine) {
            return std::format("{} has a type that is none: {}", where, type->dump());
        }
    }
    if (const auto others = schema.find("additionalProperties"); others != schema.end() && !others->is_boolean()) {
        return std::format("{} says what else an object may hold other than by true or false", where);
    }
    for (const std::string_view number : {"minimum", "maximum", "exclusiveMinimum"}) {
        if (const auto rule = schema.find(number); rule != schema.end() && !rule->is_number()) {
            return std::format("{} has a {} that is no number", where, number);
        }
    }
    for (const std::string_view count : {"minItems", "maxItems"}) {
        if (const auto rule = schema.find(count); rule != schema.end() && !rule->is_number_unsigned()) {
            return std::format("{} has a {} that is no count", where, count);
        }
    }
    if (const auto among = schema.find("enum"); among != schema.end() && (!among->is_array() || among->empty())) {
        return std::format("{} has an enum that lists nothing", where);
    }
    if (const auto required = schema.find("required"); required != schema.end()) {
        const auto properties = schema.find("properties");
        if (!required->is_array()) {
            return std::format("{} has a 'required' that is no list", where);
        }
        for (const Json& name : *required) {
            if (!name.is_string() || properties == schema.end() ||
                !properties->contains(name.get<std::string_view>())) {
                return std::format("{} requires {}, which it does not describe", where, name.dump());
            }
        }
    }
    if (const auto properties = schema.find("properties"); properties != schema.end()) {
        if (!properties->is_object()) {
            return std::format("{} has 'properties' that are no object", where);
        }
        for (const auto& [name, inner] : properties->items()) {
            if (auto wrong = unsupported_in(inner, std::format("{}.{}", where, name))) {
                return wrong;
            }
        }
    }
    if (const auto items = schema.find("items"); items != schema.end()) {
        if (auto wrong = unsupported_in(*items, std::format("{}[]", where))) {
            return wrong;
        }
    }
    return std::nullopt;
}

} // namespace stf::control::detail

namespace stf::control {

std::optional<std::string> wrong_with_arguments(std::string_view arguments, std::string_view schema) {
    const detail::Json rules = detail::Json::parse(schema, nullptr, false);
    if (rules.is_discarded()) {
        return "the schema is not JSON";
    }
    if (auto unsupported = detail::unsupported_in(rules)) {
        return unsupported;
    }
    const detail::Json given = detail::Json::parse(arguments, nullptr, false);
    if (given.is_discarded()) {
        return "the arguments are not JSON";
    }
    return detail::wrong_with(given, rules, "the arguments");
}

} // namespace stf::control
