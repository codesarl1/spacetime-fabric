// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <span>
#include <string_view>
#include <utility>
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

    /// The instant the next accelerations are for [s since time zero, the scenario's epoch].
    /// The integrators set it before each evaluation; laws of point masses do not depend on
    /// it, but the shape of a body turns with time.
    void set_time(double seconds) noexcept { time_ = seconds; }
    [[nodiscard]] double time() const noexcept { return time_; }

protected:
    ForceModel() = default;
    ForceModel(const ForceModel&) = default;
    ForceModel& operator=(const ForceModel&) = default;

private:
    double time_ = 0.0;
};

/// An acceleration of the bodies beyond the pull of point masses, added to that of a law of
/// gravity: the shapes of the bodies, say. Each is a separate model that can be left out.
/// It depends on the state and the time alone and changes nothing in itself, so that one
/// can serve several simulations, also on several threads.
class Perturbation {
public:
    virtual ~Perturbation() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    /// Adds the accelerations [m/s^2] this gives the bodies at `time` [s since time zero] to
    /// `acceleration`.
    virtual void add(std::span<const double> gm, const State& state, double time, Vec3Array& acceleration) const = 0;

    /// The potential energy it adds, times G [m^5/s^4], for the conserved energy; zero for
    /// one that has none.
    [[nodiscard]] virtual double energy(std::span<const double> /*gm*/, const State& /*state*/, double /*time*/) const {
        return 0.0;
    }

protected:
    Perturbation() = default;
    Perturbation(const Perturbation&) = default;
    Perturbation& operator=(const Perturbation&) = default;
};

/// A law of gravity with perturbations added to it. Neither is owned: both must outlive this.
class PerturbedGravity final : public ForceModel {
public:
    explicit PerturbedGravity(ForceModel& law) : law_(&law) {}

    [[nodiscard]] std::string_view name() const noexcept override { return law_->name(); }
    void accelerations(std::span<const double> gm, const State& state, Vec3Array& out) override;

    void set_law(ForceModel& law) noexcept { law_ = &law; }
    [[nodiscard]] ForceModel& law() const noexcept { return *law_; }
    /// The perturbations, in the order they are added.
    void set_perturbations(std::vector<const Perturbation*> perturbations) {
        perturbations_ = std::move(perturbations);
    }
    [[nodiscard]] std::span<const Perturbation* const> perturbations() const noexcept { return perturbations_; }

private:
    ForceModel* law_;
    std::vector<const Perturbation*> perturbations_;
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
