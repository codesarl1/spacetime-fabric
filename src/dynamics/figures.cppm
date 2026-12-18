// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <span>
#include <string_view>
#include <vector>

export module stf.dynamics:figures;

import stf.core;
import :forces;
import :state;

export namespace stf {

/// Which way a body's axis of rotation points, and how that changes.
enum class PoleModel {
    /// A fixed direction in the scenario's frame (Figure::pole).
    fixed,
    /// The Earth's axis as the JPL ephemerides DE440 and DE441 move it (Park et al. 2021,
    /// section 2.5): precession, and the nutation with the 18.6-year period of the Moon's
    /// node. In the axes of the ecliptic of J2000.0, which the JPL data in this program use.
    earth,
};

/// A body's gravity beyond that of a point: the field of its shape, as zonal harmonics,
/// those that do not depend on longitude. J2 is the flattening at the poles; J3 makes the
/// north and the south differ; J4, J5 and on are finer. Coefficients are unnormalised, as
/// the JPL ephemerides give them, for the potential
///
///   U = GM/r [1 - sum_{n >= 2} J_n (R/r)^n P_n(sin phi)],
///
/// with R the reference radius, r the distance from the centre and phi the latitude above
/// the body's equator.
struct Figure {
    double radius = 0.0;       ///< reference radius R of the coefficients [m]
    std::vector<double> zonal; ///< J2, J3, J4, ...: zonal[0] is J2
    PoleModel pole_model = PoleModel::fixed;
    Vec3 pole = Vec3::UnitZ(); ///< the axis (unit vector) for PoleModel::fixed

    /// No shape: a point mass.
    [[nodiscard]] bool empty() const noexcept { return zonal.empty() || !(radius > 0.0); }
};

/// The rotation from the ICRF (the equator of J2000.0) to the axes of the ecliptic of J2000.0
/// that JPL Horizons uses: about the x axis by the obliquity 84381.448 arcseconds.
[[nodiscard]] Vec3 icrf_to_ecliptic(const Vec3& equatorial);

/// The unit vector of the direction with the given right ascension and declination in the
/// ICRF [degrees], in the axes of the ecliptic of J2000.0. How the poles of the Sun and the
/// planets are published (Archinal et al. 2018).
[[nodiscard]] Vec3 ecliptic_direction(double right_ascension_degrees, double declination_degrees);

/// The Earth's mean axis (precession alone) at a Julian date (TDB), in ecliptic J2000 axes.
/// Precession is that of IAU 2006 (Capitaine, Wallace & Chapront 2003; IERS Conventions 2010,
/// eq. 5.40), which agrees with the long-term model of Vondrak et al. (2011) that DE440 uses
/// to milliarcseconds over the centuries around J2000.
[[nodiscard]] Vec3 earth_mean_pole(double jd_tdb);

/// The Earth's axis at a Julian date (TDB), in ecliptic J2000 axes, as DE440 moves it
/// (Park et al. 2021, eqs. 20 to 25): the pole of date turned by the 18.6-year nutation
/// (IAU 1980 amplitudes), offset by DE440's estimated frame rotations, and precessed.
[[nodiscard]] Vec3 earth_pole(double jd_tdb);

/// Where a figure's axis points at a Julian date (TDB).
[[nodiscard]] Vec3 pole_at(const Figure& figure, double jd_tdb);

// The pull of the shapes: only in a build with the effect "figures" (the CMake list
// STF_EFFECTS), which defines STF_HAVE_EFFECT_FIGURES.
#if STF_HAVE_EFFECT_FIGURES

/// The acceleration [m/s^2] that a body's zonal harmonics give a point at `offset` from the
/// body's centre, beyond the pull of a point mass: the gradient of the sum in Figure's
/// potential. `gm` is the body's gravitational parameter, `pole` its axis (unit vector).
[[nodiscard]] Vec3 zonal_acceleration(double gm, const Figure& figure, const Vec3& pole, const Vec3& offset);

/// The potential [m^2/s^2] of the zonal harmonics alone at `offset` from the centre:
/// -GM/r sum J_n (R/r)^n P_n(sin phi). Its gradient is zonal_acceleration().
[[nodiscard]] double zonal_potential(double gm, const Figure& figure, const Vec3& pole, const Vec3& offset);

/// The bodies' shapes acting on one another: for each body with a figure, its zonal
/// harmonics pull every other body, and that body pulls back on the figure, so that the
/// momentum of the whole is kept (Park et al. 2021, eqs. 28 and 29). Bodies without mass
/// are pulled and pull nothing. The harmonics are taken in Newton's law: their relativistic
/// corrections are some 10^-8 of a part that is itself 10^-3 of the whole, far below what
/// any data shows.
///
/// The series describes the field outside the body. Inside half the reference radius, where
/// only bodies that overlap can be and where its terms would grow without bound, it is left
/// out: there the body pulls as a point, as the law of point masses has it.
///
/// What is not modelled: the turning of the bodies themselves (each axis is prescribed, not
/// moved by the pull on the bulge), the pull of one shape on another, and harmonics that
/// depend on longitude (those of the Moon need its rotation).
class FigureGravity final : public Perturbation {
public:
    /// `figures` holds one entry per body (empty for a point mass); `epoch_jd_tdb` is the
    /// Julian date of time zero.
    FigureGravity(std::vector<Figure> figures, double epoch_jd_tdb);

    [[nodiscard]] std::string_view name() const noexcept override { return "shapes of the bodies"; }
    void add(std::span<const double> gm, const State& state, double time, Vec3Array& acceleration) const override;

    /// The potential energy of the others in the fields of the shapes, times G [m^5/s^4]:
    /// what is added to the energy of the point masses.
    [[nodiscard]] double energy(std::span<const double> gm, const State& state, double time) const override;

    /// Whether any body has a shape.
    [[nodiscard]] bool any() const noexcept;

private:
    std::vector<Figure> figures_;
    double epoch_jd_tdb_;
};

#endif // STF_HAVE_EFFECT_FIGURES

} // namespace stf
