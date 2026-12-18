// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The list of effects, and which of them this build has (the CMake list STF_EFFECTS, passed
// on as STF_HAVE_EFFECT_* definitions).

module;

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

module stf.dynamics;

namespace stf {

namespace {

#if STF_HAVE_EFFECT_FIGURES
constexpr bool figures_built = true;
#else
constexpr bool figures_built = false;
#endif

constexpr std::array catalogue{
    EffectInfo{
        .effect = Effect::figures,
        .key = "figures",
        .name = "Shapes of the bodies",
        .description = "The pull of the Earth's and the Sun's flattening and of the Earth's finer unevenness "
                       "(zonal harmonics, as in the JPL ephemeris DE440), with the Earth's axis turning as "
                       "precession and nutation move it.",
        .built = figures_built,
    },
};

} // namespace

std::span<const EffectInfo> effect_catalogue() noexcept {
    return catalogue;
}

std::optional<Effect> find_effect(std::string_view key) noexcept {
    for (const EffectInfo& info : catalogue) {
        if (info.key == key) {
            return info.effect;
        }
    }
    return std::nullopt;
}

const EffectInfo& describe(Effect effect) noexcept {
    for (const EffectInfo& info : catalogue) {
        if (info.effect == effect) {
            return info;
        }
    }
    return catalogue.front();
}

bool built(Effect effect) noexcept {
    return describe(effect).built;
}

std::unique_ptr<Perturbation> make_perturbation(Effect effect, [[maybe_unused]] const EffectInputs& inputs) {
    switch (effect) {
    case Effect::figures: {
#if STF_HAVE_EFFECT_FIGURES
        auto figures = std::make_unique<FigureGravity>(
            std::vector<Figure>(inputs.figures.begin(), inputs.figures.end()), inputs.epoch_jd_tdb);
        if (figures->any()) {
            return figures;
        }
#endif
        return nullptr;
    }
    }
    return nullptr;
}

Effects Effects::all_built() noexcept {
    Effects effects;
    for (const EffectInfo& info : catalogue) {
        effects.set(info.effect, info.built);
    }
    return effects;
}

} // namespace stf
