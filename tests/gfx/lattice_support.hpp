// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Helpers shared by the tests of the lattice: descriptions of lattices among bodies.
#pragma once

#include <Eigen/Core>

#include <cstddef>
#include <vector>

import stf.core;
import stf.gfx;
import stf.spacetime;

namespace stf::test {

/// A body as a test gives it.
struct LatticeTestBody {
    Vec3 position = Vec3::Zero();
    double gm = 0.0;     ///< [m^3/s^2]
    double radius = 0.0; ///< [m]
    double share = 1.0;  ///< of its pull that is applied
};

/// A lattice among bodies, and what the renderer is told about it.
struct LatticeSetup {
    LatticeMap map;                          ///< where nodes are drawn, in double precision
    Vec3 flat_center = Vec3::Zero();         ///< the place in the flat lattice of its centre node
    std::vector<gfx::LatticeSource> sources; ///< what the description refers to
    gfx::LatticeDescription description;

    /// Where the node `flat` (relative to the centre, in flat space) is drawn [m].
    [[nodiscard]] Vec3 drawn(const Vec3& flat) const { return map.drawn(flat_center + flat); }
};

/// A lattice of the given radius and spacing whose centre node is drawn at `center`, among
/// `bodies` pulling `exaggeration` times as hard as they do.
inline LatticeSetup make_lattice(const std::vector<LatticeTestBody>& bodies, const Vec3& center, double radius,
                                 double spacing, double exaggeration) {
    std::vector<LatticeBody> pulling;
    for (const LatticeTestBody& body : bodies) {
        pulling.push_back({.position = body.position,
                           .amplitude = lattice_amplitude(body.gm, exaggeration),
                           .radius = body.radius,
                           .share = body.share});
    }
    LatticeSetup setup;
    setup.map = LatticeMap(pulling);
    setup.flat_center = setup.map.flat(center);
    const std::vector<LatticeStep> steps = setup.map.steps(setup.flat_center);
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const LatticePull& pull = setup.map.pulls()[i];
        setup.sources.push_back({.center_offset = steps[i].offset,
                                 .amplitude = pull.amplitude,
                                 .radius = pull.radius,
                                 .center_shift = steps[i].shift,
                                 .position = bodies[pull.body].position,
                                 .gm_over_c2 = bodies[pull.body].gm / constants::c2});
    }
    setup.description.center = center;
    setup.description.radius = radius;
    setup.description.spacing = spacing;
    return setup;
}

/// The description with its sources: valid while `setup` is alive and unchanged.
inline gfx::LatticeDescription described(const LatticeSetup& setup) {
    gfx::LatticeDescription description = setup.description;
    description.sources = setup.sources;
    return description;
}

} // namespace stf::test
