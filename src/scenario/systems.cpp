// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Systems beyond the solar system: stars, pulsars and black holes on the orbits that have been
// measured for them. Each is put together here from published masses and orbital elements;
// docs/PHYSICS.md (section 2.1) says where every number comes from and what was assumed.
module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module stf.scenario;

import stf.core;
import stf.dynamics;

namespace stf {

namespace {

constexpr double degree = std::numbers::pi / 180.0;
constexpr double solar_mass = constants::nominal::gm_sun; // masses are kept as G times the mass [m^3/s^2]
constexpr double earth_mass = constants::nominal::gm_earth;
constexpr double solar_radius = constants::nominal::solar_radius;
constexpr double earth_radius = constants::nominal::earth_radius;
constexpr double year = constants::julian_year;
constexpr double au = constants::au;

constexpr std::string_view beyond = "Stars, pulsars and black holes";

// The Julian date of a date given as a year with a fraction (a Julian epoch, "J2018.38").
constexpr double julian_date(double julian_epoch) {
    return constants::jd_j2000 + (julian_epoch - 2000.0) * 365.25;
}

// --- Bodies -------------------------------------------------------------------------------------

using Colour = std::array<float, 3>;
constexpr Colour like_the_sun = {1.0F, 0.93F, 0.75F};
constexpr Colour orange_dwarf = {1.0F, 0.82F, 0.60F};
constexpr Colour red_dwarf = {1.0F, 0.55F, 0.35F};
constexpr Colour blue_star = {0.68F, 0.79F, 1.0F};
constexpr Colour neutron_star_colour = {0.80F, 0.90F, 1.0F};
constexpr Colour black_hole_colour = {0.62F, 0.48F, 0.85F}; // of its trail and its name: the hole itself is drawn black
constexpr Colour rock = {0.62F, 0.66F, 0.72F};

BodyInfo star(std::string key, std::string name, double solar_masses, double solar_radii, Colour colour) {
    return {.key = std::move(key),
            .name = std::move(name),
            .gm = solar_masses * solar_mass,
            .radius = solar_radii * solar_radius,
            .color = colour,
            .kind = BodyKind::star};
}

// Neutron stars are all much of a size: 12 km is close to, and within the uncertainties of, the
// radii measured for two others (central values 12.4 to 13.7 km: NICER, Riley et al. 2019,
// 2021; Miller et al. 2019, 2021). Those of the binaries here have not been measured.
BodyInfo neutron_star(std::string key, std::string name, double solar_masses) {
    return {.key = std::move(key),
            .name = std::move(name),
            .gm = solar_masses * solar_mass,
            .radius = 12.0e3,
            .color = neutron_star_colour,
            .kind = BodyKind::neutron_star};
}

BodyInfo black_hole(std::string key, std::string name, double solar_masses) {
    return {.key = std::move(key),
            .name = std::move(name),
            .gm = solar_masses * solar_mass,
            .radius = horizon_radius(solar_masses * solar_mass),
            .color = black_hole_colour,
            .kind = BodyKind::black_hole};
}

BodyInfo planet(std::string key, std::string name, double earth_masses, double earth_radii) {
    return {.key = std::move(key),
            .name = std::move(name),
            .gm = earth_masses * earth_mass,
            .radius = earth_radii * earth_radius,
            .color = rock,
            .kind = BodyKind::ordinary};
}

// --- Orbits as they are published ----------------------------------------------------------------

// The orbit of one body relative to another as seen on the sky, in the convention of visual
// binaries: position angles are counted from north through east, and the ascending node is
// where the body moves away from the observer.
struct SkyOrbit {
    double semi_major_axis = 0.0; // [m]
    double eccentricity = 0.0;
    double inclination = 0.0; // [rad], of the orbit's plane to the plane of the sky
    double node = 0.0;        // [rad], position angle of the ascending node
    double periapsis = 0.0;   // [rad], argument of periapsis: from the node, in the direction of motion
};

// Where the body is on that orbit, and how it moves, `since_periapsis` seconds after it was
// closest. In axes (north, east, away from the observer); `mu` is G times both masses.
RelativeState north_east_away(double mu, const SkyOrbit& orbit, double since_periapsis) {
    const RelativeState at_periapsis = state_from_elements(mu, {.semi_major_axis = orbit.semi_major_axis,
                                                                .eccentricity = orbit.eccentricity,
                                                                .inclination = orbit.inclination,
                                                                .longitude_of_ascending_node = orbit.node,
                                                                .argument_of_periapsis = orbit.periapsis,
                                                                .true_anomaly = 0.0});
    const double period = orbital_period(mu, orbit.semi_major_axis);
    double phase = std::fmod(since_periapsis, period);
    if (phase < 0.0) {
        phase += period;
    }
    return propagate_kepler(mu, at_periapsis, phase);
}

// (north, east, away) is a left-handed set of axes. The same vector in right-handed axes that
// show the sky as it is seen: x to the west (right), y to the north (up), z towards the observer.
Vec3 as_seen(const Vec3& vector) {
    return {-vector.y(), vector.x(), -vector.z()};
}

RelativeState as_seen(const RelativeState& relative) {
    return {.position = as_seen(relative.position), .velocity = as_seen(relative.velocity)};
}

// The axes of an orbit of its own, as the rows of a rotation: x towards its periapsis and z
// along its angular momentum, so that the orbit lies in the plane of the sheet and is gone
// round counter-clockwise as seen from above.
Mat3 axes_of_orbit(double mu, const RelativeState& relative) {
    const Vec3 z = relative.position.cross(relative.velocity).normalized();
    const Vec3 x = eccentricity_vector(mu, relative).normalized();
    Mat3 axes;
    axes.row(0) = x;
    axes.row(1) = z.cross(x);
    axes.row(2) = z;
    return axes;
}

// --- Putting a system together -------------------------------------------------------------------

struct System {
    Scenario scenario;

