// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>
#include <span>

export module stf.spacetime:field;

import stf.core;
import stf.kernels;

export namespace stf {

/// The bodies that produce the field. SI units.
struct FieldSources {
    std::span<const double> gm;  ///< gravitational parameters GM [m^3/s^2]
    ConstVec3ArrayView position; ///< [m]
    ConstVec3ArrayView velocity; ///< [m/s]; may be empty, meaning all at rest
    /// Radii [m]; may be empty, meaning point masses. Inside a body with a radius the field is
    /// that of a uniform sphere, so that it can be drawn; this is not a model of its interior.
    std::span<const double> radius;

    [[nodiscard]] std::size_t size() const noexcept { return gm.size(); }
    [[nodiscard]] kernels::SourceView kernel_view() const noexcept {
        return {.gm = gm, .position = position, .radius = radius};
    }
};

/// The Newtonian potential w = sum GM/r [m^2/s^2] at many points. `kernels` selects the
/// implementation; null means the active kernel set.
void evaluate_potential(const FieldSources& sources, ConstVec3ArrayView points, std::span<double> potential,
                        const kernels::KernelSet* kernels = nullptr);

/// Its gradient [m/s^2] at many points: the Newtonian acceleration of a test particle.
void evaluate_gradient(const FieldSources& sources, ConstVec3ArrayView points, Vec3ArrayView gradient,
                       const kernels::KernelSet* kernels = nullptr);

/// The tidal tensor E_ij = -d^2 w / dx_i dx_j [1/s^2] at many points.
void evaluate_tidal(const FieldSources& sources, ConstVec3ArrayView points, SymTensorArrayView tidal,
                    const kernels::KernelSet* kernels = nullptr);

/// The potentials of the metric and their derivatives at one point.
struct LocalField {
    /// Newtonian potential, sum of GM/r [m^2/s^2]. Positive; larger means deeper in the well.
    double potential = 0.0;
    /// Its gradient [m/s^2]: the Newtonian acceleration of a free particle at rest.
    Vec3 gradient = Vec3::Zero();
    /// Tidal tensor E_ij = -d^2 potential / dx_i dx_j [1/s^2].
    Mat3 tidal = Mat3::Zero();
    /// Vector potential w_i = sum of GM v_i / r [m^3/s^3]: the "gravitomagnetic" field of
    /// moving masses, the source of frame dragging.
    Vec3 vector_potential = Vec3::Zero();
    /// Post-Newtonian part of the scalar potential [m^4/s^4]: the full potential of the metric
    /// is  w = potential + potential_correction / c^2.
    double potential_correction = 0.0;
};

/// Evaluates the field at one point.
///
/// The post-Newtonian part of the scalar potential is, for point masses in harmonic
/// coordinates (IAU 2000 Resolution B1.5, extended to PPN parameters beta and gamma),
///
///   potential_correction = sum_A (GM_A / r_A) [ (1 + gamma) v_A^2 - (2 beta - 1) sum_{B != A} GM_B / r_AB
///                                               - (n_A . v_A)^2 / 2 - (x - x_A) . a_A / 2 ]
///
/// with r_A the distance from body A to the point, n_A the unit vector from A to the point and
/// a_A the Newtonian acceleration of A due to the other bodies.
[[nodiscard]] LocalField local_field(const FieldSources& sources, const Vec3& point, PpnParameters ppn = {});

} // namespace stf
