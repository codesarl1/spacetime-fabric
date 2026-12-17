// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The messages stf.control answers: JSON-RPC 2.0, and the Model Context Protocol in both of
// its kinds (with a handshake, up to revision 2025-11-25; and without, from 2026-07-28).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "support.hpp"

import stf.control;
import stf.engine;
import stf.view;

using Catch::Matchers::ContainsSubstring;
using stf::testing::Driven;
using stf::testing::Json;

namespace {

constexpr std::string_view version_key = "io.modelcontextprotocol/protocolVersion";
constexpr std::string_view capabilities_key = "io.modelcontextprotocol/clientCapabilities";
constexpr std::string_view server_key = "io.modelcontextprotocol/serverInfo";

// A session with a server in front of it.
struct Served : Driven {
    explicit Served(std::string_view scenario = "earth-moon") : Driven(scenario), server(host) {}

    // A message in; the answer, which there has to be.
    Json ask(const Json& message) {
        const std::optional<std::string> answer = server.answer(message.dump());
        INFO(message.dump());
        REQUIRE(answer.has_value());
        CHECK(answer->find('\n') == std::string::npos); // one line
        Json read = Json::parse(*answer);
        CHECK(read.at("jsonrpc") == "2.0");
        CHECK(read.contains("result") != read.contains("error")); // one of the two
        return read;
    }

    // A request by method and params; the answer.
    Json request(std::string_view method, const Json& params = nullptr, const Json& id = 1) {
        Json message = {{"jsonrpc", "2.0"}, {"id", id}, {"method", method}};
        if (!params.is_null()) {
            message["params"] = params;
        }
        Json answer = ask(message);
        CHECK(answer.at("id") == id);
        return answer;
    }

    // The same in the kind of MCP without a handshake: every request says which revision it is in.
    Json request_2026(std::string_view method, Json params = Json::object(), std::string_view revision = "2026-07-28") {
        params["_meta"] = {{version_key, revision}, {capabilities_key, Json::object()}};
        return request(method, params);
    }

    stf::control::Server server;
};

std::vector<std::string> offered_names(const stf::control::Host& host) {
    std::vector<std::string> names;
    for (const stf::control::CommandInfo& command : stf::control::commands()) {
        if (stf::control::offered(host, command)) {
            names.emplace_back(command.name);
        }
    }
    return names;
}

} // namespace

TEST_CASE("each command is a method of JSON-RPC under its own name", "[control][rpc]") {
    Served served;
    Json answer = served.request("simulation_step", {{"steps", 3}});
    CHECK(answer.at("result").at("steps") == 3);
    CHECK(served.session.simulation().steps_taken() == 3);
    // What a command gives back is the result, as run() gives it.
    answer = served.request("state");
    CHECK(answer.at("result") == served.call("state"));
    // Without params, and with an id that is a text: sent back as it came.
    CHECK(served.request("view_get", nullptr, "seventh").at("result").at("fabric").at("form") == "sheet");
    CHECK(served.request("view_frame_all", Json::object(), 0).at("result").contains("camera"));
    CHECK(served.request("state", nullptr, -12).at("id") == -12);

    // The commands there are, for a program that asks.
    const Json list = served.request("commands").at("result").at("commands");
    const std::vector<std::string> names = offered_names(served.host);
    REQUIRE(list.size() == names.size());
    for (std::size_t i = 0; i < names.size(); ++i) {
        CHECK(list[i].at("name") == names[i]);
        CHECK(list[i].at("arguments").at("type") == "object");
        CHECK(list[i].at("description").get<std::string>().size() > 20);
        CHECK(list[i].at("changes").is_boolean());
    }
    // ... and which of them change something: as the table has it.
    for (const stf::control::CommandInfo& command : stf::control::commands()) {
        for (const Json& listed : list) {
            if (listed.at("name").get<std::string>() == command.name) {
                CAPTURE(command.name);
                CHECK(listed.at("changes") == command.changes);
                CHECK(listed.at("title").get<std::string>() == command.title);
                CHECK(listed.at("description").get<std::string>() == command.description);
                CHECK(listed.at("arguments") == Json::parse(command.arguments));
            }
        }
    }
    CHECK(std::ranges::any_of(list, [](const Json& listed) { return listed.at("changes") == false; }));
    CHECK(std::ranges::any_of(list, [](const Json& listed) { return listed.at("changes") == true; }));

    // What goes wrong, by the codes of JSON-RPC: no such method; arguments that are not
    // what the method takes; and, with a code of our own, what could not be done.
    answer = served.request("teleport");
    CHECK(answer.at("error").at("code") == -32601);
    CHECK(answer.at("error").at("message") == "there is no method 'teleport'");
    answer = served.request("quit"); // not offered without a display: no such method
    CHECK(answer.at("error").at("code") == -32601);
    answer = served.request("simulation_step", {{"steps", "many"}});
    CHECK(answer.at("error").at("code") == -32602);
    CHECK(answer.at("error").at("message") == "steps has to be a whole number; got \"many\"");
    answer = served.request("body_remove", {{"body", "pluto"}});
    CHECK(answer.at("error").at("code") == 1);
    CHECK(answer.at("error").at("message") == "there is no body with the key \"pluto\": the bodies are earth, moon");
    answer = served.request("state", Json::array({1, 2}));
    CHECK(answer.at("error").at("code") == -32602);
    CHECK(answer.at("error").at("message") == "params have to be an object");
}

