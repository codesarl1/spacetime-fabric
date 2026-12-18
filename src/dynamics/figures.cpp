// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The shapes of bodies: which way their axes point.

module;

#include <Eigen/Core>

#include <cmath>

module stf.dynamics;

import stf.core;

namespace stf {

namespace {

constexpr double degree = 3.14159265358979323846 / 180.0;

// Rotations of the axes (not of the vector) by an angle about x, y and z: R1, R2 and R3 of
// the IERS Conventions, which the JPL papers use too. A vector's components in the old axes
// go in, those in the turned axes come out.
Vec3 r1(double angle, const Vec3& v) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {v.x(), c * v.y() + s * v.z(), -s * v.y() + c * v.z()};
}

Vec3 r2(double angle, const Vec3& v) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {c * v.x() - s * v.z(), v.y(), s * v.x() + c * v.z()};
}

Vec3 r3(double angle, const Vec3& v) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {c * v.x() + s * v.y(), -s * v.x() + c * v.y(), v.z()};
}

// Julian centuries (TDB) since J2000.0.
double centuries_since_j2000(double jd_tdb) {
    return (jd_tdb - constants::jd_j2000) / 36'525.0;
}

// A vector given in the mean equator and equinox of date, in those of J2000.0: the transpose
// of the precession matrix R3(-z) R2(theta) R3(-zeta), with the IAU 2006 angles (IERS
// Conventions 2010, eq. 5.40) [arcseconds].
Vec3 precessed_to_j2000(double t, const Vec3& of_date) {
    const double zeta =
        2.650545 + t * (2306.083227 + t * (0.2988499 + t * (0.01801828 + t * (-0.000005971 + t * -0.0000003173))));
    const double z =
        -2.650545 + t * (2306.077181 + t * (1.0927348 + t * (0.01826837 + t * (-0.000028596 + t * -0.0000002904))));
    const double theta =
        t * (2004.191903 + t * (-0.4294934 + t * (-0.04182264 + t * (-0.000007089 + t * -0.0000001274))));
    using constants::arcsecond;
    return r3(zeta * arcsecond, r2(-theta * arcsecond, r3(z * arcsecond, of_date)));
}

} // namespace

Vec3 icrf_to_ecliptic(const Vec3& equatorial) {
    return r1(constants::obliquity_j2000, equatorial);
}

Vec3 ecliptic_direction(double right_ascension_degrees, double declination_degrees) {
    const double alpha = right_ascension_degrees * degree;
    const double delta = declination_degrees * degree;
    return icrf_to_ecliptic(
        Vec3(std::cos(delta) * std::cos(alpha), std::cos(delta) * std::sin(alpha), std::sin(delta)));
}

Vec3 earth_mean_pole(double jd_tdb) {
    return icrf_to_ecliptic(precessed_to_j2000(centuries_since_j2000(jd_tdb), Vec3::UnitZ()));
}

Vec3 earth_pole(double jd_tdb) {
    using constants::arcsecond;
    const double t = centuries_since_j2000(jd_tdb);
    // Park et al. (2021), eq. 20: the mean longitude of the Moon's ascending node,
    // 125 deg 02' 40.280" - 1934 deg 08' 10.539" T + 7.455" T^2 + 0.008" T^3.
    const double node = (450'160.280 + t * (-6'962'890.539 + t * (7.455 + t * 0.008))) * arcsecond;
    // Eqs. 21 and 22: nutation in longitude and in obliquity, the 18.6-year term alone.
    const double dpsi = -17.1996 * arcsecond * std::sin(node);
    const double deps = 9.2025 * arcsecond * std::cos(node);
    // Eq. 24: the mean obliquity of date.
    const double eps = (84'381.448 + t * (-46.815 + t * (-0.00059 + t * 0.001813))) * arcsecond;
    // Eq. 23: the true pole of date, in the mean equator and equinox of date.
    const double true_eps = eps + deps;
    const Vec3 of_date(std::sin(dpsi) * std::sin(true_eps),
                       std::cos(dpsi) * std::sin(true_eps) * std::cos(eps) - std::cos(true_eps) * std::sin(eps),
                       std::cos(dpsi) * std::sin(true_eps) * std::sin(eps) + std::cos(true_eps) * std::cos(eps));
    // Eq. 25: DE440's estimated offsets of the pole, then precession to J2000.0.
    const Vec3 offset = r1(-constants::de440::earth_pole_rotation_x * arcsecond,
                           r2(-constants::de440::earth_pole_rotation_y * arcsecond, of_date));
    return icrf_to_ecliptic(precessed_to_j2000(t, offset));
}

Vec3 pole_at(const Figure& figure, double jd_tdb) {
    switch (figure.pole_model) {
    case PoleModel::earth:
        return earth_pole(jd_tdb);
    case PoleModel::fixed:
        break;
    }
    return figure.pole.normalized();
}

} // namespace stf
