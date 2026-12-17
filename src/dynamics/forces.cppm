// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <span>
#include <string_view>
#include <vector>

export module stf.dynamics:forces;

import stf.core;
import stf.kernels;
import :state;

export namespace stf {

/// Something that turns a state into accelerations.
class ForceModel {
public:
    virtual ~ForceModel() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    /// Accelerations [m/s^2] of all bodies. `gm` holds the gravitational parameter GM
    /// [m^3/s^2] of each body; a body with GM = 0 is a test particle.
    ///
    /// Bodies are point masses and nothing is softened: two bodies at the same position are
    /// outside the model.
    virtual void accelerations(std::span<const double> gm, const State& state, Vec3Array& out) = 0;

protected:
    ForceModel() = default;
    ForceModel(const ForceModel&) = default;
    ForceModel& operator=(const ForceModel&) = default;
};

/// Newton's law of gravitation between point masses.
class NewtonianGravity final : public ForceModel {
public:
    /// With `kernels` null, the currently active kernel set is used at each call.
    explicit NewtonianGravity(const kernels::KernelSet* kernels = nullptr) : kernels_(kernels) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "Newtonian"; }
    void accelerations(std::span<const double> gm, const State& state, Vec3Array& out) override;

private:
    const kernels::KernelSet* kernels_;
    std::vector<double> potential_;
};

/// General relativity at first post-Newtonian order for point masses: the
/// Einstein-Infeld-Hoffmann equations in the PPN form used for the JPL DE440/441 ephemerides
/// (Park et al. 2021, AJ 161:105, eq. 27). The neglected terms are of second post-Newtonian
/// order, about 1e-16 of the Newtonian acceleration in the solar system.
class PostNewtonianGravity final : public ForceModel {
public:
    explicit PostNewtonianGravity(PpnParameters ppn = {}, double speed_of_light = constants::c,
                                  const kernels::KernelSet* kernels = nullptr)
        : ppn_(ppn), inverse_c2_(1.0 / (speed_of_light * speed_of_light)), kernels_(kernels) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "Post-Newtonian (EIH)"; }
    void accelerations(std::span<const double> gm, const State& state, Vec3Array& out) override;

    [[nodiscard]] PpnParameters ppn() const noexcept { return ppn_; }
    void set_ppn(PpnParameters ppn) noexcept { ppn_ = ppn; }
    [[nodiscard]] double inverse_c2() const noexcept { return inverse_c2_; }

private:
    PpnParameters ppn_;
    double inverse_c2_;
    const kernels::KernelSet* kernels_;
    std::vector<double> potential_;
    Vec3Array newtonian_;
    Vec3Array correction_;
};

} // namespace stf
