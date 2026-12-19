// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

export module stf.spacetime:metric;

import stf.core;
import :field;

export namespace stf {

/// The metric of spacetime at a point, as its difference from flat spacetime:
/// h = g - diag(-1, 1, 1, 1) in coordinates (ct, x, y, z).
///
/// The difference is what is stored, because in the solar system it is about 1e-8 and would
/// lose eight digits if kept as 1 + h. All components are dimensionless.
struct MetricPerturbation {
    double h00 = 0.0;        ///< time-time:   2 w / c^2 - 2 beta w^2 / c^4
    Vec3 h0i = Vec3::Zero(); ///< time-space:  -2 (1 + gamma) w_i / c^3
    double hss = 0.0;        ///< space-space: h_ij = hss delta_ij, hss = 2 gamma w / c^2

    /// The full 4x4 array h_mu_nu, index 0 = time.
    [[nodiscard]] Mat4 matrix() const;
};

/// The metric at the point where `field` was evaluated.
[[nodiscard]] MetricPerturbation metric_perturbation(const LocalField& field, PpnParameters ppn = {},
                                                     double inverse_c2 = 1.0 / constants::c2);

/// How much slower than coordinate time a clock runs that moves through the point with
/// coordinate velocity `velocity` [m/s]:
///
///   1 - d(tau)/dt = 1 - sqrt(-g_00 - 2 g_0i v^i / c - g_ij v^i v^j / c^2)
///
/// To first order this is (w + v^2/2) / c^2: gravitational plus velocity time dilation. It is
/// evaluated without cancellation, so tiny values keep full precision. The metric is that of a
/// weak field (GM / (c^2 r) much less than 1): close to a black hole, within a few times
/// GM / c^2, the result means nothing, and it is not a number where the root is of one below 0.
[[nodiscard]] double clock_rate_offset(const MetricPerturbation& metric, const Vec3& velocity = Vec3::Zero(),
                                       double inverse_c2 = 1.0 / constants::c2);

/// The Kretschmann scalar K = R_abcd R^abcd [1/m^4], a coordinate-independent measure of how
/// strongly spacetime is curved, to leading order in the weak field outside matter:
///
///   K = 4 (1 + gamma^2) E_ij E_ij / c^4
///
/// For general relativity and a single mass this is 48 (GM)^2 / (c^4 r^6): the exact value
/// for a Schwarzschild black hole when r is its areal radius (the circumference of a circle
/// around it over 2 pi). Here r is the harmonic distance, which differs from that by GM/c^2,
/// so the two agree to leading order in GM/(rc^2), as everything here does.
[[nodiscard]] double kretschmann_scalar(const Mat3& tidal, PpnParameters ppn = {},
                                        double inverse_c2 = 1.0 / constants::c2);

} // namespace stf
