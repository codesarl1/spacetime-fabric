// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstddef>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

module stf.control;

// Messages from other threads, answered on the session's own: see Exchange in control.cppm.

namespace stf::control {

struct Exchange::State {
    struct Waiting {
        std::string message;
        std::promise<std::optional<std::string>> answer;
    };

    std::mutex mutex;
    std::deque<Waiting> waiting;
    bool closed = false;
};

Exchange::Exchange() : state_(std::make_unique<State>()) {}

Exchange::~Exchange() {
    close();
}

std::optional<std::string> Exchange::ask(std::string message) {
    std::future<std::optional<std::string>> answer;
    {
        const std::lock_guard lock(state_->mutex);
        if (state_->closed) {
            return std::nullopt;
        }
        State::Waiting& waiting = state_->waiting.emplace_back();
        waiting.message = std::move(message);
        answer = waiting.answer.get_future();
    }
    return answer.get();
}

std::size_t Exchange::answer_pending(Server& server) {
    // Taken out under the lock and answered outside it: a command may take long, and
    // listeners go on handing messages over meanwhile.
    std::deque<State::Waiting> taken;
    {
        const std::lock_guard lock(state_->mutex);
        taken.swap(state_->waiting);
    }
    for (State::Waiting& waiting : taken) {
        waiting.answer.set_value(server.answer(waiting.message));
    }
    return taken.size();
}

void Exchange::close() {
    std::deque<State::Waiting> left;
    {
        const std::lock_guard lock(state_->mutex);
        state_->closed = true;
        left.swap(state_->waiting);
    }
    for (State::Waiting& waiting : left) {
        waiting.answer.set_value(std::nullopt);
    }
}

bool Exchange::closed() const {
    const std::lock_guard lock(state_->mutex);
    return state_->closed;
}

std::size_t Exchange::waiting() const {
    const std::lock_guard lock(state_->mutex);
    return state_->waiting.size();
}

} // namespace stf::control
