// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.spacetime;

namespace stf::view {

namespace {

// 0 below `from`, 1 above `to`, smooth between.
double smooth_step(double from, double to, double x) {
    const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

} // namespace

gfx::LatticeDescription LatticePlan::description() const {
    gfx::LatticeDescription result = layout;
    result.sources = sources;
    return result;
}

LatticePlan plan_lattice(const ViewSettings& view, std::span<const BodyInfo> bodies, std::span<const double> gm,
                         const State& shown, const gfx::OrbitCamera& camera, std::uint32_t viewport_height,
                         double gamma) {
    const FabricSettings& settings = view.fabric;
    LatticePlan plan;
    gfx::LatticeDescription& lattice = plan.layout;
    const std::size_t count = std::min({bodies.size(), gm.size(), shown.size()});

    // --- Size and level of detail: from what the camera can see -----------------------------------
    const double distance = std::max(camera.distance, 1.0e-3);
    const double radius = std::clamp(settings.lattice_extent, 0.05, 2.0) * distance;
    lattice.center = camera.focus;
    lattice.radius = radius;
    // Lines a power of two apart: between two and a half and five of them from the centre to
    // the edge. Zooming out, every other line fades away before the spacing doubles and it
    // goes: lines never jump.
    const double exponent = std::log2(radius / 2.5);
    const double whole = std::floor(exponent);
    lattice.spacing = std::exp2(whole);
    lattice.fine_strength = 1.0 - (exponent - whole);
    constexpr std::array<std::uint32_t, 3> pieces = {4, 8, 12};
    lattice.subdivisions = pieces[static_cast<std::size_t>(std::clamp(settings.detail, 0, 2))];
    lattice.opacity = std::clamp(settings.lattice_opacity, 0.0, 1.0);
    lattice.line_width = 1.5;

    // --- How hard the bodies pull ------------------------------------------------------------------
    // The real pull is millimetres to kilometres: it is exaggerated, by one factor for all
    // bodies, as far as the picture allows. No body may pull in more than half of its
    // distance from the centre (or of a little under a third of the lattice, if it is nearer
    // than that): the lattice would be drawn into a knot around it.
    const bool local = settings.frame == FieldFrame::local;
    std::vector<LatticeBody> pulling;
    std::vector<std::size_t> which;
    double exaggeration = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count; ++i) {
        if (!(gm[i] > 0.0)) {
            continue; // a test particle curves nothing
        }
        const double away = (shown.position[i] - lattice.center).norm();
        // Far outside the lattice a body pulls all of it in almost alike; see FieldFrame::local.
        const double share = local ? 1.0 - smooth_step(4.0 * radius, 16.0 * radius, away) : 1.0;
        const double real = lattice_amplitude(gm[i], 1.0, {.beta = 1.0, .gamma = gamma});
        if (share > 0.0 && real > 0.0) {
            exaggeration = std::min(exaggeration, 0.5 * std::max(away, 0.6 * radius) / share / real);
        }
        if (share < 1.0) {
            ++plan.legend.left_out;
        }
        pulling.push_back(
            {.position = shown.position[i], .amplitude = real, .radius = bodies[i].radius, .share = share});
        which.push_back(i);
    }
    if (!std::isfinite(exaggeration)) {
        exaggeration = 0.0; // nothing pulls
    }
    exaggeration *= std::clamp(settings.lattice_strength, 0.0, 4.0);
    for (LatticeBody& body : pulling) {
        body.amplitude *= exaggeration;
    }

    // --- Where the lattice is drawn ---------------------------------------------------------------
    // Its centre node is the one that is drawn at the camera's focus. The renderer is told
    // what each pull does to that node; the rest it works out from there.
    lattice.coloring = settings.lattice_color == LatticeColor::clock_slowing ? gfx::LatticeColoring::slowing
                                                                             : gfx::LatticeColoring::curvature;
    const LatticeMap map(pulling);
    const std::vector<LatticeStep> steps = map.steps(map.flat(lattice.center));
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const LatticePull& pull = map.pulls()[i];
        const std::size_t body = which[pull.body];
        // The colours. Curvature is there whoever looks, and is shown whole. Clock slowing
        // is like the pull: what a far body adds is nearly the same all over the lattice
        // and would hide the rest, so it is left out to the same degree as its pull.
        const double counted = lattice.coloring == gfx::LatticeColoring::slowing ? pulling[pull.body].share : 1.0;
        plan.sources.push_back({.center_offset = steps[i].offset,
                                .amplitude = pull.amplitude,
                                .radius = pull.radius,
                                .center_shift = steps[i].shift,
                                .position = shown.position[body],
                                .gm_over_c2 = counted * gm[body] / constants::c2});
        if (pull.amplitude > plan.legend.drawn_pull) {
            plan.legend.strongest = static_cast<int>(body);
            plan.legend.drawn_pull = pull.amplitude;
            plan.legend.real_pull = lattice_amplitude(gm[body], 1.0, {.beta = 1.0, .gamma = gamma});
        }
    }

    // --- The colours: from the range of the coloured quantity in the lattice ----------------------
    gfx::LatticeDescription probe = lattice;
    probe.sources = plan.sources;
    double lowest = std::numeric_limits<double>::infinity();
    double highest = 0.0;
    const auto look_at = [&](const Vec3& point) {
        const double value = gfx::lattice_field(probe, point);
        lowest = std::min(lowest, value);
        highest = std::max(highest, value);
    };
    // The dimmest place is usually at the edge, away from the bodies: look around.
    for (int shell = 1; shell <= 3; ++shell) {
        for (int x = -1; x <= 1; ++x) {
            for (int y = -1; y <= 1; ++y) {
                for (int z = -1; z <= 1; ++z) {
                    if (x != 0 || y != 0 || z != 0) {
                        look_at(lattice.center + (radius * shell / 3.0) * Vec3(x, y, z).normalized());
                    }
                }
            }
        }
    }
    // The brightest is at a body: at its surface as drawn (a dot hides what is nearer).
    const double per_pixel = camera.metres_per_pixel(distance, std::max<std::uint32_t>(viewport_height, 1));
    for (std::size_t i = 0; i < count; ++i) {
        if (!(gm[i] > 0.0) || (shown.position[i] - lattice.center).norm() >= radius) {
            continue;
        }
        const double drawn = std::max(bodies[i].radius * view.body_scale, view.min_body_pixels * per_pixel);
        look_at(shown.position[i] + 1.001 * drawn * Vec3::UnitZ());
    }
    if (highest > 0.0) {
        if (lattice.coloring == gfx::LatticeColoring::slowing) {
            // As on the sheet: from the shallowest place, logarithmically over three decades.
            lattice.color_floor = lowest;
            lattice.color_reference = std::max((highest - lowest) / 1000.0, 1.0e-12 * highest);
        } else {
            // Curvature falls as the cube of the distance: a logarithmic scale all the way.
            lattice.color_floor = 0.0;
            lattice.color_reference = std::max(lowest, 1.0e-12 * highest);
        }
        lattice.color_top = highest;
    }

    plan.legend.shown = true;
    plan.legend.exaggeration = exaggeration;
    plan.legend.gamma = gamma;
    plan.legend.spacing = lattice.spacing;
    plan.legend.radius = radius;
    plan.legend.color = settings.lattice_color;
    plan.legend.lowest = lowest;
    plan.legend.highest = highest;
    return plan;
}

} // namespace stf::view
