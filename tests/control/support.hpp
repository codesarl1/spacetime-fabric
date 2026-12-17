// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the tests of stf.control share: a session with a host around it, and commands run on
// it with their answers read back as JSON.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_tostring.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

import stf.control;
import stf.engine;
import stf.view;

namespace stf::testing {

using Json = nlohmann::ordered_json;

// A session of a built-in scenario, and the host commands are run on.
struct Driven {
    explicit Driven(std::string_view scenario = "earth-moon") : session(*stf::make_scenario(scenario)) {
        host.session = &session;
    }

    // Runs a command that has to work; what it gives back.
    Json call(std::string_view command, const Json& arguments = Json::object()) {
        const auto done = stf::control::run(host, command, arguments.dump());
        INFO(command << " " << arguments.dump() << (done ? std::string() : ": " + done.error().message));
        REQUIRE(done.has_value());
        return Json::parse(*done);
    }

    // Runs a command that has to fail; why it did.
    stf::control::Failure fails(std::string_view command, const Json& arguments = Json::object()) {
        const auto done = stf::control::run(host, command, arguments.dump());
        INFO(command << " " << arguments.dump() << (done ? ": " + *done : std::string()));
        REQUIRE_FALSE(done.has_value());
        return done.error();
    }

    stf::view::Session session;
    stf::control::Host host{};
};

inline stf::Vec3 vector(const Json& three) {
    REQUIRE(three.is_array());
    REQUIRE(three.size() == 3);
    return {three[0].get<double>(), three[1].get<double>(), three[2].get<double>()};
}

// A directory of its own for a test, empty, and gone afterwards.
struct Scratch {
    explicit Scratch(std::string_view name)
        : path(std::filesystem::temp_directory_path() / (std::string("stf-control-") + std::string(name))) {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;

    std::filesystem::path path;
};

} // namespace stf::testing

// A value of JSON in a failed check: as JSON writes it.
template <>
struct Catch::StringMaker<stf::testing::Json> {
    static std::string convert(const stf::testing::Json& value) { return value.dump(); }
};
