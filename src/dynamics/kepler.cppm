// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

export module stf.dynamics:kepler;

import stf.core;

export namespace stf {

/// Classical orbital elements of one body relative to another. Angles in radians.
struct OrbitalElements {
    double semi_major_axis = 0.0;             ///< a [m]
    double eccentricity = 0.0;                ///< e
    double inclination = 0.0;                 ///< i, to the xy-plane
    double longitude_of_ascending_node = 0.0; ///< capital omega, from the x-axis
    double argument_of_periapsis = 0.0;       ///< small omega, from the ascending node
    double true_anomaly = 0.0;                ///< nu, from periapsis
};

/// Position and velocity of one body relative to another.
struct RelativeState {
    Vec3 position = Vec3::Zero(); ///< [m]
    Vec3 velocity = Vec3::Zero(); ///< [m/s]
};

/// The elements of the Keplerian orbit that passes through `relative` ("osculating" elements).
/// `mu` is G times the sum of the two masses. For orbits in the xy-plane the node is taken on
/// the x-axis; for circular orbits periapsis is taken at the node.
[[nodiscard]] OrbitalElements elements_from_state(double mu, const RelativeState& relative);

/// The inverse of elements_from_state. Elliptic orbits only (0 <= e < 1).
[[nodiscard]] RelativeState state_from_elements(double mu, const OrbitalElements& elements);

/// The eccentricity (Laplace-Runge-Lenz) vector: it points from the focus to periapsis and its
/// length is the eccentricity. For a Keplerian orbit it is constant; its slow rotation is the
/// periapsis precession.
[[nodiscard]] Vec3 eccentricity_vector(double mu, const RelativeState& relative);

/// Period of a Keplerian orbit [s].
[[nodiscard]] double orbital_period(double mu, double semi_major_axis);

/// Exact two-body motion: the relative state after `dt` seconds on the Keplerian orbit through
/// `initial`. Elliptic orbits only. Used as the analytic reference for the integrators.
[[nodiscard]] RelativeState propagate_kepler(double mu, const RelativeState& initial, double dt);

/// Periapsis advance per orbit [rad] of two bodies at first post-Newtonian order:
///
///   delta = 6 pi mu / (c^2 a (1 - e^2)) * (2 + 2 gamma - beta) / 3
///
/// which gives Mercury's famous 43 arcseconds per century.
[[nodiscard]] double periapsis_advance_per_orbit(double mu, double semi_major_axis, double eccentricity,
                                                 PpnParameters ppn = {}, double inverse_c2 = 1.0 / constants::c2);

/// A bound orbit of two bodies as the first post-Newtonian equations of motion have it, in
/// their (harmonic) coordinates: the solution of Damour & Deruelle (1985). The separation
/// runs between a (1 - e) and a (1 + e) as on a Kepler orbit, but neither a nor e is what the
/// same period and eccentricity would give by Kepler's laws.
struct PostNewtonianOrbit {
    double semi_major_axis = 0.0;   ///< a_r [m]: half the sum of the least and greatest separation
    double eccentricity = 0.0;      ///< e_r: their difference over their sum
    double speed_at_apoapsis = 0.0; ///< of one body relative to the other, where they are farthest apart [m/s]
    double periapsis_advance = 0.0; ///< angle by which the orbit turns from one closest approach to the next [rad]

    /// The second body relative to the first at their farthest apart, in the xy-plane on the
    /// -x side and going round counter-clockwise: the closest approach that follows is near +x.
    [[nodiscard]] RelativeState at_apoapsis() const;
};

/// The orbit of bodies with gravitational parameters `gm1` and `gm2` that takes `period`
/// seconds from one closest approach to the next and has the eccentricity `eccentricity`
/// (0 <= e < 1) in Kepler's equation for where the bodies are at a given time. These are the
/// two numbers that timing a pulsar or following a star's radial velocity gives. With
/// `inverse_c2` zero it is the Kepler orbit.
[[nodiscard]] PostNewtonianOrbit post_newtonian_orbit(double gm1, double gm2, double period, double eccentricity,
                                                      double inverse_c2 = 1.0 / constants::c2);

} // namespace stf
