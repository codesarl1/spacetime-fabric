// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <exception>
#include <format>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>

module stf.control;

import :detail;
import stf.core;

// Messages: JSON-RPC 2.0, and the Model Context Protocol on top of it.
//
// MCP comes in two kinds. Up to its revision 2025-11-25 a client first shakes hands
// (`initialize`) and the two agree on a revision for the connection. From 2026-07-28 there
// is no handshake: every request says in its `_meta` which revision it is in, and
// `server/discover` tells a client what a server speaks. A request is taken for the newer
// kind if its `_meta` names a revision, and for the older kind if not; both are answered.

namespace stf::control {

namespace {

using detail::Json;

// The revisions spoken, the newest first. The first is the one without a handshake; the
// others differ in nothing that is used here. (2025-03-26 is not among them: it has servers
// take lists of messages, which this one does not.)
constexpr std::array<std::string_view, 3> revisions = {"2026-07-28", "2025-11-25", "2025-06-18"};
constexpr std::string_view without_handshake = revisions[0];
constexpr std::string_view newest_with_handshake = revisions[1];

constexpr std::string_view version_key = "io.modelcontextprotocol/protocolVersion";
constexpr std::string_view capabilities_key = "io.modelcontextprotocol/clientCapabilities";
constexpr std::string_view server_key = "io.modelcontextprotocol/serverInfo";

// JSON-RPC's own codes, MCP's, and ours for a command that could not do what was asked
// (outside the range JSON-RPC keeps for itself, as MCP asks of new codes).
constexpr int parse_error = -32700;
constexpr int invalid_request = -32600;
constexpr int method_not_found = -32601;
constexpr int invalid_params = -32602;
constexpr int internal_error = -32603;
constexpr int unsupported_version = -32022;
constexpr int refused = 1;

// How long a client may keep a list of the tools [ms]: they do not change while the
// program runs.
constexpr int list_keeps_for = 3'600'000;

constexpr std::string_view instructions =
    "Spacetime Fabric simulates bodies moving under gravity (Newton's law, or general relativity at first "
    "post-Newtonian order) and shows the gravitational field around them as a sheet, a lattice or shells. "
    "Everything is in SI units: metres, seconds, metres per second; a mass is given as GM in m^3/s^2. "
    "A body is named by its number in the list of bodies (from 0) or by its key, such as \"earth\". "
    "Start with scenarios_list and scenario_load, look with state and picture_describe, and change the "
    "system with the body_ commands; scenario_revert undoes those changes.";

std::string text_of(const Json& value) {
    // Text that is not UTF-8 (a name read from a file, say) is written with a mark in place
    // of what cannot be read, and not refused.
    return value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

Json server_info() {
    return {{"name", "spacetime-fabric"}, {"title", "Spacetime Fabric"}, {"version", std::string(stf::version())}};
}

Json error_reply(const Json& id, int code, std::string message, Json data = nullptr) {
    Json error = {{"code", code}, {"message", std::move(message)}};
    if (!data.is_null()) {
        error["data"] = std::move(data);
    }
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", std::move(error)}};
}

Json result_reply(const Json& id, Json result) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
}

// A tool as MCP lists it.
Json tool_of(const CommandInfo& info, const Json& schema) {
    return {{"name", info.name},
            {"title", info.title},
            {"description", info.description},
            {"inputSchema", schema},
            {"annotations",
             {{"title", info.title},
              {"readOnlyHint", !info.changes},
              {"destructiveHint", info.writes_files},
              {"openWorldHint", false}}}};
}

// How deep the lists and objects of a message may be inside one another. Nothing that is
// taken here is deeper than a handful; a message made a hundred thousand deep is read
// without harm but cannot be copied or written without using up the stack.
constexpr std::size_t deepest = 64;

// Whether a message's lists and objects are inside one another more than `deepest` times.
// (Brackets inside texts do not count.)
bool too_deep(std::string_view message) {
    std::size_t depth = 0;
    bool in_text = false;
    for (std::size_t i = 0; i < message.size(); ++i) {
        const char c = message[i];
        if (in_text) {
            if (c == '\\') {
                ++i; // whatever follows is part of the text
            } else if (c == '"') {
                in_text = false;
            }
        } else if (c == '"') {
            in_text = true;
        } else if (c == '[' || c == '{') {
            if (++depth > deepest) {
                return true;
            }
        } else if ((c == ']' || c == '}') && depth > 0) {
            --depth;
        }
    }
    return false;
}

// What a request of the kind without a handshake has to carry, or what is wrong with it.
std::optional<Json> wrong_with_meta(const Json& id, const Json& meta) {
    const Json& asked = meta[version_key];
    if (!asked.is_string() || asked.get<std::string_view>() != without_handshake) {
        return error_reply(id, unsupported_version, "Unsupported protocol version",
                           {{"supported", revisions}, {"requested", asked}});
    }
    if (const auto capabilities = meta.find(capabilities_key);
        capabilities == meta.end() || !capabilities->is_object()) {
        return error_reply(id, invalid_params,
                           std::format("the request's _meta has to carry {}, an object", capabilities_key));
    }
    return std::nullopt;
}

} // namespace

std::span<const std::string_view> mcp_revisions() {
    return revisions;
}

struct Server::State {
    Host* host = nullptr;

