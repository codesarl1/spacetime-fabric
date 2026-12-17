// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <atomic>
#include <chrono>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

module stf.control;

// Lines read on a thread of their own and handed to an exchange: see LineListener in
// control.cppm.

namespace stf::control {

struct LineListener::State {
    std::shared_ptr<Exchange> exchange;
    std::istream* in = nullptr;
    std::function<void(const std::string&)> send;
    std::atomic<bool> ended = false;
    std::atomic<bool> busy = false; // a line has been taken and its answer is not out yet
    std::atomic<std::size_t> read = 0;
};

LineListener::LineListener(std::shared_ptr<Exchange> exchange, std::istream& in,
                           std::function<void(const std::string&)> send)
    : state_(std::make_shared<State>()) {
    state_->exchange = std::move(exchange);
    state_->in = &in;
    state_->send = std::move(send);
    // The thread has its own hold on what it uses: it cannot be woken while it waits for a
    // line, so it may still be there when this object is gone.
    std::thread([state = state_] {
        std::string line;
        while (!state->exchange->closed() && std::getline(*state->in, line)) {
            state->busy = true;
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.find_first_not_of(" \t") != std::string::npos) {
                ++state->read;
                if (const std::optional<std::string> answer = state->exchange->ask(std::move(line))) {
                    state->send(*answer);
                }
            }
            state->busy = false;
        }
        state->ended = true;
    }).detach();
}

LineListener::~LineListener() = default;

bool LineListener::ended() const {
    return state_->ended;
}

std::size_t LineListener::read() const {
    return state_->read;
}

bool LineListener::settle(std::chrono::milliseconds at_most) const {
    const auto until = std::chrono::steady_clock::now() + at_most;
    while (state_->busy) {
        if (std::chrono::steady_clock::now() >= until) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

} // namespace stf::control
