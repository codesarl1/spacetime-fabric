// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.kernels - the numerical inner loops, each available in several implementations.
//
// A "kernel set" is one implementation of every hot loop: plain scalar code (the reference),
// Eigen array expressions, and optionally SIMD libraries. Which sets exist is decided at build
// time (STF_SIMD, STF_ENABLE_*); which one is used can be chosen at run time. All sets must
// agree with the scalar reference: this is checked by tests, and the benchmark compares their
// speed, so that each integration can be judged on measurements.
module;

#include <cstddef>
#include <span>
#include <string_view>

export module stf.kernels;

import stf.core;

export namespace stf::kernels {

/// Read-only view of N point masses in structure-of-arrays layout. SI units.
struct BodyView {
    std::span<const double> gm;  ///< gravitational parameters GM [m^3/s^2]
    ConstVec3ArrayView position; ///< [m]
    ConstVec3ArrayView velocity; ///< [m/s]

    [[nodiscard]] std::size_t size() const noexcept { return gm.size(); }
};

/// Newtonian gravity of N point masses on each other:
///
///   acceleration_i = sum_{j != i} GM_j (r_j - r_i) / r_ij^3      [m/s^2]
///   potential_i    = sum_{j != i} GM_j / r_ij                    [m^2/s^2]  (positive)
///
/// The potential is the quantity the post-Newtonian terms and the clock rates need; computing
/// it here costs one extra multiplication per pair. Velocities are not read.
using NewtonianGravityFn = void (*)(const BodyView& bodies, Vec3ArrayView acceleration, std::span<double> potential);

/// First post-Newtonian correction to the accelerations of N point masses: the
/// Einstein-Infeld-Hoffmann equations in the PPN form used for the JPL ephemerides
/// (Park, Folkner, Williams & Boggs 2021, AJ 161:105, eq. 27), with the Newtonian term
/// left out. The full acceleration is `newtonian + correction`.
///
/// `newtonian` and `potential` must be the outputs of the Newtonian kernel for the same bodies.
/// `inverse_c2` is 1/c^2; the correction is exactly proportional to it.
///
/// Keeping the correction separate from the Newtonian term (it is ~1e-8 of it in the solar
/// system) means it is computed to full relative precision instead of being lost in the
/// rounding of a sum dominated by the Newtonian part.
using PostNewtonianCorrectionFn = void (*)(const BodyView& bodies, ConstVec3ArrayView newtonian,
                                           std::span<const double> potential, PpnParameters ppn, double inverse_c2,
                                           Vec3ArrayView correction);

/// The sources of a gravitational field, for evaluating it at arbitrary points.
struct SourceView {
    std::span<const double> gm;  ///< gravitational parameters GM [m^3/s^2]
    ConstVec3ArrayView position; ///< [m]
    /// A source with GM = 0 produces no field anywhere, including at its own position.
    ///
    /// Radii [m]: one per source, or empty for point masses. Inside a source with a radius the
    /// field is that of a sphere of uniform density, which keeps it finite for drawing; the
    /// dynamics never evaluate the field there.
    std::span<const double> radius;

    [[nodiscard]] std::size_t size() const noexcept { return gm.size(); }
};

/// The Newtonian potential of the sources at many points:
///
///   potential(x) = sum_A GM_A / |x - x_A|                         [m^2/s^2]  (positive)
///
/// and inside a source of radius R:  GM (3 R^2 - r^2) / (2 R^3).
///
/// Divided by c^2 this is the fraction by which a clock at rest at x runs slow, the quantity
/// the fabric shows as depth.
using FieldPotentialFn = void (*)(const SourceView& sources, ConstVec3ArrayView points, std::span<double> potential);

/// The gradient of that potential, which is the Newtonian acceleration of a test particle:
///
///   gradient(x) = -sum_A GM_A (x - x_A) / |x - x_A|^3             [m/s^2]
///
/// and inside a source of radius R:  -GM (x - x_A) / R^3.
using FieldGradientFn = void (*)(const SourceView& sources, ConstVec3ArrayView points, Vec3ArrayView gradient);

/// The tidal tensor E_ij = -d^2 potential / dx_i dx_j, the relative acceleration of
/// neighbouring free particles per unit separation:
///
///   tidal(x) = sum_A GM_A (delta_ij - 3 n_i n_j) / r^3            [1/s^2]
///
/// with n the unit vector from the source to x; inside a source of radius R:
/// GM delta_ij / R^3. It is the leading part of the curvature of spacetime.
using FieldTidalFn = void (*)(const SourceView& sources, ConstVec3ArrayView points, SymTensorArrayView tidal);

/// The instruction set an implementation runs on, as its library names it ("NEON", "AVX2").
using InstructionsFn = const char* (*)() noexcept;

/// One implementation of every kernel.
struct KernelSet {
    std::string_view name;
    /// What the implementation runs on. For a library that chooses when the program runs
    /// (Highway), what it chose on this machine.
    InstructionsFn instructions = nullptr;
    NewtonianGravityFn newtonian_gravity = nullptr;
    PostNewtonianCorrectionFn post_newtonian_correction = nullptr;
    FieldPotentialFn field_potential = nullptr;
    FieldGradientFn field_gradient = nullptr;
    FieldTidalFn field_tidal = nullptr;
};

/// Every kernel set compiled into this build. The scalar reference is always first.
[[nodiscard]] std::span<const KernelSet> available() noexcept;

/// The kernel set with the given name, or nullptr if this build does not contain it.
[[nodiscard]] const KernelSet* find(std::string_view name) noexcept;

/// The scalar reference implementation.
[[nodiscard]] const KernelSet& reference() noexcept;

/// The kernel set used by default: the one chosen with STF_SIMD, until set_active() chooses another.
[[nodiscard]] const KernelSet& active() noexcept;

/// Makes the named kernel set the default. Returns false (and changes nothing) if this build
/// does not contain it.
bool set_active(std::string_view name) noexcept;

} // namespace stf::kernels

