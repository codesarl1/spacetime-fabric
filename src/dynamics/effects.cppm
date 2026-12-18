// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

export module stf.dynamics:effects;

import :figures;
import :forces;

export namespace stf {

/// What the motion can take into account beyond the pull of point masses. Each is compiled
/// into a build or not (the CMake list STF_EFFECTS), and each that is can be switched on and
/// off while the program runs.
enum class Effect : std::uint8_t {
    /// The shapes of the bodies: the flattening of the Earth and of the Sun and the finer
    /// unevenness of the Earth's field, as zonal harmonics (see FigureGravity).
    figures,
};

/// A short description of an effect, for lists, settings and commands.
struct EffectInfo {
    Effect effect = Effect::figures;
    std::string_view key;         ///< e.g. "figures": what commands and the command line call it
    std::string_view name;        ///< e.g. "Shapes of the bodies"
    std::string_view description; ///< what it does, in a sentence or two
    bool built = false;           ///< whether this build has it
};

/// Every effect the program knows of, built into this build or not.
[[nodiscard]] std::span<const EffectInfo> effect_catalogue() noexcept;

/// The effect with the given key, or nothing.
[[nodiscard]] std::optional<Effect> find_effect(std::string_view key) noexcept;

/// The description of an effect.
[[nodiscard]] const EffectInfo& describe(Effect effect) noexcept;

/// Whether this build has an effect.
[[nodiscard]] bool built(Effect effect) noexcept;

/// What the effects are made from: the bodies' properties beyond their masses.
struct EffectInputs {
    std::span<const Figure> figures; ///< one per body; empty ones for point masses
    double epoch_jd_tdb = 0.0;       ///< the Julian date (TDB) of time zero
};

/// The perturbation that puts an effect into the motion of these bodies; null if this build
/// lacks the effect or none of the bodies has what it acts through (no shape, say).
[[nodiscard]] std::unique_ptr<Perturbation> make_perturbation(Effect effect, const EffectInputs& inputs);

/// A set of effects: those switched on.
class Effects {
public:
    constexpr Effects() = default;

    /// Every effect this build has: what a simulation uses unless told otherwise.
    [[nodiscard]] static Effects all_built() noexcept;

    [[nodiscard]] constexpr bool has(Effect effect) const noexcept { return (bits_ & bit(effect)) != 0; }
    constexpr Effects& set(Effect effect, bool on) noexcept {
        bits_ = on ? (bits_ | bit(effect)) : (bits_ & ~bit(effect));
        return *this;
    }
    [[nodiscard]] constexpr bool empty() const noexcept { return bits_ == 0; }

    friend constexpr bool operator==(Effects, Effects) = default;

private:
    static constexpr std::uint32_t bit(Effect effect) noexcept { return 1U << static_cast<unsigned>(effect); }
    std::uint32_t bits_ = 0;
};

} // namespace stf