TEST_CASE("what is no request is answered as JSON-RPC says, or not at all", "[control][rpc]") {
    Served served;
    const auto error_of = [&](std::string_view message) {
        const std::optional<std::string> answer = served.server.answer(message);
        INFO(message);
        REQUIRE(answer.has_value());
        const Json read = Json::parse(*answer);
        CHECK(read.at("jsonrpc") == "2.0");
        CHECK_FALSE(read.contains("result"));
        return read;
    };
    Json answer = error_of("{nonsense");
    CHECK(answer.at("error").at("code") == -32700);
    CHECK(answer.at("id").is_null());
    answer = error_of("");
    CHECK(answer.at("error").at("code") == -32700);
    answer = error_of(R"([{"jsonrpc":"2.0","id":1,"method":"state"}])");
    CHECK(answer.at("error").at("code") == -32600);
    CHECK(answer.at("id").is_null());
    CHECK_THAT(answer.at("error").at("message").get<std::string>(), ContainsSubstring("one message at a time"));
    // A message is an object: a number, a text, a truth or nothing is none, and is told so.
    for (const std::string_view no_object : {"42", "\"state\"", "true", "null", "1.5"}) {
        answer = error_of(no_object);
        CHECK(answer.at("error").at("code") == -32600);
        CHECK(answer.at("error").at("message") == "a message is an object");
        CHECK(answer.at("id").is_null());
    }
    CHECK(error_of(R"({"jsonrpc":"2.0","id":1})").at("error").at("message") == "a message needs a method");
    CHECK(error_of(R"({"jsonrpc":"2.0","id":1})").at("error").at("code") == -32600);
    CHECK(error_of(R"({"jsonrpc":"2.0","id":7})").at("id") == 7); // under its id, which could be read
    CHECK(error_of(R"({"jsonrpc":"2.0","id":"seven"})").at("id") == "seven");
    CHECK(error_of(R"({"jsonrpc":"2.0","id":1.5})").at("id").is_null()); // an id is not a fraction
    answer = error_of(R"({"jsonrpc":"1.0","id":5,"method":"state"})");
    CHECK(answer.at("error").at("code") == -32600);
    CHECK(answer.at("id") == 5);
    CHECK(error_of(R"({"id":5,"method":"state"})").at("error").at("code") == -32600);
    answer = error_of(R"({"jsonrpc":"2.0","id":6,"method":7})");
    CHECK(answer.at("error").at("code") == -32600);
    CHECK(answer.at("id") == 6);
    // An id is a text or a whole number: nothing else is sent back as one.
    for (const std::string_view id : {"null", "1.5", "[1]", "{}", "true"}) {
        answer = error_of(std::string(R"({"jsonrpc":"2.0","id":)") + std::string(id) + R"(,"method":"state"})");
        CHECK(answer.at("error").at("code") == -32600);
        CHECK(answer.at("id").is_null());
    }

    // A notification is not answered, whatever comes of it; it is done all the same.
    CHECK_FALSE(
        served.server.answer(R"({"jsonrpc":"2.0","method":"simulation_step","params":{"steps":2}})").has_value());
    CHECK(served.session.simulation().steps_taken() == 2);
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","method":"teleport"})").has_value());
    CHECK_FALSE(
        served.server.answer(R"({"jsonrpc":"2.0","method":"simulation_step","params":{"steps":"many"}})").has_value());
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","method":"simulation_step","params":[2]})").has_value());
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").has_value());
    // One that is wrong in itself is not answered either: there is no id to answer under.
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","method":7})").has_value());
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"1.0","method":"simulation_step"})").has_value());
    CHECK_FALSE(served.server.answer(R"({"method":"simulation_step"})").has_value());
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":3}})")
                    .has_value());
    CHECK(served.session.simulation().steps_taken() == 2);
    // Nor is an answer to something: nothing is asked from here.
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","id":9,"result":{}})").has_value());
    CHECK_FALSE(served.server.answer(R"({"jsonrpc":"2.0","id":9,"error":{"code":1,"message":"no"}})").has_value());
}

