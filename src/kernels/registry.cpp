// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The list of kernel sets compiled into this build, and the one in use.
module;

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <string_view>

module stf.kernels;

namespace stf::kernels {

namespace {

constexpr std::array kernel_sets{
    KernelSet{
        .name = "scalar",
        .instructions = &detail::instructions_scalar,
        .newtonian_gravity = &detail::newtonian_gravity_scalar,
        .post_newtonian_correction = &detail::post_newtonian_correction_scalar,
        .field_potential = &detail::field_potential_scalar,
        .field_gradient = &detail::field_gradient_scalar,
        .field_tidal = &detail::field_tidal_scalar,
    },
    KernelSet{
        .name = "eigen",
        .instructions = &detail::instructions_eigen,
        .newtonian_gravity = &detail::newtonian_gravity_eigen,
        .post_newtonian_correction = &detail::post_newtonian_correction_eigen,
        .field_potential = &detail::field_potential_eigen,
        .field_gradient = &detail::field_gradient_eigen,
        .field_tidal = &detail::field_tidal_eigen,
    },
#if STF_HAVE_HIGHWAY
    KernelSet{
        .name = "highway",
        .instructions = &detail::instructions_highway,
        .newtonian_gravity = &detail::newtonian_gravity_highway,
        .post_newtonian_correction = &detail::post_newtonian_correction_highway,
        .field_potential = &detail::field_potential_highway,
        .field_gradient = &detail::field_gradient_highway,
        .field_tidal = &detail::field_tidal_highway,
    },
#endif
#if STF_HAVE_XSIMD
    KernelSet{
        .name = "xsimd",
        .instructions = &detail::instructions_xsimd,
        .newtonian_gravity = &detail::newtonian_gravity_xsimd,
        .post_newtonian_correction = &detail::post_newtonian_correction_xsimd,
        .field_potential = &detail::field_potential_xsimd,
        .field_gradient = &detail::field_gradient_xsimd,
        .field_tidal = &detail::field_tidal_xsimd,
    },
#endif
};

std::size_t index_of(std::string_view name) noexcept {
    for (std::size_t i = 0; i < kernel_sets.size(); ++i) {
        if (kernel_sets[i].name == name) {
            return i;
        }
    }
    return kernel_sets.size();
}

std::atomic<std::size_t>& active_index() noexcept {
    // STF_DEFAULT_KERNEL_SET comes from the STF_SIMD build switch. If that variant is not in
    // this build (which the build system prevents), fall back to the scalar reference.
    static std::atomic<std::size_t> index{[] {
        const std::size_t wanted = index_of(STF_DEFAULT_KERNEL_SET);
        return wanted < kernel_sets.size() ? wanted : std::size_t{0};
    }()};
    return index;
}

} // namespace

std::span<const KernelSet> available() noexcept {
    return kernel_sets;
}

const KernelSet* find(std::string_view name) noexcept {
    const std::size_t index = index_of(name);
    return index < kernel_sets.size() ? &kernel_sets[index] : nullptr;
}

const KernelSet& reference() noexcept {
    return kernel_sets.front();
}

const KernelSet& active() noexcept {
    return kernel_sets[active_index().load(std::memory_order_relaxed)];
}

bool set_active(std::string_view name) noexcept {
    const std::size_t index = index_of(name);
    if (index >= kernel_sets.size()) {
        return false;
    }
    active_index().store(index, std::memory_order_relaxed);
    return true;
}

} // namespace stf::kernels
