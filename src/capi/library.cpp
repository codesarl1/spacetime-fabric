// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The C interface: the library itself, and the scenarios that are built in.

#include "internal.hpp"

#include <Eigen/Core>

#include <array>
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

// The effects this build has, in the order of the catalogue.
const std::vector<const stf::EffectInfo*>& built_effects() {
    static const std::vector<const stf::EffectInfo*> effects = [] {
        std::vector<const stf::EffectInfo*> result;
        for (const stf::EffectInfo& info : stf::effect_catalogue()) {
            if (info.built) {
                result.push_back(&info);
            }
        }
        return result;
    }();
    return effects;
}

// Their keys and names with an end, as C wants them.
const std::vector<std::string>& effect_texts(bool names) {
    static const auto texts = [] {
        std::array<std::vector<std::string>, 2> result;
        for (const stf::EffectInfo* info : built_effects()) {
            result[0].emplace_back(info->key);
            result[1].emplace_back(info->name);
        }
        return result;
    }();
    return texts[names ? 1 : 0];
}

const char* effect_text(std::size_t index, bool name) {
    const std::vector<std::string>& texts = effect_texts(name);
    if (index >= texts.size()) {
        return fail<const char*>(nullptr, std::format("there is no effect {}: this build has {}", index, texts.size()));
    }
    return texts[index].c_str();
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

size_t stf_effects_count(void) {
    return guarded<std::size_t>(0, [] { return built_effects().size(); });
}

const char* stf_effects_key(size_t index) {
    return guarded<const char*>(nullptr, [&] { return effect_text(index, false); });
}

const char* stf_effects_name(size_t index) {
    return guarded<const char*>(nullptr, [&] { return effect_text(index, true); });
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