TEST_CASE("MCP with a handshake: the server says what it is and lists the commands as tools", "[control][rpc][mcp]") {
    Served served;
    const std::span<const std::string_view> revisions = stf::control::mcp_revisions();
    REQUIRE(revisions.size() >= 2);
    CHECK(revisions[0] == "2026-07-28");
    CHECK(revisions[1] == "2025-11-25");

    // The revision asked for, if it is one that is spoken with a handshake; the newest of
    // those otherwise, for the client to take or leave.
    for (std::size_t i = 1; i < revisions.size(); ++i) {
        const Json answer = served.request("initialize", {{"protocolVersion", revisions[i]},
                                                          {"capabilities", Json::object()},
                                                          {"clientInfo", {{"name", "test"}, {"version", "1"}}}});
        CHECK(answer.at("result").at("protocolVersion").get<std::string>() == revisions[i]);
    }
    for (const std::string_view other : {"2024-11-05", "2026-07-28", "1999-01-01"}) {
        const Json answer =
            served.request("initialize", {{"protocolVersion", other}, {"capabilities", Json::object()}});
        CHECK(answer.at("result").at("protocolVersion") == "2025-11-25");
    }
    const Json hello =
        served.request("initialize", {{"protocolVersion", "2025-11-25"}, {"capabilities", Json::object()}})
            .at("result");
    CHECK(hello.at("capabilities") == Json({{"tools", Json::object()}}));
    CHECK(hello.at("serverInfo").at("name") == "spacetime-fabric");
    CHECK(hello.at("serverInfo").at("title") == "Spacetime Fabric");
    CHECK(hello.at("serverInfo").at("version") == std::string(stf::version()));
    CHECK_THAT(hello.at("instructions").get<std::string>(), ContainsSubstring("SI units"));
    CHECK_FALSE(hello.contains("resultType")); // of the other kind
    CHECK_FALSE(hello.contains("_meta"));
    Json answer = served.request("initialize", Json::object());
    CHECK(answer.at("error").at("code") == -32602);
    answer = served.request("initialize", {{"protocolVersion", 20251125}});
    CHECK(answer.at("error").at("code") == -32602);

    CHECK(served.request("ping").at("result") == Json::object());

    // The tools: every command on offer, in the order of the table, each with what it takes.
    const Json listed = served.request("tools/list").at("result");
    CHECK_FALSE(listed.contains("nextCursor"));
    CHECK_FALSE(listed.contains("ttlMs"));
    const Json& tools = listed.at("tools");
    const std::span<const stf::control::CommandInfo> commands = stf::control::commands();
    std::size_t index = 0;
    for (const stf::control::CommandInfo& command : commands) {
        if (!stf::control::offered(served.host, command)) {
            continue;
        }
        REQUIRE(index < tools.size());
        const Json& tool = tools[index++];
        CAPTURE(command.name);
        CHECK(tool.at("name").get<std::string>() == command.name);
        CHECK(tool.at("title").get<std::string>() == command.title);
        CHECK(tool.at("description").get<std::string>() == command.description);
        CHECK(tool.at("inputSchema") == Json::parse(command.arguments));
        CHECK(tool.at("annotations").at("readOnlyHint") == !command.changes);
        CHECK(tool.at("annotations").at("destructiveHint") == command.writes_files);
        CHECK(tool.at("annotations").at("openWorldHint") == false);
    }
    CHECK(index == tools.size());
    CHECK(index == commands.size() - 10); // all but those that need a display (7) or a guide (3)
    answer = served.request("tools/list", {{"cursor", "page-2"}});
    CHECK(answer.at("error").at("code") == -32602);

    // A tool called: what it gives back, as text for a reader and as it is for a program.
    answer = served.request("tools/call", {{"name", "simulation_step"}, {"arguments", {{"steps", 4}}}});
    const Json& called = answer.at("result");
    CHECK(called.at("isError") == false);
    CHECK(called.at("structuredContent").at("steps") == 4);
    REQUIRE(called.at("content").size() == 1);
    CHECK(called["content"][0].at("type") == "text");
    CHECK(Json::parse(called["content"][0].at("text").get<std::string>()) == called.at("structuredContent"));
    CHECK(served.session.simulation().steps_taken() == 4);
    CHECK_FALSE(called.contains("resultType"));
    // Without arguments where none are needed.
    CHECK(served.request("tools/call", {{"name", "state"}}).at("result").at("structuredContent").at("steps_taken") ==
          4);

    // What a tool could not do, and arguments it does not take, come back as results that
    // say so, for the one who called to read and try again; a tool there is not is an error
    // of the protocol.
    answer = served.request("tools/call", {{"name", "body_remove"}, {"arguments", {{"body", "pluto"}}}});
    CHECK(answer.at("result").at("isError") == true);
    CHECK(answer.at("result").at("content")[0].at("text") ==
          "there is no body with the key \"pluto\": the bodies are earth, moon");
    CHECK_FALSE(answer.at("result").contains("structuredContent"));
    answer = served.request("tools/call", {{"name", "simulation_step"}, {"arguments", {{"steps", 0}}}});
    CHECK(answer.at("result").at("isError") == true);
    CHECK(answer.at("result").at("content")[0].at("text") == "steps has to be at least 1; got 0");
    answer = served.request("tools/call", {{"name", "teleport"}});
    CHECK(answer.at("error").at("code") == -32602);
    CHECK(answer.at("error").at("message") == "Unknown tool: teleport");
    answer = served.request("tools/call", {{"name", "quit"}});
    CHECK(answer.at("error").at("code") == -32602);
    CHECK(served.request("tools/call", Json::object()).at("error").at("code") == -32602);
    CHECK(served.request("tools/call", {{"name", "state"}, {"arguments", Json::array()}}).at("error").at("code") ==
          -32602);

    // server/discover is of the other kind: without a revision in the request it is not that.
    CHECK(served.request("server/discover").at("error").at("code") == -32602);
    // What MCP has and this server does not offer.
    CHECK(served.request("resources/list").at("error").at("code") == -32601);
    CHECK(served.request("prompts/list").at("error").at("code") == -32601);
}

