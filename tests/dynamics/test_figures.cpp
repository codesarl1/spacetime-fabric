// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The shapes of bodies: the directions of their axes, and the pull of their zonal harmonics.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "support.hpp"

import stf.core;
import stf.dynamics;
import stf.kernels;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Vec3;

namespace {

using stf::constants::arcsecond;
constexpr double degree = std::numbers::pi / 180.0;

// The ecliptic longitude and the angle from the ecliptic's pole of a unit vector [rad].
struct Spherical {
    double longitude;
    double colatitude;
};

Spherical spherical(const Vec3& v) {
    return {std::atan2(v.y(), v.x()), std::acos(v.z())};
}

// An angle brought into (-pi, pi].
double wrapped(double angle) {
    return std::remainder(angle, 2.0 * std::numbers::pi);
}

} // namespace

TEST_CASE("the Earth's mean axis follows the IAU 2006 precession of the equator", "[figures]") {
    // Capitaine, Wallace & Chapront (2003), the P03 series also in the IERS Conventions 2010
    // (eq. 5.39): the mean equator of date has turned along the ecliptic of J2000.0 by psi_A
    // and lies at omega_A to it, so its pole is at longitude 90 deg - psi_A and at omega_A from
    // the ecliptic's pole. This checks the other set of angles, zeta, z and theta, used in the
    // code. The two differ at J2000.0 by the obliquity: 84381.406" in P03 against the
    // 84381.448" that joins the ICRF to the ecliptic of the JPL data (0.042").
    for (const double t : {-1.0, -0.3, 0.0, 0.25, 0.8, 1.0}) {
        const double psi_a =
            t * (5038.481507 + t * (-1.0790069 + t * (-0.00114045 + t * (0.000132851 + t * -0.0000000951))));
        const double omega_a =
            84381.406 + t * (-0.025754 + t * (0.0512623 + t * (-0.00772503 + t * (-0.000000467 + t * 0.0000003337))));
        const Spherical pole = spherical(stf::earth_mean_pole(stf::constants::jd_j2000 + 36'525.0 * t));
        CAPTURE(t);
        CHECK_THAT(wrapped(pole.longitude - (90.0 * degree - psi_a * arcsecond)) / arcsecond, WithinAbs(0.0, 0.1));
        CHECK_THAT((pole.colatitude - omega_a * arcsecond) / arcsecond, WithinAbs(0.0, 0.1));
    }
}

TEST_CASE("the Earth's axis at J2000.0 is the mean axis moved by the 18.6-year nutation", "[figures]") {
    // Park et al. (2021), eqs. 20 to 24: at J2000.0 the Moon's node is at 125.04 deg, which
    // gives -14.08" of nutation in longitude and -5.28" in obliquity. The true pole of date is
    // then at longitude 90 deg - dpsi along the ecliptic and at eps + deps from its pole.
    // DE440's offsets of the pole (eq. 25) move it by 0.018" more.
    const double node = 450'160.280 * arcsecond;
    const double longitude = 90.0 * degree + 17.1996 * std::sin(node) * arcsecond;
    const double colatitude = (84'381.448 + 9.2025 * std::cos(node)) * arcsecond;
    const Vec3 expected(std::sin(colatitude) * std::cos(longitude), std::sin(colatitude) * std::sin(longitude),
                        std::cos(colatitude));
    const Vec3 pole = stf::earth_pole(stf::constants::jd_j2000);
    CHECK(pole.cross(expected).norm() / arcsecond < 0.03);
    CHECK(pole.cross(stf::earth_mean_pole(stf::constants::jd_j2000)).norm() / arcsecond > 5.0);

    // Half a period of the node later, the nutation has turned round; the mean axis has moved
    // on by 9.3 years of precession. Their difference is twice the amplitude, near enough.
    const double later = stf::constants::jd_j2000 + 0.5 * 18.6 * 365.25;
    const double turned = std::acos(stf::earth_pole(later).dot(stf::earth_mean_pole(later))) / arcsecond;
    CHECK(turned < 20.0);
    CHECK(std::acos(stf::earth_pole(later).dot(stf::earth_pole(stf::constants::jd_j2000))) / arcsecond > 100.0);
}

TEST_CASE("the Sun's axis from its right ascension and declination", "[figures]") {
    // The IAU pole of the Sun (right ascension 286.13 deg, declination 63.87 deg; Archinal et
    // al. 2018) against Carrington's elements of the solar equator, which astronomers still
    // use: inclined 7.25 deg to the ecliptic, with its ascending node at ecliptic longitude
    // 73.6667 deg + 0.013958 deg a year since 1850 January 1.5 (75.760 deg at J2000.0;
    // Explanatory Supplement to the Astronomical Almanac). The pole lies 90 deg behind the node.
    const Spherical pole = spherical(stf::ecliptic_direction(286.13, 63.87));
    const double node = 73.6667 + 0.013958 * (stf::constants::jd_j2000 - 2'396'758.0) / 365.25;
    CHECK_THAT(pole.colatitude / degree, WithinAbs(7.25, 0.01));
    CHECK_THAT(wrapped(pole.longitude - (node - 90.0) * degree) / degree, WithinAbs(0.0, 0.01));

    // The pole of the ICRF itself is at the obliquity from the ecliptic's.
    CHECK_THAT(stf::ecliptic_direction(0.0, 90.0).z(), WithinAbs(std::cos(stf::constants::obliquity_j2000), 1e-15));
}

#if STF_HAVE_EFFECT_FIGURES

namespace {

stf::Figure earth_like() {
    namespace de440 = stf::constants::de440;
    return {.radius = de440::earth_figure_radius,
            .zonal = {de440::earth_j2, de440::earth_j3, de440::earth_j4, de440::earth_j5},
            .pole_model = stf::PoleModel::fixed,
            .pole = Vec3(0.1, -0.3, 0.9).normalized()};
}

} // namespace

TEST_CASE("the pull of J2 is the textbook one", "[figures]") {
    // a = -(3/2) GM J2 R^2 / r^4 [(1 - 5 s^2) r/r + 2 s p], with s the sine of the latitude.
    const double gm = stf::constants::de440::gm_earth;
    stf::Figure figure{.radius = 6.378e6, .zonal = {1.08e-3}};
    const Vec3 pole = Vec3(0.2, 0.1, 1.0).normalized();
    for (const Vec3& offset :
         {Vec3(3.8e8, 1.0e7, -2.0e7), Vec3(7.0e6, 0.0, 0.0), Vec3(-1.0e6, 2.0e6, 6.6e6), Vec3(1.4e6, 0.7e6, 7.0e6)}) {
        const double r = offset.norm();
        const double s = offset.dot(pole) / r;
        const Vec3 expected = -1.5 * gm * 1.08e-3 * 6.378e6 * 6.378e6 / std::pow(r, 4) *
                              ((1.0 - 5.0 * s * s) * offset / r + 2.0 * s * pole);
        const Vec3 got = stf::zonal_acceleration(gm, figure, pole, offset);
        CAPTURE(offset.transpose());
        CHECK((got - expected).norm() <= 1e-14 * expected.norm());
    }
    // Over the poles, along the axis: (3/2) GM J2 R^2/r^4 x (1 - 5 + 2) = 3 GM J2 R^2/r^4
    // outwards, a weaker pull than a point's; in the equator 3/2 of that inwards.
    const double r = 1.0e7;
    const double scale = gm * 1.08e-3 * 6.378e6 * 6.378e6 / std::pow(r, 4);
    CHECK((stf::zonal_acceleration(gm, figure, pole, r * pole) - 3.0 * scale * pole).norm() < 1e-14 * scale);
    const Vec3 across = pole.unitOrthogonal();
    CHECK((stf::zonal_acceleration(gm, figure, pole, r * across) + 1.5 * scale * across).norm() < 1e-14 * scale);
}

TEST_CASE("the pull of the zonal harmonics is the gradient of their potential", "[figures]") {
    const double gm = stf::constants::de440::gm_earth;
    const stf::Figure figure = earth_like();
    for (const Vec3& offset : {Vec3(3.8e8, 1.0e7, -2.0e7), Vec3(7.0e6, 0.0, 0.0), Vec3(-1.0e6, 2.0e6, 6.6e6),
                               Vec3(4.0e5, -1.2e6, 6.9e6), Vec3(figure.pole * 8.0e6)}) {
        // Central differences, with a step small against the distance.
        const double h = 1.0e-4 * offset.norm();
        Vec3 gradient;
        for (int axis = 0; axis < 3; ++axis) {
            const Vec3 step = h * Vec3::Unit(axis);
            gradient[axis] = (stf::zonal_potential(gm, figure, figure.pole, offset + step) -
                              stf::zonal_potential(gm, figure, figure.pole, offset - step)) /
                             (2.0 * h);
        }
        const Vec3 got = stf::zonal_acceleration(gm, figure, figure.pole, offset);
        CAPTURE(offset.transpose(), got.transpose(), gradient.transpose());
        CHECK((got - gradient).norm() <= 1e-6 * got.norm());
    }
}

TEST_CASE("the shapes pull back: the momentum of the whole is kept", "[figures]") {
    namespace de440 = stf::constants::de440;
    // Sun, Earth, Moon and a spacecraft; the Earth and the Sun have shapes.
    std::vector<double> gm = {de440::gm_sun, de440::gm_earth, de440::gm_moon, 0.0};
    stf::State state;
    state.add(Vec3(-4.5e5, 1.2e5, 3.0e3), Vec3::Zero());
    state.add(Vec3(1.496e11, 0.0, 0.0), Vec3::Zero());
    state.add(Vec3(1.496e11 + 3.844e8, 1.0e7, 2.0e7), Vec3::Zero());
    state.add(Vec3(1.496e11 + 7.0e6, 0.0, 1.0e6), Vec3::Zero());
    std::vector<stf::Figure> figures(4);
    figures[0] = {.radius = de440::sun_figure_radius,
                  .zonal = {de440::sun_j2},
                  .pole = stf::ecliptic_direction(de440::sun_pole_right_ascension, de440::sun_pole_declination)};
    figures[1] = earth_like();
    stf::FigureGravity shapes(figures, stf::constants::jd_j2000);
    REQUIRE(shapes.any());

    stf::Vec3Array acceleration(gm.size());
    shapes.add(gm, state, 0.0, acceleration);
    Vec3 total = Vec3::Zero();
    double scale = 0.0;
    for (std::size_t i = 0; i < gm.size(); ++i) {
        total += gm[i] * acceleration[i];
        scale += gm[i] * acceleration[i].norm();
    }
    CHECK(total.norm() <= 1e-14 * scale);
    // The spacecraft, low over the Earth, is pulled hard; the Moon far less.
    CHECK(acceleration[3].norm() > 1e-3);
    CHECK(acceleration[2].norm() > 5e-10);
    CHECK(acceleration[2].norm() < 1e-8);
}

TEST_CASE("with a fixed axis, energy and the angular momentum about it are kept", "[figures]") {
    // A satellite on an inclined, eccentric orbit low over an Earth-like body: J2 turns its
    // orbit round the axis, so the angular momentum changes, all but its part along the axis.
    // The potential does not depend on time, so the energy with that of the shape is kept.
    namespace de440 = stf::constants::de440;
    stf::test::System system = stf::test::two_body(de440::gm_earth, 1.0e-6 * de440::gm_earth,
                                                   {.semi_major_axis = 9.0e6,
                                                    .eccentricity = 0.2,
                                                    .inclination = 0.7,
                                                    .longitude_of_ascending_node = 0.4,
                                                    .argument_of_periapsis = 1.0,
                                                    .true_anomaly = 0.3});
    stf::Figure figure = earth_like();
    figure.pole = Vec3::UnitZ();
    stf::FigureGravity shapes({figure, stf::Figure{}}, stf::constants::jd_j2000);
    stf::NewtonianGravity newton(&stf::kernels::reference());
    stf::PerturbedGravity force(newton);
    force.set_perturbations({&shapes});

    // Newton's energy and angular momentum (no 1/c^2 terms), for Newton's law.
    const auto energy = [&] {
        return stf::invariants(system.gm, system.state, {}, 0.0).energy + shapes.energy(system.gm, system.state, 0.0);
    };
    const auto angular_momentum = [&] { return stf::invariants(system.gm, system.state, {}, 0.0).angular_momentum; };
    const double energy_before = energy();
    const Vec3 angular_before = angular_momentum();

    stf::GaussLegendre integrator(4);
    stf::test::advance(integrator, force, system, 30.0, 20 * 280); // some 20 orbits

    const Vec3 angular_after = angular_momentum();
    CHECK_THAT(energy(), WithinRel(energy_before, 1e-12));
    CHECK_THAT(angular_after.z(), WithinRel(angular_before.z(), 1e-12));
    // The node has moved, by some 5 degrees: the rest of the angular momentum has turned.
    CHECK((angular_after - angular_before).norm() > 1e-3 * angular_before.norm());
}

#endif // STF_HAVE_EFFECT_FIGURES
