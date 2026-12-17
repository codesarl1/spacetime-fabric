// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cassert>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

module stf.spacetime;

import stf.core;
import stf.kernels;

namespace stf {

namespace {

const kernels::KernelSet& choose(const kernels::KernelSet* kernels) {
    return kernels != nullptr ? *kernels : kernels::active();
}

} // namespace

void evaluate_potential(const FieldSources& sources, ConstVec3ArrayView points, std::span<double> potential,
                        const kernels::KernelSet* kernels) {
    choose(kernels).field_potential(sources.kernel_view(), points, potential);
}

void evaluate_gradient(const FieldSources& sources, ConstVec3ArrayView points, Vec3ArrayView gradient,
                       const kernels::KernelSet* kernels) {
    choose(kernels).field_gradient(sources.kernel_view(), points, gradient);
}

void evaluate_tidal(const FieldSources& sources, ConstVec3ArrayView points, SymTensorArrayView tidal,
                    const kernels::KernelSet* kernels) {
    choose(kernels).field_tidal(sources.kernel_view(), points, tidal);
}

LocalField local_field(const FieldSources& sources, const Vec3& point, PpnParameters ppn) {
    const std::size_t n = sources.size();
    assert(sources.position.size() == n);
    assert(sources.velocity.size() == n || sources.velocity.size() == 0);
    assert(sources.radius.size() == n || sources.radius.empty());

    LocalField field;

    // Newtonian part, through the same kernels that evaluate the field for drawing. The
    // reference implementation is used: all kernel sets give identical bits for these.
    {
        const kernels::KernelSet& kernels = kernels::reference();
        const double px = point.x();
        const double py = point.y();
        const double pz = point.z();
        const ConstVec3ArrayView one_point = {std::span(&px, 1), std::span(&py, 1), std::span(&pz, 1)};

        kernels.field_potential(sources.kernel_view(), one_point, std::span(&field.potential, 1));

        double gx = 0.0;
        double gy = 0.0;
        double gz = 0.0;
        kernels.field_gradient(sources.kernel_view(), one_point,
                               {std::span(&gx, 1), std::span(&gy, 1), std::span(&gz, 1)});
        field.gradient = Vec3(gx, gy, gz);

        double xx = 0.0;
        double xy = 0.0;
        double xz = 0.0;
        double yy = 0.0;
        double yz = 0.0;
        double zz = 0.0;
        kernels.field_tidal(sources.kernel_view(), one_point,
                            {std::span(&xx, 1), std::span(&xy, 1), std::span(&xz, 1), std::span(&yy, 1),
                             std::span(&yz, 1), std::span(&zz, 1)});
        field.tidal << xx, xy, xz, xy, yy, yz, xz, yz, zz;
    }

    if (n == 0) {
        return field;
    }

    // The bodies' pull on each other, which the post-Newtonian part of the potential needs.
    Vec3Array acceleration(n);
    std::vector<double> mutual_potential(n);
    {
        // The Newtonian kernel does not read velocities; any view of the right size will do.
        const kernels::BodyView bodies = {.gm = sources.gm, .position = sources.position, .velocity = sources.position};
        kernels::reference().newtonian_gravity(bodies, acceleration.view(), mutual_potential);
    }

    const bool moving = sources.velocity.size() == n;
    for (std::size_t a = 0; a < n; ++a) {
        const Vec3 d = point - Vec3(sources.position.x[a], sources.position.y[a], sources.position.z[a]);
        const Vec3 v =
            moving ? Vec3(sources.velocity.x[a], sources.velocity.y[a], sources.velocity.z[a]) : Vec3(Vec3::Zero());
        const double r2 = d.squaredNorm();
        const double radius = sources.radius.empty() ? 0.0 : sources.radius[a];

        // GM/r, and 1/r^2 for the direction-dependent term; inside the body their smooth
        // continuations (drawing only).
        double gm_over_r = 0.0;
        double inverse_r2 = 0.0;
        if (r2 < radius * radius) {
            gm_over_r = sources.gm[a] * (3.0 * radius * radius - r2) / (2.0 * radius * radius * radius);
            inverse_r2 = 1.0 / (radius * radius);
        } else {
            gm_over_r = sources.gm[a] / std::sqrt(r2);
            inverse_r2 = 1.0 / r2;
        }
        if (sources.gm[a] == 0.0) {
            continue; // a massless body produces no field, even at its own position
        }

        field.vector_potential += gm_over_r * v;

        const double d_dot_v = d.dot(v);
        field.potential_correction +=
            gm_over_r * ((1.0 + ppn.gamma) * v.squaredNorm() - (2.0 * ppn.beta - 1.0) * mutual_potential[a] -
                         0.5 * d_dot_v * d_dot_v * inverse_r2 - 0.5 * d.dot(acceleration[a]));
    }
    return field;
}

} // namespace stf
