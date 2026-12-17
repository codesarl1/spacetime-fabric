// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cmath>

module stf.spacetime;

import stf.core;

namespace stf {

Mat4 MetricPerturbation::matrix() const {
    Mat4 h = Mat4::Zero();
    h(0, 0) = h00;
    for (int i = 0; i < 3; ++i) {
        h(0, i + 1) = h0i[i];
        h(i + 1, 0) = h0i[i];
        h(i + 1, i + 1) = hss;
    }
    return h;
}

MetricPerturbation metric_perturbation(const LocalField& field, PpnParameters ppn, double inverse_c2) {
    // w / c^2, including the post-Newtonian part of the scalar potential.
    const double w = (field.potential + field.potential_correction * inverse_c2) * inverse_c2;
    const double inverse_c3 = inverse_c2 * std::sqrt(inverse_c2);
    return {.h00 = 2.0 * w - 2.0 * ppn.beta * w * w,
            .h0i = -2.0 * (1.0 + ppn.gamma) * inverse_c3 * field.vector_potential,
            // The spatial part is needed to order 1/c^2 only.
            .hss = 2.0 * ppn.gamma * field.potential * inverse_c2};
}

double clock_rate_offset(const MetricPerturbation& metric, const Vec3& velocity, double inverse_c2) {
    // (d tau / dt)^2 = 1 - s
    const double inverse_c = std::sqrt(inverse_c2);
    const double s = metric.h00 + 2.0 * metric.h0i.dot(velocity) * inverse_c +
                     (1.0 + metric.hss) * velocity.squaredNorm() * inverse_c2;
    // 1 - sqrt(1 - s), written so that nothing cancels when s is tiny.
    return s / (1.0 + std::sqrt(1.0 - s));
}

double kretschmann_scalar(const Mat3& tidal, PpnParameters ppn, double inverse_c2) {
    return 4.0 * (1.0 + ppn.gamma * ppn.gamma) * tidal.squaredNorm() * inverse_c2 * inverse_c2;
}

} // namespace stf
