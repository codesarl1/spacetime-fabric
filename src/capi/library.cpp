// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: the library itself, and the scenarios that are built in.

#include "internal.hpp"

#include <Eigen/Core>

#include <cstddef>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;

using stf::Vec3;
using namespace stf::capi;

namespace {

struct ScenarioTexts {
    std::string key;
    std::string name;
    std::string group;
    std::string description;
};

const std::vector<ScenarioTexts>& scenario_texts() {
    static const std::vector<ScenarioTexts> texts = [] {
        std::vector<ScenarioTexts> result;
        for (const stf::ScenarioInfo& info : stf::scenario_catalogue()) {
            result.push_back({std::string(info.key), std::string(info.name), std::string(info.group),
                              std::string(info.description)});
        }
        return result;
    }();
    return texts;
}

// Texts that the engine has as views, kept with an end the way C wants them.
const std::vector<std::string>& kernel_names() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> result;
        for (const stf::kernels::KernelSet& set : stf::kernels::available()) {
            result.emplace_back(set.name);
        }
        return result;
    }();
    return names;
}

const ScenarioTexts* scenario_at(std::size_t index) {
    const std::vector<ScenarioTexts>& texts = scenario_texts();
    if (index >= texts.size()) {
        return fail<const ScenarioTexts*>(nullptr,
                                          std::format("there is no scenario {}: {} are built in", index, texts.size()));
    }
    return &texts[index];
}

} // namespace

extern "C" {

// --- The library ------------------------------------------------------------------------------

int stf_api_version(void) {
    return STF_API_VERSION;
}

const char* stf_version(void) {
    return guarded<const char*>("", [] {
        static const std::string text(stf::version());
        return text.c_str();
    });
}

const char* stf_last_error(void) {
    return last_error().c_str();
}

void stf_free(char* text) {
    std::free(text);
}

double stf_speed_of_light(void) {
    return stf::constants::c;
}

double stf_gravitational_constant(void) {
    return stf::constants::G;
}

double stf_astronomical_unit(void) {
    return stf::constants::au;
}

size_t stf_kernels_count(void) {
    return guarded<std::size_t>(0, [] { return kernel_names().size(); });
}

const char* stf_kernels_name(size_t index) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const std::vector<std::string>& names = kernel_names();
        if (index >= names.size()) {
            return fail<const char*>(
                nullptr, std::format("there is no set of kernels {}: this build has {}", index, names.size()));
        }
        return names[index].c_str();
    });
}

const char* stf_kernels(void) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const std::string_view active = stf::kernels::active().name;
        for (const std::string& name : kernel_names()) {
            if (name == active) {
                return name.c_str();
            }
        }
        return fail<const char*>(nullptr, "the kernels in use are not among those of this build");
    });
}

int stf_set_kernels(const char* name) {
    return guarded(0, [&] {
        if (name == nullptr) {
            return fail(0, "no name was given (a null pointer)");
        }
        if (!stf::kernels::set_active(name)) {
            return fail(0, std::format("this build has no kernels called '{}'", name));
        }
        return 1;
    });
}

// --- The scenarios that are built in ----------------------------------------------------------

size_t stf_scenario_count(void) {
    return guarded<std::size_t>(0, [] { return scenario_texts().size(); });
}

const char* stf_scenario_key(size_t index) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const ScenarioTexts* texts = scenario_at(index);
        return texts != nullptr ? texts->key.c_str() : nullptr;
    });
}

const char* stf_scenario_name(size_t index) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const ScenarioTexts* texts = scenario_at(index);
        return texts != nullptr ? texts->name.c_str() : nullptr;
    });
}

const char* stf_scenario_group(size_t index) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const ScenarioTexts* texts = scenario_at(index);
        return texts != nullptr ? texts->group.c_str() : nullptr;
    });
}

const char* stf_scenario_description(size_t index) {
    return guarded<const char*>(nullptr, [&]() -> const char* {
        const ScenarioTexts* texts = scenario_at(index);
        return texts != nullptr ? texts->description.c_str() : nullptr;
    });
}

} // extern "C"
