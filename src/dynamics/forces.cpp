// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <cstddef>
#include <span>

module stf.dynamics;

import stf.core;
import stf.kernels;

namespace stf {

void NewtonianGravity::accelerations(std::span<const double> gm, const State& state, Vec3Array& out) {
    const std::size_t n = state.size();
    out.resize(n);
    potential_.resize(n);

    const kernels::KernelSet& k = kernels_ != nullptr ? *kernels_ : kernels::active();
    const kernels::BodyView bodies{.gm = gm, .position = state.position.view(), .velocity = state.velocity.view()};
    k.newtonian_gravity(bodies, out.view(), potential_);
}

void PostNewtonianGravity::accelerations(std::span<const double> gm, const State& state, Vec3Array& out) {
    const std::size_t n = state.size();
    out.resize(n);
    potential_.resize(n);
    newtonian_.resize(n);
    correction_.resize(n);

    const kernels::KernelSet& k = kernels_ != nullptr ? *kernels_ : kernels::active();
    const kernels::BodyView bodies{.gm = gm, .position = state.position.view(), .velocity = state.velocity.view()};
    k.newtonian_gravity(bodies, newtonian_.view(), potential_);
    k.post_newtonian_correction(bodies, newtonian_.view(), potential_, ppn_, inverse_c2_, correction_.view());

    for (std::size_t i = 0; i < n; ++i) {
        out.x[i] = newtonian_.x[i] + correction_.x[i];
        out.y[i] = newtonian_.y[i] + correction_.y[i];
        out.z[i] = newtonian_.z[i] + correction_.z[i];
    }
}

void PerturbedGravity::accelerations(std::span<const double> gm, const State& state, Vec3Array& out) {
    law_->set_time(time());
    law_->accelerations(gm, state, out);
    for (const Perturbation* perturbation : perturbations_) {
        perturbation->add(gm, state, time(), out);
    }
}

} // namespace stf
