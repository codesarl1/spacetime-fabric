// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Physical and astronomical constants. SI units throughout (m, s, m^3/s^2).
//
// Every value carries its source so it can be re-checked when the references are revised.
// The record of what was checked and when lives in docs/PHYSICS.md.
export module stf.core:constants;

export namespace stf::constants {

/// Speed of light in vacuum [m/s]. Exact: it defines the metre (SI; CODATA 2022).
inline constexpr double c = 299'792'458.0;
/// c squared [m^2/s^2].
inline constexpr double c2 = c * c;

/// Astronomical unit [m]. Exact by definition (IAU 2012 Resolution B2).
inline constexpr double au = 149'597'870'700.0;

/// One day [s] and the Julian year and century built from it (IAU).
inline constexpr double day = 86'400.0;
inline constexpr double julian_year = 365.25 * day;
inline constexpr double julian_century = 36'525.0 * day;

/// Light-year [m]: what light covers in a Julian year (IAU). Exact, since c and the year are.
inline constexpr double light_year = c * julian_year;

/// Parsec [m]: the distance from which one astronomical unit spans one arcsecond, taken as an
/// angle in radians: 648 000 / pi au, exactly (IAU 2015 Resolution B2).
inline constexpr double parsec = au * 648'000.0 / 3.14159265358979323846;

/// Julian date of the epoch J2000.0.
inline constexpr double jd_j2000 = 2'451'545.0;

/// Newtonian constant of gravitation [m^3 kg^-1 s^-2], CODATA 2022: 6.67430(15)e-11.
///
/// Known to only ~5 significant digits. It is used for *displaying* masses in kilograms and
/// nowhere in the dynamics, which work with the products GM that are known to ~10 digits.
inline constexpr double G = 6.67430e-11;

/// L_C = 1 - <d(TCG)/d(TCB)>: the mean rate by which a clock at the geocentre (TCG) runs slow
/// against barycentric coordinate time (TCB). IAU 2000 Resolution B1.5 gives
/// 1.48082686741e-8 +/- 2e-17 (Irwin & Fukushima 1999). The simulation reproduces this number
/// from the motion of the Earth, which is one of its validation tests.
inline constexpr double L_C = 1.48082686741e-8;

} // namespace stf::constants

/// The units in which the masses and sizes of stars and planets are published (IAU 2015
/// Resolution B3; Prsa et al. 2016, AJ 152, 41). They are exact by definition, not measured:
/// "13.6 solar masses" means a GM of 13.6 times nominal::gm_sun.
export namespace stf::constants::nominal {

inline constexpr double gm_sun = 1.3271244e20;     ///< nominal solar mass parameter [m^3/s^2]
inline constexpr double solar_radius = 6.957e8;    ///< nominal solar radius [m]
inline constexpr double gm_earth = 3.986004e14;    ///< nominal terrestrial mass parameter [m^3/s^2]
inline constexpr double earth_radius = 6.3781e6;   ///< nominal terrestrial equatorial radius [m]
inline constexpr double gm_jupiter = 1.2668653e17; ///< nominal Jovian mass parameter [m^3/s^2]
inline constexpr double jupiter_radius = 7.1492e7; ///< nominal Jovian equatorial radius [m]

} // namespace stf::constants::nominal

/// Gravitational parameters GM [m^3/s^2] of the JPL DE440 ephemeris (TDB-compatible).
///
/// Source: NAIF kernel gm_de440.tpc (2022-12-14), which carries the DE440 values of
/// Park, Folkner, Williams & Boggs, "The JPL Planetary and Lunar Ephemerides DE440 and DE441",
/// AJ 161:105 (2021), Table 2. The kernel lists km^3/s^2; the digits below are the same with
/// the exponent raised by 9.
export namespace stf::constants::de440 {

inline constexpr double gm_sun = 1.3271244004127942e20;
inline constexpr double gm_mercury = 2.2031868551400003e13;
inline constexpr double gm_venus = 3.2485859200000000e14;
inline constexpr double gm_earth = 3.9860043550702266e14;
inline constexpr double gm_moon = 4.9028001184575496e12;
inline constexpr double gm_earth_moon_barycenter = 4.0350323562548019e14;
inline constexpr double gm_mars_system = 4.2828375815756102e13;
inline constexpr double gm_jupiter_system = 1.2671276409999998e17;
inline constexpr double gm_saturn_system = 3.7940584841799997e16;
inline constexpr double gm_uranus_system = 5.7945563999999985e15;
inline constexpr double gm_neptune_system = 6.8365271005803989e15;
inline constexpr double gm_pluto_system = 9.7550000000000000e11;

} // namespace stf::constants::de440