TEST_CASE("MCP without a handshake: every request says its revision and every result what it is",
          "[control][rpc][mcp]") {
    Served served;
    const Json discovered = served.request_2026("server/discover").at("result");
    CHECK(discovered.at("resultType") == "complete");
    const std::span<const std::string_view> revisions = stf::control::mcp_revisions();
    REQUIRE(discovered.at("supportedVersions").size() == revisions.size());
    for (std::size_t i = 0; i < revisions.size(); ++i) {
        CHECK(discovered["supportedVersions"][i].get<std::string>() == revisions[i]);
    }
    CHECK(discovered.at("capabilities") == Json({{"tools", Json::object()}}));
    CHECK_THAT(discovered.at("instructions").get<std::string>(), ContainsSubstring("scenario_load"));
    CHECK(discovered.at("ttlMs") >= 0);
    CHECK(discovered.at("cacheScope") == "public");
    const Json& about = discovered.at("_meta").at(server_key);
    CHECK(about.at("name") == "spacetime-fabric");
    CHECK(about.at("version") == std::string(stf::version()));

    const Json listed = served.request_2026("tools/list").at("result");
    CHECK(listed.at("resultType") == "complete");
    CHECK(listed.at("ttlMs") >= 0);
    CHECK(listed.at("cacheScope") == "public");
    CHECK(listed.at("_meta").at(server_key).at("name") == "spacetime-fabric");
    // The same tools as the other kind lists.
    CHECK(listed.at("tools") == served.request("tools/list").at("result").at("tools"));

    Json answer = served.request_2026("tools/call", {{"name", "simulation_step"}, {"arguments", {{"steps", 2}}}});
    CHECK(answer.at("result").at("resultType") == "complete");
    CHECK(answer.at("result").at("isError") == false);
    CHECK(answer.at("result").at("structuredContent").at("steps") == 2);
    CHECK(answer.at("result").at("_meta").at(server_key).at("title") == "Spacetime Fabric");
    answer = served.request_2026("tools/call", {{"name", "body_remove"}, {"arguments", {{"body", 9}}}});
    CHECK(answer.at("result").at("resultType") == "complete");
    CHECK(answer.at("result").at("isError") == true);
    CHECK(answer.at("result").at("_meta").contains(server_key));
    CHECK(served.request_2026("tools/call", {{"name", "teleport"}}).at("error").at("code") == -32602);

    // A revision that is not spoken this way: said to be that, with those that are.
    for (const std::string_view other : {"2025-11-25", "2027-01-01", "nonsense"}) {
        answer = served.request_2026("tools/list", Json::object(), other);
        CAPTURE(other);
        CHECK(answer.at("error").at("code") == -32022);
        CHECK(answer.at("error").at("message") == "Unsupported protocol version");
        CHECK(answer.at("error").at("data").at("requested").get<std::string>() == other);
        CHECK(answer.at("error").at("data").at("supported").size() == revisions.size());
        CHECK(answer.at("error").at("data").at("supported")[0] == "2026-07-28");
    }
    answer = served.request("tools/list", {{"_meta", {{version_key, 20260728}, {capabilities_key, Json::object()}}}});
    CHECK(answer.at("error").at("code") == -32022);
    // What the client can do has to be said with every request, if only that it is nothing.
    answer = served.request("tools/list", {{"_meta", {{version_key, "2026-07-28"}}}});
    CHECK(answer.at("error").at("code") == -32602);
    CHECK_THAT(answer.at("error").at("message").get<std::string>(), ContainsSubstring(std::string(capabilities_key)));
    answer = served.request("tools/list", {{"_meta", {{version_key, "2026-07-28"}, {capabilities_key, "none"}}}});
    CHECK(answer.at("error").at("code") == -32602);
    // ping is gone from this kind.
    CHECK(served.request_2026("ping").at("error").at("code") == -32601);
    CHECK(served.session.simulation().steps_taken() == 2);

    // A command called by its own name may carry the same: it is not taken for an argument.
    answer = served.request_2026("simulation_step", {{"steps", 1}});
    CHECK(answer.at("result").at("steps") == 1);
    CHECK_FALSE(answer.at("result").contains("resultType")); // a command's own result, not one of MCP's
}