// Implementations, defined in the module's implementation units.
namespace stf::kernels::detail {

void newtonian_gravity_scalar(const BodyView&, Vec3ArrayView, std::span<double>);
void post_newtonian_correction_scalar(const BodyView&, ConstVec3ArrayView, std::span<const double>, PpnParameters,
                                      double, Vec3ArrayView);

void newtonian_gravity_eigen(const BodyView&, Vec3ArrayView, std::span<double>);
void post_newtonian_correction_eigen(const BodyView&, ConstVec3ArrayView, std::span<const double>, PpnParameters,
                                     double, Vec3ArrayView);

void field_potential_scalar(const SourceView&, ConstVec3ArrayView, std::span<double>);
void field_gradient_scalar(const SourceView&, ConstVec3ArrayView, Vec3ArrayView);
void field_tidal_scalar(const SourceView&, ConstVec3ArrayView, SymTensorArrayView);

void field_potential_eigen(const SourceView&, ConstVec3ArrayView, std::span<double>);
void field_gradient_eigen(const SourceView&, ConstVec3ArrayView, Vec3ArrayView);
void field_tidal_eigen(const SourceView&, ConstVec3ArrayView, SymTensorArrayView);

const char* instructions_scalar() noexcept;
const char* instructions_eigen() noexcept;

// The sets written with SIMD libraries (simd_glue.cpp); defined only in builds that have them.
void newtonian_gravity_highway(const BodyView&, Vec3ArrayView, std::span<double>);
void post_newtonian_correction_highway(const BodyView&, ConstVec3ArrayView, std::span<const double>, PpnParameters,
                                       double, Vec3ArrayView);
void field_potential_highway(const SourceView&, ConstVec3ArrayView, std::span<double>);
void field_gradient_highway(const SourceView&, ConstVec3ArrayView, Vec3ArrayView);
void field_tidal_highway(const SourceView&, ConstVec3ArrayView, SymTensorArrayView);
const char* instructions_highway() noexcept;

void newtonian_gravity_xsimd(const BodyView&, Vec3ArrayView, std::span<double>);
void post_newtonian_correction_xsimd(const BodyView&, ConstVec3ArrayView, std::span<const double>, PpnParameters,
                                     double, Vec3ArrayView);
void field_potential_xsimd(const SourceView&, ConstVec3ArrayView, std::span<double>);
void field_gradient_xsimd(const SourceView&, ConstVec3ArrayView, Vec3ArrayView);
void field_tidal_xsimd(const SourceView&, ConstVec3ArrayView, SymTensorArrayView);
const char* instructions_xsimd() noexcept;

/// Per-source constants of the uniform-sphere interior, computed identically by every
/// implementation so that their results can agree bit for bit.
struct Interior {
    double radius2 = 0.0;       ///< R^2; zero for a point mass, which has no interior
    double three_radius2 = 0.0; ///< 3 R^2
    double gm_over_2r3 = 0.0;   ///< GM / (2 R^3)
    double gm_over_r3 = 0.0;    ///< GM / R^3
};

[[nodiscard]] inline Interior interior_of(const SourceView& sources, std::size_t a) noexcept {
    const double radius = sources.radius.empty() ? 0.0 : sources.radius[a];
    if (!(radius > 0.0)) {
        return {};
    }
    const double radius2 = radius * radius;
    const double gm_over_r3 = sources.gm[a] / (radius2 * radius);
    return {
        .radius2 = radius2, .three_radius2 = 3.0 * radius2, .gm_over_2r3 = 0.5 * gm_over_r3, .gm_over_r3 = gm_over_r3};
}

} // namespace stf::kernels::detail
