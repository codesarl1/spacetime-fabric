// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <span>

export module stf.dynamics:invariants;

import stf.core;
import :state;

export namespace stf {

/// Quantities that the equations of motion conserve. Watching them is how the simulation
/// monitors its own accuracy.
///
/// Every mass-weighted quantity is multiplied by the gravitational constant G, i.e. computed
/// with GM in place of the mass, because the products GM are known to ten digits and the masses
/// only to five. Divide by constants::G to display kilograms, joules, and so on.
struct Invariants {
    double energy = 0.0;                  ///< G x total energy [m^5/s^4] (rest mass excluded)
    Vec3 momentum = Vec3::Zero();         ///< G x total linear momentum [m^4/s^3]
    Vec3 angular_momentum = Vec3::Zero(); ///< G x total angular momentum about the origin [m^5/s^3]
    Vec3 mass_moment = Vec3::Zero();      ///< G x sum of (mass-energy x position) [m^4/s^2]
    double mass = 0.0;                    ///< G x total mass-energy [m^3/s^2]

    /// The centre of mass (the barycentre) [m]. It moves in a straight line at constant speed.
    [[nodiscard]] Vec3 barycenter() const { return mass_moment / mass; }
    /// The constant velocity of the barycentre [m/s].
    [[nodiscard]] Vec3 barycenter_velocity() const { return momentum / mass; }
};

/// The conserved quantities of N point masses.
///
/// With `inverse_c2` = 1/c^2 these are the first post-Newtonian integrals of the
/// Einstein-Infeld-Hoffmann equations, generalised to PPN parameters beta and gamma: they
/// follow from the PPN N-body Lagrangian (Will, "Theory and Experiment in Gravitational
/// Physics"; for general relativity, Landau & Lifshitz, "The Classical Theory of Fields",
/// section 106). The barycentre is the one used for the JPL ephemerides (Park et al. 2021,
/// section 2). They are conserved up to second post-Newtonian order.
///
/// With `inverse_c2` = 0 they are the Newtonian energy, momentum, angular momentum and centre
/// of mass.
[[nodiscard]] Invariants invariants(std::span<const double> gm, const State& state, PpnParameters ppn = {},
                                    double inverse_c2 = 1.0 / constants::c2);

/// Shifts positions and velocities so that the barycentre is at rest at the origin, as defined
/// by invariants() for the same parameters. For the post-Newtonian definition the shift is
/// repeated until it has converged, because the barycentre itself depends on the velocities.
void move_to_barycenter(std::span<const double> gm, State& state, PpnParameters ppn = {},
                        double inverse_c2 = 1.0 / constants::c2);

} // namespace stf