    void add(BodyInfo body, const Vec3& position, const Vec3& velocity) {
        scenario.gm.push_back(body.gm);
        scenario.bodies.push_back(std::move(body));
        scenario.state.add(position, velocity);
    }
    void add(BodyInfo body, const RelativeState& state) { add(std::move(body), state.position, state.velocity); }

    // Every position and velocity expressed in other axes (the rows of `axes`).
    void turn(const Mat3& axes) {
        for (std::size_t i = 0; i < scenario.state.size(); ++i) {
            scenario.state.position.set(i, axes * scenario.state.position[i]);
            scenario.state.velocity.set(i, axes * scenario.state.velocity[i]);
        }
    }

    // The scenario, with its centre of mass at rest at the origin and a step that suits it.
    Scenario finish(double epoch_jd_tdb) && {
        scenario.epoch_jd_tdb = epoch_jd_tdb;
        move_to_barycenter(scenario.gm, scenario.state);
        scenario.suggested_step = suggest_step(scenario.gm, scenario.state);
        return std::move(scenario);
    }
};

// Two bodies in the plane of their orbit, with the second at its farthest from the first, on
// the -x side: its periapsis is on +x and it goes round counter-clockwise. The orbit is
// given by what is measured of it: its period [s] from one closest approach to the next and
// its eccentricity; `periapsis_jd` is an instant of closest approach.
//
// The orbit that has that period under the relativistic equations of motion is a little
// smaller than Kepler's third law makes it: by 11 parts in a million for the double pulsar,
// by 2 % for the black holes of OJ 287. Started on Kepler's orbit, they would take 0.003 %
// and 5 % longer to go round than they are seen to.
Scenario binary(BodyInfo first, BodyInfo second, double period, double eccentricity, double periapsis_jd) {
    const PostNewtonianOrbit orbit = post_newtonian_orbit(first.gm, second.gm, period, eccentricity);
    System system;
    system.add(std::move(first), Vec3::Zero(), Vec3::Zero());
    system.add(std::move(second), orbit.at_apoapsis());
    return std::move(system).finish(periapsis_jd + 0.5 * period / constants::day);
}

// --- The systems -----------------------------------------------------------------------------------

// The black hole at the centre of the Milky Way with the star S2 and three of its neighbours.
// GRAVITY Collaboration 2022, A&A 657, L12, Table B.1: mass 4.297e6 solar masses at 8277 pc;
// orbits as semi-major axis [arcsec], eccentricity, inclination, node, argument of periapsis
// [deg] and year of periapsis. S2 itself: Habibi et al. 2017, ApJ 847, 120.
Scenario sagittarius_a_star() {
    constexpr double distance_parsec = 8277.0; // one arcsecond at one parsec is one au
    const BodyInfo hole = black_hole("sgr-a", "Sagittarius A*", 4.297e6);
    struct Star {
        BodyInfo body;
        double a_arcsec, eccentricity, inclination, node, periapsis, year_of_periapsis;
    };
    // The masses of S29, S38 and S55 are not known: they are test particles here, which is
    // what all four are in the fit that gave these orbits.
    const std::array<Star, 4> stars = {{
        {star("s2", "S2", 13.6, 5.53, blue_star), 0.12495, 0.88441, 134.70, 228.19, 66.25, 2018.3789},
        {star("s29", "S29", 0.0, 0.0, blue_star), 0.3975, 0.9693, 144.37, 7.00, 205.79, 2021.4104},
        {star("s38", "S38", 0.0, 0.0, blue_star), 0.14254, 0.8145, 166.65, 109.45, 27.17, 2022.7044},
        {star("s55", "S55", 0.0, 0.0, blue_star), 0.10440, 0.7267, 158.52, 314.94, 322.78, 2021.6940},
    }};
    const auto orbit_of = [&](const Star& of) {
        return SkyOrbit{.semi_major_axis = of.a_arcsec * distance_parsec * au,
                        .eccentricity = of.eccentricity,
                        .inclination = of.inclination * degree,
                        .node = of.node * degree,
                        .periapsis = of.periapsis * degree};
    };
    // The start: S2 at its farthest, half a revolution before its passage of May 2018.
    const double mu_s2 = hole.gm + stars[0].body.gm;
    const double start =
        stars[0].year_of_periapsis - 0.5 * orbital_period(mu_s2, orbit_of(stars[0]).semi_major_axis) / year;

    System system;
    system.add(hole, Vec3::Zero(), Vec3::Zero());
    for (const Star& one : stars) {
        system.add(one.body, as_seen(north_east_away(hole.gm + one.body.gm, orbit_of(one),
                                                     (start - one.year_of_periapsis) * year)));
    }
    // S2's orbit in the plane of the sheet.
    system.turn(axes_of_orbit(mu_s2, {system.scenario.state.position[1], system.scenario.state.velocity[1]}));
    system.scenario.framed = 2;
    return std::move(system).finish(julian_date(start));
}

// Alpha Centauri A and B (Akeson et al. 2021, AJ 162, 14, Table 8) with Proxima (Kervella,
// Thevenin & Lovis 2017, A&A 598, L7, Table B.1), at the epoch of the Hipparcos catalogue.
Scenario alpha_centauri() {
    constexpr double epoch = 1991.25;
    constexpr double parallax = 0.75081; // [arcsec]
    const BodyInfo a = star("alpha-cen-a", "Alpha Centauri A", 1.0788, 1.2175, like_the_sun);
    const BodyInfo b = star("alpha-cen-b", "Alpha Centauri B", 0.9092, 0.8591, orange_dwarf);
    const BodyInfo proxima = star("proxima", "Proxima Centauri", 0.1221, 0.1542, red_dwarf);

    // B from A, in (north, east, away).
    const SkyOrbit orbit{.semi_major_axis = 17.4930 / parallax * au,
                         .eccentricity = 0.51947,
                         .inclination = 79.2430 * degree,
                         .node = 205.073 * degree,
                         .periapsis = 231.519 * degree};
    const double mu = a.gm + b.gm;
    const RelativeState b_from_a = north_east_away(mu, orbit, (epoch - 1955.564) * year);

    // Proxima from the centre of mass of A and B is given in the axes of the Galaxy (towards
    // its centre, along its rotation, towards its north pole), in parsecs and km/s. To the
    // axes of the equator (ICRS) by the transpose of the matrix that defines the Galactic
    // axes (ESA 1997, The Hipparcos and Tycho Catalogues, vol. 1, eq. 1.5.11), and from those
    // onto north, east and away at Alpha Centauri (14 h 39 m 36.494 s, -60 deg 50' 02.37").
    Mat3 to_galactic;
    to_galactic << -0.0548755604162154, -0.8734370902348850, -0.4838350155487132, +0.4941094278755837,
        -0.4448296299600112, +0.7469822444972189, -0.8676661490190047, -0.1980763734312015, +0.4559837761750669;
    const double right_ascension = (14.0 + 39.0 / 60.0 + 36.494 / 3600.0) * 15.0 * degree;
    const double declination = -(60.0 + 50.0 / 60.0 + 2.3737 / 3600.0) * degree;
    Mat3 to_sky; // rows: north, east, away
    to_sky.row(0) = Vec3(-std::sin(declination) * std::cos(right_ascension),
                         -std::sin(declination) * std::sin(right_ascension), std::cos(declination));
    to_sky.row(1) = Vec3(-std::sin(right_ascension), std::cos(right_ascension), 0.0);
    to_sky.row(2) = Vec3(std::cos(declination) * std::cos(right_ascension),
                         std::cos(declination) * std::sin(right_ascension), std::sin(declination));
    const Mat3 galactic_to_sky = to_sky * to_galactic.transpose();
    const RelativeState proxima_from_ab{.position =
                                            galactic_to_sky * Vec3(-0.05622, -0.00198, -0.02785) * constants::parsec,
                                        .velocity = galactic_to_sky * Vec3(-99.0, 173.0, 187.0)};

    // A and B about their centre of mass, and Proxima from there.
    const double share_of_b = b.gm / mu;
    System system;
    system.add(a, as_seen(Vec3(-share_of_b * b_from_a.position)), as_seen(Vec3(-share_of_b * b_from_a.velocity)));
    system.add(b, as_seen(Vec3((1.0 - share_of_b) * b_from_a.position)),
               as_seen(Vec3((1.0 - share_of_b) * b_from_a.velocity)));
    system.add(proxima, as_seen(proxima_from_ab));
    system.turn(axes_of_orbit(mu, as_seen(b_from_a)));
    system.scenario.framed = 2;
    return std::move(system).finish(julian_date(epoch));
}

// Proxima Centauri with its planets b and d (Faria et al. 2022, A&A 658, A115, Table C.1;
// the star: Kervella et al. 2017). The planets are known by the star's wobble alone, which
// gives the least their masses can be and not the tilt of their orbits: they are given those
// least masses, in one plane. Their sizes are not known either: those of rock like the
// Earth's (radius as the mass to the power 0.27).
Scenario proxima_centauri() {
    const BodyInfo proxima = star("proxima", "Proxima Centauri", 0.1221, 0.1542, red_dwarf);
    struct Planet {
        BodyInfo body;
        double semi_major_axis_au, eccentricity, mean_anomaly, star_periapsis; // angles in radians
    };
    const std::array<Planet, 2> planets = {{
        {planet("proxima-b", "Proxima b", 1.07, 1.018), 0.04856, 0.02, 5.0, 3.3},
        {planet("proxima-d", "Proxima d", 0.26, 0.695), 0.02885, 0.04, 5.5, 4.0},
    }};
    System system;
    system.add(proxima, Vec3::Zero(), Vec3::Zero());
    for (const Planet& one : planets) {
        const double mu = proxima.gm + one.body.gm;
        const double semi_major_axis = one.semi_major_axis_au * au;
        // The argument of periapsis published is that of the star's path; the planet is
        // opposite the star, half a turn on.
        const RelativeState at_periapsis =
            state_from_elements(mu, {.semi_major_axis = semi_major_axis,
                                     .eccentricity = one.eccentricity,
                                     .argument_of_periapsis = one.star_periapsis + std::numbers::pi,
                                     .true_anomaly = 0.0});
        const double since_periapsis =
            one.mean_anomaly / (2.0 * std::numbers::pi) * orbital_period(mu, semi_major_axis);
        system.add(one.body, propagate_kepler(mu, at_periapsis, since_periapsis));
    }
    return std::move(system).finish(2'458'524.5); // 10 February 2019, the first of the observations
}

// PSR B1913+16 (Weisberg & Huang 2016, ApJ 829, 55, Table 2).
Scenario hulse_taylor_pulsar() {
    return binary(neutron_star("pulsar", "PSR B1913+16", 1.438), neutron_star("companion", "Its companion", 1.390),
                  0.322997448918 * constants::day, 0.6171340, 2'400'000.5 + 52'144.90097849);
}

// PSR J0737-3039 A and B (Kramer et al. 2021, Physical Review X 11, 041050, Table IV).
Scenario double_pulsar() {
    return binary(neutron_star("pulsar-a", "Pulsar A", 1.338185), neutron_star("pulsar-b", "Pulsar B", 1.248868),
                  0.1022515592973 * constants::day, 0.087777023, 2'400'000.5 + 55'700.233017540);
}

// Gaia BH1 (El-Badry et al. 2023, MNRAS 518, 1057, Table 1).
Scenario gaia_bh1() {
    return binary(black_hole("black-hole", "Gaia BH1", 9.62), star("star", "Its star", 0.93, 0.99, like_the_sun),
                  185.59 * constants::day, 0.451, 2'457'389.0 - 1.1);
}

// Cygnus X-1 (Miller-Jones et al. 2021, Science 371, 1046; the period: Brocksopp et al. 1999).
// The phase of the orbit at a date is not taken from the measurements: the date is nominal.
Scenario cygnus_x1() {
    return binary(star("star", "HDE 226868", 40.6, 22.3, blue_star), black_hole("black-hole", "Cygnus X-1", 21.2),
                  5.599829 * constants::day, 0.0189, constants::jd_j2000);
}

// OJ 287 (Dey et al. 2018, ApJ 866, 11, Table 2): the period of 12.062 years is as seen from
// Earth, stretched by the redshift 0.306. The date is nominal.
Scenario oj_287() {
    return binary(black_hole("primary", "The primary", 18'348.0e6), black_hole("secondary", "The secondary", 150.13e6),
                  12.062 * year / 1.306, 0.657, constants::jd_j2000);
}

struct Entry {
    ScenarioInfo info;
    Scenario (*make)();
};

constexpr std::array entries = {
    Entry{{"sgr-a-star", "Sagittarius A* and the star S2",
           "The black hole of 4.3 million solar masses at the centre of the Milky Way and the star S2, which goes "
           "round it in 16 years and passes within 120 au of it at 7700 km/s, 2.6 % of the speed of light. Relativity "
           "turns S2's orbit by 12 arcminutes each time round, as was measured in 2020. Three more stars nearby are "
           "shown as test particles: their masses are not known.",
           beyond, "GRAVITY Collaboration 2022, A&A 657, L12; S2 itself: Habibi et al. 2017, ApJ 847, 120."},
          &sagittarius_a_star},
    Entry{{"alpha-centauri", "Alpha Centauri A, B and Proxima",
           "The Sun's nearest neighbours. Two stars much like the Sun go round each other in 80 years, between 11 "
           "and 35 au apart (1 au is the distance from the Earth to the Sun). The small red star Proxima is 13 000 "
           "au from them, on an orbit of half a million years: far too slow to watch here. Its orbit is tilted "
           "some 30 degrees to theirs, and it goes round the other way.",
           beyond, "Akeson et al. 2021, AJ 162, 14; Proxima: Kervella, Thevenin & Lovis 2017, A&A 598, L7."},
          &alpha_centauri},
    Entry{{"proxima", "Proxima Centauri and its planets",
           "The nearest star to the Sun, a small red star of an eighth of its mass, with two planets found by the "
           "slight wobble they give it: b, of at least one Earth mass, with a year of 11 days, and the candidate "
           "planet d, of at least a quarter, every 5 days. Not yet confirmed: the signal of d is faint, and "
           "the astronomers who found it call it a candidate. The masses are the least they can be, since the tilt of "
           "the orbits is not known; the "
           "orbits are put in one plane.",
           beyond, "Faria et al. 2022, A&A 658, A115; the star: Kervella et al. 2017, A&A 598, L7."},
          &proxima_centauri},
    Entry{{"hulse-taylor", "The Hulse-Taylor pulsar",
           "Two neutron stars (the crushed cores of dead stars), each of 1.4 solar masses and probably about 12 km "
           "in radius, going round each other in 7 h 45 min, between 0.7 and 3.2 million km apart. One is a pulsar, "
           "PSR B1913+16, which sends a beam of radio waves past us 17 times a second like a lighthouse. Decades of "
           "timing those ticks show the orbit turning by 4.23 degrees a year, as relativity says. Not modelled: "
           "the gravitational waves that bring the two 3.5 m closer every year. That shrinking was the first "
           "evidence, though indirect, that such waves exist; they were first caught directly in 2015.",
           beyond, "Weisberg & Huang 2016, ApJ 829, 55."},
          &hulse_taylor_pulsar},
    Entry{{"double-pulsar", "The double pulsar",
           "PSR J0737-3039: two neutron stars, both of them seen as pulsars until 2008, when the beam of one "
           "turned away from us. They are 900 000 km apart and go round each other in 2 h 27 min at 600 km/s. The "
           "orbit turns by 16.9 degrees a year, one of the fastest turns known. Not modelled: the gravitational "
           "waves that bring the two 7 mm closer every day.",
           beyond, "Kramer et al. 2021, Physical Review X 11, 041050."},
          &double_pulsar},
    Entry{{"gaia-bh1", "Gaia BH1: a Sun-like star around a black hole",
           "A black hole of nearly ten solar masses that gives no light, found in 2022 by the path of the star "
           "that goes round it in 186 days, between 0.8 and 2.0 au away. Its horizon, the boundary from inside "
           "which not even light gets out, is 57 km across. At 1560 light-years it is the nearest black hole "
           "known.",
           beyond, "El-Badry et al. 2023, MNRAS 518, 1057."},
          &gaia_bh1},
    Entry{{"cygnus-x1", "Cygnus X-1",
           "The first object widely accepted as a black hole, of 21 solar masses, and the huge blue star of 41 "
           "that it shares an orbit of 5.6 days with, a quarter of an au apart. Only the gravity of two points is "
           "modelled here. The "
           "real star is so large (22 times the Sun's radius, nearly half the distance between the two) that it is "
           "pulled out of shape and loses gas to the hole, whose glow in X-rays gave it away.",
           beyond, "Miller-Jones et al. 2021, Science 371, 1046; the period: Brocksopp et al. 1999, A&A 343, 861."},
          &cygnus_x1},
    Entry{{"oj-287", "OJ 287: two black holes in a quasar",
           "Not proven: one proposed explanation of a quasar (the bright centre of a far galaxy) that flares up "
           "about every 12 years. In it, a black hole of 150 million solar masses goes round one of 18 billion "
           "every 9 years (12 as seen from Earth, 3.5 billion light-years away). Whether OJ 287 holds two black "
           "holes, and how heavy they are, is still debated: an outburst the model predicted for 2022 was not "
           "seen. Even in the model, this is beyond what the equations used here can vouch for: they stop at the "
           "first step past Newton. They turn the orbit by 35 degrees each time round; the full model has 39. "
           "Spin and gravitational waves are not modelled either.",
           beyond, "Dey et al. 2018, ApJ 866, 11; the missing 2022 outburst: Komossa et al. 2023, MNRAS 522, L84."},
          &oj_287},
};

constexpr auto entry_info = [] {
    std::array<ScenarioInfo, entries.size()> result{};
    for (std::size_t i = 0; i < entries.size(); ++i) {
        result[i] = entries[i].info;
    }
    return result;
}();

} // namespace

namespace detail {

std::span<const ScenarioInfo> systems_catalogue() noexcept {
    return entry_info;
}

std::optional<Scenario> make_system(std::string_view key) {
    for (const Entry& entry : entries) {
        if (entry.info.key == key) {
            Scenario scenario = entry.make();
            scenario.key = std::string(entry.info.key);
            scenario.name = std::string(entry.info.name);
            scenario.description = std::string(entry.info.description);
            scenario.source = std::string(entry.info.source);
            return scenario;
        }
    }
    return std::nullopt;
}

} // namespace detail

} // namespace stf