TEST_CASE("messages are served a line at a time", "[control][rpc]") {
    Served served;
    std::istringstream in("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"simulation_step\",\"params\":{\"steps\":2}}\n"
                          "\n"
                          "   \t\n"
                          "\r\n" // an empty line as Windows ends it: still empty
                          " \r\n"
                          "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\r\n"
                          "{\"jsonrpc\":\"2.0\",\"id\":\"b\",\"method\":\"state\"}\r\n"
                          "not json\n"
                          "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"teleport\"}"); // the last line without its end
    std::ostringstream out;
    CHECK(stf::control::serve_lines(served.server, in, out) == 5);
    std::vector<Json> answers;
    std::istringstream written(out.str());
    for (std::string line; std::getline(written, line);) {
        answers.push_back(Json::parse(line));
    }
    CHECK(out.str().back() == '\n');
    REQUIRE(answers.size() == 4); // none to the notification
    CHECK(answers[0].at("id") == 1);
    CHECK(answers[0].at("result").at("steps") == 2);
    CHECK(answers[1].at("id") == "b");
    CHECK(answers[1].at("result").at("steps_taken") == 2);
    CHECK(answers[2].at("error").at("code") == -32700);
    CHECK(answers[3].at("id") == 3);
    CHECK(answers[3].at("error").at("code") == -32601);

    std::istringstream nothing("");
    std::ostringstream silent;
    CHECK(stf::control::serve_lines(served.server, nothing, silent) == 0);
    CHECK(silent.str().empty());
}