    // The answer to a request: `id` is what it is to be sent back under.
    Json dispatch(const Json& id, std::string_view method, const Json& params) {
        const auto meta = params.find("_meta");
        const bool newer = meta != params.end() && meta->is_object() && meta->contains(version_key);
        if (newer) {
            if (auto wrong = wrong_with_meta(id, *meta)) {
                return std::move(*wrong);
            }
        }
        // What MCP's results carry in the kind without a handshake.
        const auto finished = [&](Json result) {
            if (newer) {
                result["resultType"] = "complete";
                result["_meta"] = {{server_key, server_info()}};
            }
            return result_reply(id, std::move(result));
        };

        if (method == "server/discover") {
            if (!newer) {
                return error_reply(id, invalid_params,
                                   std::format("server/discover needs {} in the request's _meta", version_key));
            }
            Json result = {{"supportedVersions", revisions},
                           {"capabilities", {{"tools", Json::object()}}},
                           {"instructions", instructions},
                           {"ttlMs", list_keeps_for},
                           {"cacheScope", "public"}};
            return finished(std::move(result));
        }
        if (method == "initialize") {
            const auto asked = params.find("protocolVersion");
            if (asked == params.end() || !asked->is_string()) {
                return error_reply(id, invalid_params, "initialize needs protocolVersion, a text");
            }
            // The revision asked for if it is one with a handshake that is spoken here;
            // otherwise the newest of those, for the client to take or leave.
            std::string_view agreed = newest_with_handshake;
            for (const std::string_view revision : std::span(revisions).subspan(1)) {
                if (asked->get<std::string_view>() == revision) {
                    agreed = revision;
                }
            }
            return result_reply(id, {{"protocolVersion", agreed},
                                     {"capabilities", {{"tools", Json::object()}}},
                                     {"serverInfo", server_info()},
                                     {"instructions", instructions}});
        }
        if (method == "ping" && !newer) { // (gone from the kind without a handshake)
            return result_reply(id, Json::object());
        }
        if (method == "tools/list") {
            if (params.contains("cursor")) {
                return error_reply(id, invalid_params, "there is no such page: the tools are listed in one");
            }
            Json tools = Json::array();
            for (const detail::Command& command : detail::table()) {
                if (offered(*host, command.info)) {
                    tools.push_back(tool_of(command.info, command.schema));
                }
            }
            Json result = {{"tools", std::move(tools)}};
            if (newer) {
                result["ttlMs"] = list_keeps_for;
                result["cacheScope"] = "public";
            }
            return finished(std::move(result));
        }
        if (method == "tools/call") {
            const auto name = params.find("name");
            if (name == params.end() || !name->is_string()) {
                return error_reply(id, invalid_params, "tools/call needs name, a text");
            }
            const auto given = params.find("arguments");
            if (given != params.end() && !given->is_object()) {
                return error_reply(id, invalid_params, "the arguments of tools/call have to be an object");
            }
            const detail::Command* command = detail::find(*host, name->get<std::string_view>());
            if (command == nullptr) {
                return error_reply(id, invalid_params, std::format("Unknown tool: {}", name->get<std::string_view>()));
            }
            const auto done = detail::run(*host, *command, given != params.end() ? *given : Json::object());
            if (!done) {
                // For the one who called to read and try again: a result, not an error of
                // the protocol.
                return finished({{"content", Json::array({{{"type", "text"}, {"text", done.error().message}}})},
                                 {"isError", true}});
            }
            return finished({{"content", Json::array({{{"type", "text"}, {"text", text_of(*done)}}})},
                             {"structuredContent", *done},
                             {"isError", false}});
        }
        if (method == "commands") {
            Json list = Json::array();
            for (const detail::Command& command : detail::table()) {
                if (offered(*host, command.info)) {
                    list.push_back({{"name", command.info.name},
                                    {"title", command.info.title},
                                    {"description", command.info.description},
                                    {"arguments", command.schema},
                                    {"changes", command.info.changes}});
                }
            }
            return result_reply(id, {{"commands", std::move(list)}});
        }
        // A command by its own name.
        if (const detail::Command* command = detail::find(*host, method)) {
            Json arguments = params;
            arguments.erase("_meta");
            const auto done = detail::run(*host, *command, arguments);
            if (!done) {
                return error_reply(id, done.error().kind == Failure::Kind::bad_arguments ? invalid_params : refused,
                                   done.error().message);
            }
            return result_reply(id, *done);
        }
        return error_reply(id, method_not_found, std::format("there is no method '{}'", method));
    }
};

Server::Server(Host& host) : state_(std::make_unique<State>()) {
    state_->host = &host;
}

Server::~Server() = default;

std::optional<std::string> Server::answer(std::string_view message) {
    // What an answer goes back under, once that is known: null until then, as JSON-RPC has it.
    Json name = nullptr;
    bool notification = false; // nothing goes back, whatever comes of it
    try {
        if (too_deep(message)) {
            return text_of(error_reply(
                nullptr, invalid_request,
                std::format("lists and objects more than {} deep inside one another are not taken", deepest)));
        }
        const Json request = Json::parse(message, nullptr, false);
        if (request.is_discarded()) {
            return text_of(error_reply(nullptr, parse_error, "that is not JSON"));
        }
        if (request.is_array()) {
            return text_of(error_reply(nullptr, invalid_request, "one message at a time: lists of them are not taken"));
        }
        if (!request.is_object()) {
            return text_of(error_reply(nullptr, invalid_request, "a message is an object"));
        }
        const auto method = request.find("method");
        if (method == request.end()) {
            // An answer to something (nothing is asked from here, so to nothing): not answered.
            if (request.contains("result") || request.contains("error")) {
                return std::nullopt;
            }
            // Under its id, if it has one that can be read (JSON-RPC 2.0, section 5).
            const auto id = request.find("id");
            const Json answer_to =
                id != request.end() && (id->is_string() || id->is_number_integer()) ? *id : Json(nullptr);
            return text_of(error_reply(answer_to, invalid_request, "a message needs a method"));
        }
        const auto id = request.find("id");
        const bool asked = id != request.end();
        if (asked && !id->is_string() && !id->is_number_integer()) {
            return text_of(error_reply(nullptr, invalid_request, "an id is a text or a whole number"));
        }
        const Json none = nullptr;
        if (asked) {
            name = *id;
        }
        const auto version = request.find("jsonrpc");
        if (version == request.end() || !version->is_string() || version->get<std::string_view>() != "2.0") {
            return asked ? std::optional(
                               text_of(error_reply(name, invalid_request, "a message says \"jsonrpc\": \"2.0\"")))
                         : std::nullopt;
        }
        if (!method->is_string()) {
            return asked ? std::optional(text_of(error_reply(name, invalid_request, "a method is a text")))
                         : std::nullopt;
        }
        const Json empty = Json::object();
        const auto given = request.find("params");
        if (given != request.end() && !given->is_object()) {
            return asked ? std::optional(text_of(error_reply(name, invalid_params, "params have to be an object")))
                         : std::nullopt;
        }
        const Json& params = given != request.end() ? *given : empty;
        const std::string_view called = method->get<std::string_view>();
        if (!asked) {
            notification = true;
            // A notification: nothing is sent back, whatever comes of it. Those of the
            // protocol (notifications/initialized, notifications/cancelled) need nothing done.
            if (!called.starts_with("notifications/")) {
                static_cast<void>(state_->dispatch(none, called, params));
            }
            return std::nullopt;
        }
        return text_of(state_->dispatch(name, called, params));
    } catch (const std::exception& error) {
        return notification ? std::nullopt : std::optional(text_of(error_reply(name, internal_error, error.what())));
    } catch (...) {
        return notification ? std::nullopt
                            : std::optional(text_of(
                                  error_reply(name, internal_error, "something went wrong that has no description")));
    }
}

std::size_t serve_lines(Server& server, std::istream& in, std::ostream& out) {
    std::size_t read = 0;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.find_first_not_of(" \t") == std::string::npos) {
            continue;
        }
        ++read;
        if (const std::optional<std::string> answer = server.answer(line)) {
            // An answer is one line: JSON written without line breaks has none in it.
            out << *answer << '\n' << std::flush;
        }
    }
    return read;
}

} // namespace stf::control
