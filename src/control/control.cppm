// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <chrono>
#include <cstddef>
#include <expected>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

export module stf.control;

export import :types;

// Spacetime Fabric driven by a program instead of a person.
//
// Everything that can be done to a session (the application without its window: a simulation,
// its pace, the camera and the settings it is viewed with) is a command here: a name, what
// it takes, and what it gives back. The commands are one table. Three things are built on
// it and on nothing else:
//
//   - run():          a command by its name, for a program in the same process;
//   - JSON-RPC 2.0:   each command a method of its own name, for a program at the other end
//                     of a pipe or a socket;
//   - MCP:            the Model Context Protocol on top of JSON-RPC, where each command is
//                     a tool. That is how language models' clients drive programs.
//
// What goes in and comes out is JSON, as text: which library reads and writes it is this
// module's own business. Nothing here listens anywhere by itself; Server answers the
// messages it is handed, and serve_lines() hands it those of a stream.

export namespace stf::control {

/// Every command there is, in the order they are listed in.
[[nodiscard]] std::span<const CommandInfo> commands();
/// Those a program with this host can do.
[[nodiscard]] bool offered(const Host& host, const CommandInfo& command);

/// Runs a command. `arguments` is a JSON object as text (empty: no arguments); what comes
/// back is one too. Nothing is thrown.
[[nodiscard]] std::expected<std::string, Failure> run(Host& host, std::string_view command,
                                                      std::string_view arguments = {});

/// Holds arguments (JSON, as text) against a schema (as text) by the rules the commands'
/// arguments are held to, and says what is wrong, or nothing. The rules are a part of JSON
/// Schema: type (one or a list of object, array, string, number, integer, boolean), enum,
/// minimum, maximum, exclusiveMinimum, properties, required, additionalProperties (true or
/// false), items, minItems, maxItems; title, description and default are for the reader. A
/// schema that uses anything else is itself what is wrong: a rule nothing was held to would
/// be a promise not kept.
[[nodiscard]] std::optional<std::string> wrong_with_arguments(std::string_view arguments, std::string_view schema);

/// Answers messages of JSON-RPC 2.0, and of MCP (its revisions 2025-11-25 and 2026-07-28).
class Server {
public:
    explicit Server(Host& host);
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    /// One message in; the answer to send back, or nothing where none is due (a
    /// notification). Whatever the message is, even no JSON at all, this returns.
    [[nodiscard]] std::optional<std::string> answer(std::string_view message);

private:
    struct State;
    std::unique_ptr<State> state_;
};

/// Messages that arrive on other threads, answered on the one the session lives on.
///
/// A session belongs to one thread: in the application, the one that draws. What listens
/// for messages (a reader of lines, an HTTP server) runs on threads of its own, and neither
/// touches the session nor waits on the screen. Between them is this: a listener hands a
/// message over and waits; the owner of the session, once every frame, answers what has
/// come in.
class Exchange {
public:
    Exchange();
    /// Closes: see close().
    ~Exchange();
    Exchange(const Exchange&) = delete;
    Exchange& operator=(const Exchange&) = delete;

    /// From any thread: hands a message over and waits until it has been answered. Nothing
    /// comes back where no answer is due (a notification), or once the exchange has closed.
    [[nodiscard]] std::optional<std::string> ask(std::string message);

    /// On the thread that owns the session: answers everything handed over since the last
    /// call, in the order it came. Returns how many messages that was.
    std::size_t answer_pending(Server& server);

    /// From any thread: nothing more is taken, and whoever is waiting gets nothing. For the
    /// end of the program, so that no listener waits on a session that is gone.
    void close();
    [[nodiscard]] bool closed() const;

    /// How many messages have been handed over and are not answered yet.
    [[nodiscard]] std::size_t waiting() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

/// Reads messages from a stream, one a line, on a thread of its own, hands each to an
/// exchange and sends the answer on: for a program whose own thread has something else to do
/// than wait for lines (drawing, in the application). What serve_lines() is to a program
/// that has not.
class LineListener {
public:
    /// Starts reading. `in` has to be there for as long as it is read: until ended(), or
    /// for good (the standard input). `send` is called on the reading thread with each
    /// answer, without a line end.
    LineListener(std::shared_ptr<Exchange> exchange, std::istream& in, std::function<void(const std::string&)> send);
    /// Leaves the reading thread to itself: one that waits for a line cannot be woken. It
    /// holds on to the exchange, and reads no more once that is closed.
    ~LineListener();
    LineListener(const LineListener&) = delete;
    LineListener& operator=(const LineListener&) = delete;

    /// The input has ended, or the exchange was closed: nothing more is read.
    [[nodiscard]] bool ended() const;
    /// How many messages have been read.
    [[nodiscard]] std::size_t read() const;
    /// Waits until no answer is on its way out any more, for at most that long; false if one
    /// still is. For the end of the program, after the exchange was closed: so that the
    /// answer to the last message is not cut off.
    bool settle(std::chrono::milliseconds at_most) const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

/// Reads messages from `in`, one a line, until it ends, and writes the answers to `out`,
/// one a line: the way programs talk through a pipe (MCP calls it stdio). Returns how many
/// messages were read.
std::size_t serve_lines(Server& server, std::istream& in, std::ostream& out);

/// The revisions of MCP that Server speaks, the newest first.
[[nodiscard]] std::span<const std::string_view> mcp_revisions();

} // namespace stf::control