TEST_CASE("text that is not UTF-8 is answered with a mark in its place, not with an error", "[control][rpc]") {
    Served served;
    // A body whose name is one byte that is no character by itself.
    served.call("scenario_load", {{"key", "earth-moon"}});
    stf::Scenario scenario = *stf::make_scenario("earth-moon");
    scenario.bodies[1].name = "M\xff";
    served.session.load(scenario);
    const Json answer = served.request("state");
    REQUIRE(answer.contains("result"));
    CHECK(answer.at("result").at("bodies")[1].at("name") == "M\xEF\xBF\xBD");
    const auto direct = stf::control::run(served.host, "state");
    REQUIRE(direct.has_value());
    CHECK(Json::parse(*direct).at("bodies")[1].at("name") == "M\xEF\xBF\xBD");
}

TEST_CASE("messages from other threads are answered on the session's own", "[control][rpc][exchange]") {
    Served served;
    stf::control::Exchange exchange;
    CHECK(exchange.answer_pending(served.server) == 0); // nothing has come in

    constexpr int listeners = 4;
    constexpr int each = 25;
    std::vector<std::vector<std::optional<std::string>>> answers(listeners);
    std::vector<std::thread> threads;
    for (int listener = 0; listener < listeners; ++listener) {
        threads.emplace_back([&, listener] {
            for (int i = 0; i < each; ++i) {
                const Json message = {{"jsonrpc", "2.0"}, {"id", listener * 1000 + i}, {"method", "simulation_step"}};
                answers[static_cast<std::size_t>(listener)].push_back(exchange.ask(message.dump()));
            }
            // A notification: handed over, done, and nothing comes back.
            answers[static_cast<std::size_t>(listener)].push_back(
                exchange.ask(R"({"jsonrpc":"2.0","method":"simulation_step"})"));
        });
    }
    // The owner of the session: answers what has come in, until everything has.
    std::size_t answered = 0;
    while (answered < static_cast<std::size_t>(listeners * (each + 1))) {
        answered += exchange.answer_pending(served.server);
        std::this_thread::yield();
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    CHECK(exchange.waiting() == 0);
    // Every message was answered once, to the one who asked, and every step was taken, by
    // one thread at a time.
    CHECK(served.session.simulation().steps_taken() == listeners * (each + 1));
    for (int listener = 0; listener < listeners; ++listener) {
        const auto& got = answers[static_cast<std::size_t>(listener)];
        REQUIRE(got.size() == each + 1);
        for (int i = 0; i < each; ++i) {
            REQUIRE(got[static_cast<std::size_t>(i)].has_value());
            const Json answer = Json::parse(*got[static_cast<std::size_t>(i)]);
            CHECK(answer.at("id") == listener * 1000 + i);
            CHECK(answer.at("result").at("steps") == 1);
        }
        CHECK_FALSE(got[each].has_value());
    }

    // Closed, whoever is waiting gets nothing, and nothing more is taken.
    std::optional<std::string> late = "unset";
    std::thread waiter([&] { late = exchange.ask(R"({"jsonrpc":"2.0","id":1,"method":"state"})"); });
    while (exchange.waiting() == 0) {
        std::this_thread::yield();
    }
    CHECK_FALSE(exchange.closed());
    exchange.close();
    waiter.join();
    CHECK(exchange.closed());
    CHECK_FALSE(late.has_value());
    CHECK_FALSE(exchange.ask(R"({"jsonrpc":"2.0","id":2,"method":"state"})").has_value());
    CHECK(exchange.answer_pending(served.server) == 0);
    CHECK(served.session.simulation().steps_taken() == listeners * (each + 1));
}

TEST_CASE("a message nested absurdly deep is refused, and nothing breaks", "[control][rpc]") {
    Served served;
    // Lists inside one another `depth` times as the value of an argument that state does not
    // take: the message itself is two objects deep around them.
    const auto nested = [](std::size_t depth) {
        std::string message = R"({"jsonrpc":"2.0","id":7,"method":"state","params":{"x":)";
        message.append(depth, '[');
        message.append(depth, ']');
        return message + "}}";
    };
    const auto code_of = [&](const std::string& message) {
        const std::optional<std::string> answer = served.server.answer(message);
        REQUIRE(answer.has_value());
        return Json::parse(*answer).at("error").at("code").get<int>();
    };
    CHECK(code_of(nested(100'000)) == -32600); // read, and refused: not copied, not written
    CHECK(code_of(nested(63)) == -32600);      // 65 deep with the two around it
    CHECK(code_of(nested(62)) == -32602);      // 64 deep: taken, and state takes no 'x'
    // What is refused is refused under no id: it was not read far enough to have one.
    CHECK(Json::parse(*served.server.answer(nested(100'000))).at("id").is_null());

    // Brackets in a text are no nesting, and neither are those after a quotation mark in it.
    const Json in_text = {{"jsonrpc", "2.0"},
                          {"id", 8},
                          {"method", "state"},
                          {"params", {{"x", "\"\\" + std::string(200, '[') + std::string(200, '{')}}}};
    CHECK(code_of(in_text.dump()) == -32602);
    // The session is as it was.
    CHECK(served.request("state").at("result").at("bodies").size() == 2);

    // Many lists side by side are not lists inside one another.
    Json points = Json::array();
    for (int i = 0; i < 200; ++i) {
        points.push_back({1.0e9 + i, 0.0, 0.0});
    }
    CHECK(served.request("field_at", {{"points", points}}).at("result").at("points").size() == 200);
}

TEST_CASE("an answer is sent as soon as it is there", "[control][rpc]") {
    // Whoever is at the other end of a pipe waits for an answer before sending the next
    // message: an answer left in a buffer until the input ends is never read.
    struct Counting : std::stringbuf {
        int sync() override {
            written_at_flush.push_back(str().size());
            return std::stringbuf::sync();
        }
        std::vector<std::size_t> written_at_flush;
    };
    Served served;
    std::istringstream in("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"state\"}\n"
                          "{\"jsonrpc\":\"2.0\",\"method\":\"simulation_step\"}\n"
                          "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"state\"}\n");
    Counting buffer;
    std::ostream out(&buffer);
    CHECK(stf::control::serve_lines(served.server, in, out) == 3);
    const std::string written = buffer.str();
    // Once for each answer: the first whole with its line end, then the second.
    REQUIRE(buffer.written_at_flush.size() == 2);
    CHECK(buffer.written_at_flush[0] == written.find('\n') + 1);
    CHECK(buffer.written_at_flush[1] == written.size());
    CHECK(written.back() == '\n');
}

TEST_CASE("what a request carries beside its arguments does not reach the command", "[control][rpc]") {
    // MCP's clients put a _meta into the params of any request (a token to report progress
    // under, say): a command called by its own name takes its arguments and not that.
    Served served;
    const Json answer = served.request("simulation_step", {{"steps", 2}, {"_meta", {{"progressToken", "t1"}}}});
    CHECK(answer.at("result").at("steps") == 2);
    CHECK(served.request("state", {{"_meta", Json::object()}}).at("result").at("steps_taken") == 2);
    // Anything else that the command does not take is still refused.
    CHECK(served.request("state", {{"meta", Json::object()}}).at("error").at("code") == -32602);
}

TEST_CASE("lines are read on a thread of their own and answered on the session's", "[control][rpc][exchange]") {
    Served served;
    std::thread::id ran_on; // the thread a command ran on
    served.host.quit = [&] { ran_on = std::this_thread::get_id(); };
    const auto exchange = std::make_shared<stf::control::Exchange>();
    // Messages as a pipe brings them: with lines that are empty or blank between them, line
    // ends of either kind, and no line end after the last.
    std::istringstream in("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"simulation_step\"}\n"
                          "\n"
                          "\r\n"
                          "  \t \n"
                          "{\"jsonrpc\":\"2.0\",\"method\":\"simulation_step\"}\r\n"
                          "this is no JSON\n"
                          "{\"jsonrpc\":\"2.0\",\"id\":\"quit\",\"method\":\"quit\"}\n"
                          "{\"jsonrpc\":\"2.0\",\"id\":\"last\",\"method\":\"state\"}");
    std::mutex mutex;
    std::vector<std::string> sent;
    std::thread::id sent_on;
    {
        const stf::control::LineListener listener(exchange, in, [&](const std::string& answer) {
            const std::lock_guard lock(mutex);
            sent.push_back(answer);
            sent_on = std::this_thread::get_id();
        });
        CHECK_FALSE(listener.ended());

        // Until this thread answers, the first message waits, and so does its answer.
        while (exchange->waiting() == 0) {
            std::this_thread::yield();
        }
        CHECK_FALSE(listener.settle(std::chrono::milliseconds(20)));
        CHECK(listener.read() == 1); // the next line is not read before the answer is out
        {
            const std::lock_guard lock(mutex);
            CHECK(sent.empty());
        }

        // The owner of the session: answers what has come in, until the input has ended.
        while (!listener.ended()) {
            exchange->answer_pending(served.server);
            std::this_thread::yield();
        }
        CHECK(listener.read() == 5); // the lines with something on them
        CHECK(listener.settle(std::chrono::milliseconds(0)));
    }
    // Every request was answered, in the order asked; the notification was done and not
    // answered; and what is no JSON was answered as such.
    REQUIRE(sent.size() == 4);
    for (const std::string& answer : sent) {
        CHECK(answer.find('\n') == std::string::npos);
        CHECK(answer.find('\r') == std::string::npos);
    }
    CHECK(Json::parse(sent[0]).at("id") == 1);
    CHECK(Json::parse(sent[0]).at("result").at("steps") == 1);
    CHECK(Json::parse(sent[1]).at("error").at("code") == -32700);
    CHECK(Json::parse(sent[2]).at("id") == "quit");
    CHECK(Json::parse(sent[3]).at("id") == "last");
    CHECK(Json::parse(sent[3]).at("result").at("steps_taken") == 2);
    CHECK(served.session.simulation().steps_taken() == 2);
    // The commands ran here, on the thread the session lives on; the lines were read, and
    // the answers sent, on another.
    CHECK(ran_on == std::this_thread::get_id());
    CHECK(sent_on != std::this_thread::get_id());
    CHECK(sent_on != std::thread::id());
}

TEST_CASE("a listener whose exchange is closed reads and answers nothing more", "[control][rpc][exchange]") {
    Served served;

    // Closed before anything is read: nothing is.
    {
        const auto closed = std::make_shared<stf::control::Exchange>();
        closed->close();
        std::istringstream in("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"state\"}\n{\"jsonrpc\":\"2.0\",\"id\":2,"
                              "\"method\":\"state\"}\n");
        std::atomic<int> sent = 0;
        const stf::control::LineListener listener(closed, in, [&](const std::string&) { ++sent; });
        while (!listener.ended()) {
            std::this_thread::yield();
        }
        CHECK(listener.read() == 0);
        CHECK(sent == 0);
        CHECK(listener.settle(std::chrono::milliseconds(0)));
    }

    // Closed while a message waits for its answer: it gets none, nothing is sent for it,
    // and the lines after it are left unread.
    {
        const auto exchange = std::make_shared<stf::control::Exchange>();
        std::istringstream in("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"simulation_step\"}\n"
                              "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"simulation_step\"}\n");
        std::atomic<int> sent = 0;
        const stf::control::LineListener listener(exchange, in, [&](const std::string&) { ++sent; });
        while (exchange->waiting() == 0) {
            std::this_thread::yield();
        }
        exchange->close();
        CHECK(listener.settle(std::chrono::seconds(10))); // let go of at once: this is no wait of ten seconds
        while (!listener.ended()) {
            std::this_thread::yield();
        }
        CHECK(listener.read() == 1);
        CHECK(sent == 0);
        CHECK(exchange->answer_pending(served.server) == 0);
        CHECK(served.session.simulation().steps_taken() == 0);
    }
}
