// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

module stf.spacetime;

import stf.core;

namespace stf {

double SheetMapping::depth(double slowing_value) const {
    const double x = std::max(0.0, (slowing_value - floor) / reference);
    return depth_scale * (transform == DepthTransform::linear ? x : std::log1p(x));
}

double SheetMapping::slowing(double depth_value) const {
    const double y = std::max(0.0, depth_value) / depth_scale;
    return floor + reference * (transform == DepthTransform::linear ? y : std::expm1(y));
}

SheetMapping fit_sheet_mapping(DepthTransform transform, double min_slowing, double max_slowing, double max_depth,
                               double dynamic_range) {
    assert(max_depth > 0.0 && dynamic_range > 0.0);
    // A flat field (or bad input) would give a zero range; any positive reference then draws
    // a flat sheet.
    const double range = max_slowing > min_slowing ? max_slowing - min_slowing : 1.0;

    SheetMapping mapping;
    mapping.transform = transform;
    mapping.floor = min_slowing;
    if (transform == DepthTransform::linear) {
        mapping.reference = range;
        mapping.depth_scale = max_depth;
    } else {
        mapping.reference = range / dynamic_range;
        mapping.depth_scale = max_depth / std::log1p(dynamic_range);
    }
    return mapping;
}

Vec3 lattice_displacement(const FieldSources& sources, const Vec3& point, double exaggeration, PpnParameters ppn,
                          double inverse_c2) {
    Vec3 displacement = Vec3::Zero();
    for (std::size_t a = 0; a < sources.size(); ++a) {
        const Vec3 d = point - Vec3(sources.position.x[a], sources.position.y[a], sources.position.z[a]);
        const double r2 = d.squaredNorm();
        if (r2 == 0.0) {
            continue; // at the centre nothing is displaced (for a point mass the direction is undefined)
        }
        const double amplitude = exaggeration * 1.5 * ppn.gamma * sources.gm[a] * inverse_c2;
        const double radius = sources.radius.empty() ? 0.0 : sources.radius[a];
        const double radius2 = radius * radius;
        const double r = std::sqrt(r2);
        // u = -amplitude * shape * d / r
        const double shape = r2 < radius2 ? (r / radius) * (1.0 - r2 / (5.0 * radius2)) : 1.0 - radius2 / (5.0 * r2);
        displacement -= (amplitude * shape / r) * d;
    }
    return displacement;
}

// --- The lattice as it is drawn -------------------------------------------------------------------

namespace {

// Newton's method stops when a step no longer changes the answer.
constexpr double converged = 4.0e-16;

// What is known of one node around one body.
struct Radial {
    double drawn = 0.0; // r: the distance it is drawn at
    double shift = 0.0; // rho - r
    double slope = 1.0; // dr / drho
};

// For amplitude a > 0 and rho > 0.
Radial radial(double rho, double a, double radius) {
    const double rho3 = rho * rho * rho;
    Radial result;
    double excess = 0.0; // rho^3 - r^3
    double r = 0.0;
    if (radius > 0.0 && rho3 < radius * radius * (radius + 2.4 * a)) {
        // Inside the body: r^3 (1 + 3 a / R) - 3 a r^5 / (5 R^3) = rho^3. The left side rises
        // and curves upwards all the way to the surface, so Newton's method started above the
        // answer comes down to it without overshooting. This start is above it: the left side
        // is at least r^3 (1 + 2.4 a / R).
        const double k = 1.0 + 3.0 * a / radius;
        const double radius3 = radius * radius * radius;
        r = std::min(radius, rho / std::cbrt(1.0 + 2.4 * a / radius));
        for (int i = 0; i < 100; ++i) {
            const double r2 = r * r;
            const double step =
                (r * r2 * (k - 0.6 * a * r2 / radius3) - rho3) / (r2 * (3.0 * k - 3.0 * a * r2 / radius3));
            r -= step;
            if (std::abs(step) <= converged * r) {
                break;
            }
        }
        excess = 3.0 * a * r * r * r * (1.0 - r * r / (5.0 * radius * radius)) / radius;
        result.slope = rho * rho / (r * r * (k - a * r * r / radius3));
    } else {
        // Outside: r^3 + 3 a r^2 = rho^3 + 3 a R^2 / 5. The same holds, and each term on the
        // left alone bounds r from above.
        const double c = rho3 + 0.6 * a * radius * radius;
        r = std::min(std::cbrt(c), std::sqrt(c / (3.0 * a)));
        for (int i = 0; i < 100; ++i) {
            const double step = (r * r * (r + 3.0 * a) - c) / (3.0 * r * (r + 2.0 * a));
            r -= step;
            if (std::abs(step) <= converged * r) {
                break;
            }
        }
        excess = 3.0 * a * (r * r - 0.2 * radius * radius);
        result.slope = rho * rho / (r * (r + 2.0 * a));
    }
    result.drawn = r;
    // rho - r from rho^3 - r^3, not by subtracting: far from the body the two are nearly equal.
    result.shift = excess / (rho * rho + rho * r + r * r);
    return result;
}

// Where one pull puts the node at `flat`.
Vec3 pulled(const LatticePull& pull, const Vec3& flat) {
    const Vec3 offset = flat - pull.center;
    const double rho = offset.norm();
    if (!(pull.amplitude > 0.0) || !(rho > 0.0)) {
        return flat;
    }
    return flat - (radial(rho, pull.amplitude, pull.radius).shift / rho) * offset;
}

// The node that the pull puts at `position`.
Vec3 released(const LatticePull& pull, const Vec3& position) {
    const Vec3 offset = position - pull.center;
    const double r = offset.norm();
    if (!(pull.amplitude > 0.0) || !(r > 0.0)) {
        return position;
    }
    return position + (lattice_shift_at(r, pull.amplitude, pull.radius) / r) * offset;
}

} // namespace

double lattice_amplitude(double gm, double exaggeration, PpnParameters ppn, double inverse_c2) {
    return exaggeration * 1.5 * ppn.gamma * gm * inverse_c2;
}

double lattice_shift(double flat_distance, double amplitude, double body_radius) {
    if (!(amplitude > 0.0) || !(flat_distance > 0.0)) {
        return 0.0;
    }
    return radial(flat_distance, amplitude, body_radius).shift;
}

double lattice_shift_at(double distance, double amplitude, double body_radius) {
    if (!(amplitude > 0.0) || !(distance > 0.0)) {
        return 0.0;
    }
    const double r = distance;
    const double excess =
        r < body_radius ? 3.0 * amplitude * r * r * r * (1.0 - r * r / (5.0 * body_radius * body_radius)) / body_radius
                        : 3.0 * amplitude * (r * r - 0.2 * body_radius * body_radius);
    const double rho = std::cbrt(r * r * r + excess);
    return excess / (rho * rho + rho * r + r * r);
}

LatticeMap::LatticeMap(std::span<const LatticeBody> bodies) : bodies_(bodies.begin(), bodies.end()) {
    std::vector<std::size_t> order(bodies_.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order,
                             [&](std::size_t a, std::size_t b) { return bodies_[a].amplitude > bodies_[b].amplitude; });

    // From the heaviest, whose pull comes last and which therefore pulls towards where it
    // is. Each lighter one has to pull towards the place that the heavier ones will carry to
    // where it is: its position with their pulls taken back, the last pull first.
    pulls_.reserve(bodies_.size());
    for (const std::size_t body : order) {
        Vec3 center = bodies_[body].position;
        for (const LatticePull& heavier : pulls_) {
            center = released(heavier, center);
        }
        pulls_.push_back({.body = body,
                          .center = center,
                          .amplitude = bodies_[body].amplitude * std::clamp(bodies_[body].share, 0.0, 1.0),
                          .radius = bodies_[body].radius});
    }
    std::ranges::reverse(pulls_);
}

Vec3 LatticeMap::drawn(const Vec3& flat) const {
    Vec3 node = flat;
    for (const LatticePull& pull : pulls_) {
        node = pulled(pull, node);
    }
    return node;
}

std::vector<LatticeStep> LatticeMap::steps(const Vec3& flat) const {
    std::vector<LatticeStep> steps;
    steps.reserve(pulls_.size());
    Vec3 node = flat;
    for (const LatticePull& pull : pulls_) {
        const Vec3 offset = node - pull.center;
        steps.push_back({.offset = offset, .shift = lattice_shift(offset.norm(), pull.amplitude, pull.radius)});
        node = pulled(pull, node);
    }
    return steps;
}

Vec3 LatticeMap::flat(const Vec3& position) const {
    Vec3 node = position;
    for (std::size_t i = pulls_.size(); i-- > 0;) {
        node = released(pulls_[i], node);
    }
    return node;
}

} // namespace stf
