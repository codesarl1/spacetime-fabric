// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

module stf.dynamics;

import stf.core;

namespace stf {

namespace {

constexpr double two_pi = 2.0 * std::numbers::pi;

double wrap_to_two_pi(double angle) {
    angle = std::fmod(angle, two_pi);
    return angle < 0.0 ? angle + two_pi : angle;
}

// Below this, an orbit counts as circular or as lying in the reference plane, and the
// corresponding angle is undefined.
constexpr double degenerate = 1.0e-13;

} // namespace

Vec3 eccentricity_vector(double mu, const RelativeState& relative) {
    const Vec3& r = relative.position;
    const Vec3& v = relative.velocity;
    return v.cross(r.cross(v)) / mu - r.normalized();
}

double orbital_period(double mu, double semi_major_axis) {
    return two_pi * std::sqrt(semi_major_axis * semi_major_axis * semi_major_axis / mu);
}

OrbitalElements elements_from_state(double mu, const RelativeState& relative) {
    const Vec3& r = relative.position;
    const Vec3& v = relative.velocity;
    const double distance = r.norm();

    const Vec3 h = r.cross(v); // specific angular momentum
    const Vec3 h_unit = h.normalized();
    const Vec3 e_vector = eccentricity_vector(mu, relative);
    const double e = e_vector.norm();
    const double specific_energy = 0.5 * v.squaredNorm() - mu / distance;

    // Direction of the ascending node; the x-axis if the orbit lies in the xy-plane.
    Vec3 node(-h.y(), h.x(), 0.0);
    const bool in_plane = node.norm() <= degenerate * h.norm();
    node = in_plane ? Vec3(1.0, 0.0, 0.0) : node.normalized();

    // Direction of periapsis; the node if the orbit is circular.
    const bool circular = e <= degenerate;
    const Vec3 periapsis = circular ? node : Vec3(e_vector / e);

    OrbitalElements elements;
    elements.semi_major_axis = -0.5 * mu / specific_energy;
    elements.eccentricity = e;
    elements.inclination = std::atan2(std::hypot(h.x(), h.y()), h.z());
    elements.longitude_of_ascending_node = in_plane ? 0.0 : wrap_to_two_pi(std::atan2(node.y(), node.x()));
    // Angles measured in the orbital plane, in the direction of motion.
    elements.argument_of_periapsis = wrap_to_two_pi(std::atan2(node.cross(periapsis).dot(h_unit), node.dot(periapsis)));
    elements.true_anomaly = wrap_to_two_pi(std::atan2(periapsis.cross(r).dot(h_unit), periapsis.dot(r)));
    return elements;
}

RelativeState state_from_elements(double mu, const OrbitalElements& elements) {
    const double e = elements.eccentricity;
    assert(e >= 0.0 && e < 1.0);
    const double semi_latus_rectum = elements.semi_major_axis * (1.0 - e * e);
    const double cos_nu = std::cos(elements.true_anomaly);
    const double sin_nu = std::sin(elements.true_anomaly);
    const double distance = semi_latus_rectum / (1.0 + e * cos_nu);
    const double speed_scale = std::sqrt(mu / semi_latus_rectum);

    // In the orbital plane: x towards periapsis, z along the angular momentum.
    const Vec3 position_in_plane(distance * cos_nu, distance * sin_nu, 0.0);
    const Vec3 velocity_in_plane(-speed_scale * sin_nu, speed_scale * (e + cos_nu), 0.0);

    const Mat3 rotation = (Eigen::AngleAxisd(elements.longitude_of_ascending_node, Vec3::UnitZ()) *
                           Eigen::AngleAxisd(elements.inclination, Vec3::UnitX()) *
                           Eigen::AngleAxisd(elements.argument_of_periapsis, Vec3::UnitZ()))
                              .toRotationMatrix();
    return {.position = rotation * position_in_plane, .velocity = rotation * velocity_in_plane};
}

RelativeState propagate_kepler(double mu, const RelativeState& initial, double dt) {
    OrbitalElements elements = elements_from_state(mu, initial);
    const double e = elements.eccentricity;
    assert(e < 1.0);

    // True anomaly -> eccentric anomaly -> mean anomaly, which advances uniformly in time.
    const double nu0 = elements.true_anomaly;
    const double eccentric0 = std::atan2(std::sqrt(1.0 - e * e) * std::sin(nu0), e + std::cos(nu0));
    const double mean_motion = two_pi / orbital_period(mu, elements.semi_major_axis);
    const double mean = eccentric0 - e * std::sin(eccentric0) + mean_motion * dt;

    // Kepler's equation E - e sin E = M, by Newton's method.
    double eccentric = mean + e * std::sin(mean);
    for (int iteration = 0; iteration < 50; ++iteration) {
        const double step = (eccentric - e * std::sin(eccentric) - mean) / (1.0 - e * std::cos(eccentric));
        eccentric -= step;
        if (std::abs(step) <= 1.0e-16 * std::max(1.0, std::abs(eccentric))) {
            break;
        }
    }

    elements.true_anomaly = std::atan2(std::sqrt(1.0 - e * e) * std::sin(eccentric), std::cos(eccentric) - e);
    return state_from_elements(mu, elements);
}

double periapsis_advance_per_orbit(double mu, double semi_major_axis, double eccentricity, PpnParameters ppn,
                                   double inverse_c2) {
    const double general_relativity =
        6.0 * std::numbers::pi * mu * inverse_c2 / (semi_major_axis * (1.0 - eccentricity * eccentricity));
    return general_relativity * (2.0 + 2.0 * ppn.gamma - ppn.beta) / 3.0;
}

// The quasi-Keplerian solution of the first post-Newtonian two-body problem in harmonic
// coordinates: T. Damour & N. Deruelle, Ann. Inst. Henri Poincare A 43, 107 (1985); in the
// form of L. Blanchet, Living Rev. Relativity 17, 2 (2014), section 10.2. With E the energy
// and h the angular momentum of the relative motion, both per unit reduced mass, and
//
//   eps = -2 E / c^2,   j = -2 E h^2 / (GM)^2,   nu = m1 m2 / (m1 + m2)^2,
//
// the mean motion is   n   = (-2E)^(3/2) / GM * [1 + eps (nu - 15) / 8],
// the size             a_r = GM / (-2E) * [1 + eps (nu - 7) / 4],
// the eccentricities   e_t^2 = 1 - j + eps/4 * (-8 + 8 nu + j (17 - 7 nu))    (in Kepler's equation)
//                      e_r^2 = 1 - j + eps/4 * (24 - 4 nu + 5 j (nu - 3))     (of the separation)
// and the orbit turns by 6 pi eps / j from one closest approach to the next. Where the bodies
// are farthest apart the velocity is across the line between them, and
//
//   h = r v [1 + ((1 - 3 nu) v^2 / 2 + (3 + nu) GM / r) / c^2].
PostNewtonianOrbit post_newtonian_orbit(double gm1, double gm2, double period, double eccentricity, double inverse_c2) {
    assert(gm1 + gm2 > 0.0 && period > 0.0 && eccentricity >= 0.0 && eccentricity < 1.0);
    const double mu = gm1 + gm2;
    const double nu = gm1 * gm2 / (mu * mu);
    const double mean_motion = two_pi / period;

    // -2E from the mean motion. The correction is small, so repeating the substitution settles at once.
    double w = std::cbrt(mean_motion * mu * mean_motion * mu);
    for (int iteration = 0; iteration < 50; ++iteration) {
        const double scaled = mean_motion * mu / (1.0 + w * inverse_c2 * (nu - 15.0) / 8.0);
        const double next = std::cbrt(scaled * scaled);
        const bool settled = std::abs(next - w) <= 1.0e-16 * w;
        w = next;
        if (settled) {
            break;
        }
    }
    const double eps = w * inverse_c2;
    const double j =
        (1.0 - eccentricity * eccentricity - 2.0 * eps * (1.0 - nu)) / (1.0 - eps * (17.0 - 7.0 * nu) / 4.0);

    PostNewtonianOrbit orbit;
    orbit.semi_major_axis = mu / w * (1.0 + eps * (nu - 7.0) / 4.0);
    orbit.eccentricity = std::sqrt(std::max(1.0 - j + 0.25 * eps * (24.0 - 4.0 * nu + 5.0 * j * (nu - 3.0)), 0.0));
    orbit.periapsis_advance = 6.0 * std::numbers::pi * eps / j;

    const double angular_momentum = mu * std::sqrt(j / w);
    const double apart = orbit.semi_major_axis * (1.0 + orbit.eccentricity);
    double speed = angular_momentum / apart;
    for (int iteration = 0; iteration < 50; ++iteration) {
        const double next =
            angular_momentum /
            (apart * (1.0 + inverse_c2 * (0.5 * (1.0 - 3.0 * nu) * speed * speed + (3.0 + nu) * mu / apart)));
        const bool settled = std::abs(next - speed) <= 1.0e-16 * speed;
        speed = next;
        if (settled) {
            break;
        }
    }
    orbit.speed_at_apoapsis = speed;
    return orbit;
}

RelativeState PostNewtonianOrbit::at_apoapsis() const {
    return {.position = Vec3(-semi_major_axis * (1.0 + eccentricity), 0.0, 0.0),
            .velocity = Vec3(0.0, -speed_at_apoapsis, 0.0)};
}

} // namespace stf
