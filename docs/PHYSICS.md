# Physics: what is computed, from what, and what is left out

This is the project's fidelity ledger. Every equation and constant the program uses is listed
here with its source, the place in the code where it lives, and the test that holds the code
to it. What is *not* modelled is listed with its size. When a source is revised (a new JPL
ephemeris, a new CODATA adjustment, a new IAU resolution), this is the file to go through.

**In plain words.** The program moves bodies by Einstein's gravity in its first and simplest
correction to Newton's (section 3), the same form NASA/JPL uses for its tables of the planets,
and checks the result against those tables (section 10). It then draws the slowing of clocks
and the extra room around masses that the theory predicts (sections 6 to 9). Each section
starts from the idea and then gives the equations, so the equations can be skipped. Where a
picture is this program's own way of drawing something, or a number is not settled science,
the text says so.

The author is not an astrophysicist; this file was put together, with its sources, by Claude,
an AI model by Anthropic (see [CREDITS.md](../CREDITS.md)). Corrections are welcome.

Values and sources were last checked in **December 2026**; the JPL Horizons data in
`data/horizons/` was downloaded on 2026-12-14 (the spacecraft's on 2026-12-15).

Contents: [Conventions](#1-conventions) · [Constants and data](#2-constants-and-data) ·
[Motion](#3-motion) · [The shapes of the bodies](#32-the-shapes-of-the-bodies) · [Integration](#4-integration) · [Conserved quantities](#5-conserved-quantities) ·
[Clocks](#6-clocks) · [The metric](#7-the-metric) · [The sheet](#8-what-is-drawn-the-sheet) ·
[The shells](#81-the-shells) · [The lattice](#9-what-is-drawn-the-lattice) ·
[Validation](#10-validation) · [A spacecraft](#101-a-spacecraft-ulysses) · [Missions](#102-missions) ·
[Not modelled](#11-not-modelled) · [Keeping this current](#12-keeping-this-current) ·
[References](#13-references)

## 1. Conventions

| | |
|---|---|
| Units | SI (m, s, m³/s²), double precision throughout the physics |
| Coordinates | Barycentric (BCRS), harmonic gauge, axes of the ecliptic of J2000.0 |
| Time | Barycentric dynamical time, TDB: the time argument of the JPL ephemerides |
| Mass | Always as the product GM. The GM of solar-system bodies are known to about ten digits, G itself to five. G appears only where a mass is *displayed* in kilograms. |
| Theory | General relativity at first post-Newtonian order (1PN), written with the PPN parameters β and γ so that other theories can be tried. β = γ = 1 is general relativity. |

Why first post-Newtonian order and not a numerical solution of Einstein's equations: in the
solar system the potential GM/(rc²) and v²/c² are at most a few 10⁻⁸ (2 × 10⁻⁶ at the Sun's
surface). The 1PN expansion leaves out terms of the square of that, 10⁻¹⁶ of the Newtonian
acceleration. It is the model NASA/JPL fits to spacecraft ranging to build its planetary
ephemerides. Numerical relativity is the tool for merging black holes and neutron stars, where
the expansion fails; a scenario of that kind would need a different force model (see
[Not modelled](#11-not-modelled)).

## 2. Constants and data

| Quantity | Value | Source | In the code |
|---|---|---|---|
| Speed of light c | 299 792 458 m/s, exact | SI definition of the metre; CODATA 2022 | `stf.core:constants` |
| Astronomical unit | 149 597 870 700 m, exact | IAU 2012 Resolution B2 | same |
| Day, Julian year, Julian century | 86 400 s, 365.25 d, 36 525 d | IAU | same |
| J2000.0 | JD 2 451 545.0 TDB | IAU | same |
| G | 6.674 30(15) × 10⁻¹¹ m³ kg⁻¹ s⁻² | CODATA 2022. Display only. | same |
| L_C | 1.480 826 867 41 × 10⁻⁸ | IAU 2000 Resolution B1.5 (Irwin & Fukushima 1999). Not an input: the simulation is tested against it. | same |
| GM of the Sun, planets, Moon, Pluto | see below | JPL DE440: NAIF kernel `gm_de440.tpc` (2022-12-14), from Park et al. 2021, Table 2 | `stf::constants::de440` |
| Radii | mean radii | Sun: IAU 2015 Resolution B3 (nominal solar radius). Others: IAU WGCCRE report 2015 (Archinal et al. 2018). **For drawing only.** | `src/scenario/catalogue.cpp` |
| The Earth's shape | reference radius 6 378 136.6 m; J₂ = 1.08262539 × 10⁻³, J₃ = −2.53241 × 10⁻⁶, J₄ = −1.619898 × 10⁻⁶, J₅ = −2.277345 × 10⁻⁷; offsets of its pole Φx = 0.00534″, Φy = −0.01713″ | JPL DE440: the constants in the header of the ephemeris file (RE, J2E to J5E, ROTEX, ROTEY); Park et al. 2021, section 2.5 | `stf::constants::de440` |
| The Sun's shape | reference radius 696 000 km; J₂ = 2.1961391516529825 × 10⁻⁷; pole at right ascension 286.13°, declination 63.87° | DE440 header (ASUN, J2SUN); the pole from Park et al. 2021, section 3.4 (Archinal et al. 2018) | same |
| Positions and velocities | at four epochs | JPL Horizons, source DE441: geometric states relative to the solar-system barycentre, ecliptic of J2000.0, TDB | `data/horizons/*.txt`, compiled into the program |

GM values used [m³/s²] (the kernel lists km³/s²; same digits):

| Body | GM | Body | GM |
|---|---|---|---|
| Sun | 1.3271244004127942 × 10²⁰ | Jupiter system | 1.2671276409999998 × 10¹⁷ |
| Mercury | 2.2031868551400003 × 10¹³ | Saturn system | 3.7940584841799997 × 10¹⁶ |
| Venus | 3.2485859200000000 × 10¹⁴ | Uranus system | 5.7945563999999985 × 10¹⁵ |
| Earth | 3.9860043550702266 × 10¹⁴ | Neptune system | 6.8365271005803989 × 10¹⁵ |
| Moon | 4.9028001184575496 × 10¹² | Pluto system | 9.7550000000000000 × 10¹¹ |
| Mars system | 4.2828375815756102 × 10¹³ | | |

Planets with moons other than the Earth are represented by their whole system: its GM, placed
at the system's barycentre (Horizons ids 4 to 9).

**A spacecraft: Ulysses** (ESA and NASA, 1990 to 2009; Horizons id −55). A body without mass:
GM = 0, so it moves in the field of the others by the equations of section 3 and adds nothing
to any sum the others' motion is worked out from. (Its 370 kg would be a GM of 2.5 × 10⁻⁸
m³/s².) Its states at the same four epochs are from JPL Horizons as well, but their source is
not an ephemeris of the planets: it is the trajectory the craft's navigators at JPL worked
out from tracking it, which Horizons describes as pieced together from their solutions and,
after 2009-Jun-29 when contact ended, as a prediction. Its radius (1.65 m, that of its
antenna) is for drawing only. Jupiter's pull in February 1992 left it on the orbit that
ESA gives as a = 3.3730032 au, e = 0.60306, i = 79.12801° to the ecliptic (valid 1992 to
2001); the state at J2000.0 has a = 3.3732 au, e = 0.60297, i = 79.130°. Section 10.1 has
what comes of propagating it. `src/scenario/catalogue.cpp` (`spacecraft_catalogue`),
scenario `ulysses`.

Epochs of the Horizons data (TDB): JD 2451545.0 (J2000.0, the start of every built-in
scenario), +30 days, +365.25 days, +10 Julian years. The last three are used only to check the
simulation against. `tools/fetch_horizons.sh` downloads the files again; the parser
(`src/scenario/horizons.cpp`) refuses data in a frame or unit other than these.

Tests: `tests/core/test_constants.cpp`, `tests/scenario/test_catalogue.cpp` ("catalogue values
are the published ones"), `tests/scenario/test_horizons.cpp`.

### 2.1 Stars, pulsars and black holes

The scenarios beyond the solar system are put together from published masses and orbits in
`src/scenario/systems.cpp`. Masses and sizes are published in solar and terrestrial units;
those are the IAU's nominal ones (2015 Resolution B3: GM☉ = 1.327 124 4 × 10²⁰ m³/s²,
R☉ = 6.957 × 10⁸ m, GM🜨 = 3.986 004 × 10¹⁴ m³/s², R🜨 = 6.3781 × 10⁶ m), and the parsec is
648 000/π au (2015 Resolution B2): `stf::constants::nominal`.

| Scenario | Taken from the source | Source | Assumed here |
|---|---|---|---|
| `sgr-a-star` | Black hole 4.297 × 10⁶ M☉ at 8277 pc. S2: a = 0.12495″, e = 0.88441, i = 134.70°, Ω = 228.19°, ω = 66.25°, closest in 2018.3789. S29, S38, S55: their elements in the same table | GRAVITY Collaboration 2022, A&A 657, L12, Table B.1. S2 itself, 13.6 M☉ and 5.53 R☉: Habibi et al. 2017, ApJ 847, 120 | S29, S38 and S55 have no mass (it is not known; all four are test particles in the fit). No spin of the hole, no other mass around it. Starts with S2 at its farthest, 2010.36 |
| `alpha-centauri` | A 1.0788 M☉, 1.2175 R☉; B 0.9092 M☉, 0.8591 R☉; parallax 0.75081″; B around A: a = 17.4930″, e = 0.51947, i = 79.2430°, Ω = 205.073°, ω = 231.519°, closest in 1955.564. Proxima: 0.1221 M☉, 0.1542 R☉, and its position (−0.05622, −0.00198, −0.02785) pc and velocity (−99, +173, +187) m/s from the pair in Galactic axes at 1991.25 | Akeson et al. 2021, AJ 162, 14, Table 8. Proxima: Kervella, Thévenin & Lovis 2017, A&A 598, L7, Table B.1 | Proxima's velocity is known to a third of its size only; its orbit here (8700 au, e = 0.48, 560 000 years) is one of those the measurement allows |
| `proxima` | Star 0.1221 M☉. b: a = 0.04856 au, e = 0.02, least mass 1.07 M🜨. d: a = 0.02885 au, e = 0.04, least mass 0.26 M🜨. Phases at the first observation, 10 February 2019 | Faria et al. 2022, A&A 658, A115, Table C.1 | The least masses are the masses; both orbits in one plane; radii as for rock (R ∝ M^0.27). The candidate planet c is left out |
| `hulse-taylor` | 1.438 and 1.390 M☉; period 0.322 997 448 918 d; e = 0.617 134 0; closest at MJD 52144.900 978 49 | Weisberg & Huang 2016, ApJ 829, 55, Table 2 | Radii 12 km (not measured for these two). Starts at their farthest apart |
| `double-pulsar` | 1.338 185 and 1.248 868 M☉; period 0.102 251 559 297 3 d; e = 0.087 777 023; closest at MJD 55700.233 017 540 | Kramer et al. 2021, Phys. Rev. X 11, 041050, Table IV | As above |
| `gaia-bh1` | Black hole 9.62 M☉; star 0.93 M☉, 0.99 R☉; period 185.59 d; e = 0.451; closest at JD 2 457 387.9 | El-Badry et al. 2023, MNRAS 518, 1057, Table 1 | No spin |
| `cygnus-x1` | Black hole 21.2 M☉; star 40.6 M☉, 22.3 R☉; e = 0.0189; period 5.599 829 d | Miller-Jones et al. 2021, Science 371, 1046; period: Brocksopp et al. 1999, A&A 343, 861 | Two points. The real star nearly fills the region its own gravity holds and loses gas to the hole: its tides are not small. The date is nominal |
| `oj-287` | 1.8348 × 10¹⁰ and 1.5013 × 10⁸ M☉; e = 0.657; period 12.062 years as seen, at redshift 0.306 | Dey et al. 2018, ApJ 866, 11, Table 2 | See below: beyond the reach of these equations. The date is nominal |

**How an orbit on the sky becomes positions.** Published orbits of visual binaries give the
shape (a, e), the tilt i of the orbit's plane to the plane of the sky, the position angle Ω of
the node at which the body moves away from us, counted from north through east, and the angle
ω from that node to the closest point. The standard rotation gives north, east and
away-from-us components; with x to the west, y to the north and z towards us these are
right-handed coordinates in which the system looks as it does in the sky. Each scenario is
then turned so that the orbit of its first two bodies lies in the plane of the sheet with its
closest point on +x. Binaries known by timing or radial velocity alone (the pulsars, Gaia BH1,
Cygnus X-1, OJ 287) are built in that plane directly: how they lie in the sky does not matter
to their motion. For Alpha Centauri the convention was checked against the sky: the elements
put B 19.13″ from A at position angle 215.5° in 1991.25, where the Hipparcos satellite saw it
(19.11″, 215.2°). Proxima's Galactic components are turned to equatorial axes with the
matrix that defines the Galactic ones (ESA 1997, vol. 1, eq. 1.5.11).

**From a measured period to a starting state.** Pulsar timing and radial velocities give a
binary's period P and eccentricity e. Started on the Newtonian ellipse with those two, the
pair would not keep that period under the equations of section 3: relativity lengthens it,
by 7 × 10⁻⁶ of itself for the Hulse–Taylor pair, 3 × 10⁻⁵ for the double pulsar, 2 × 10⁻⁵ for
Cygnus X-1 and 5 % for OJ 287. The starting state is therefore taken from the first
post-Newtonian solution of the two-body problem (Damour & Deruelle 1985; Blanchet 2014,
section 10.2). With E the energy and h the angular momentum per unit reduced mass,
ε = −2E/c², j = −2E h²/(GM)² and ν = m₁m₂/M²:

```
n = 2π/P = (−2E)^(3/2) / GM · [1 + ε (ν − 15)/8]
e_t²     = 1 − j + (ε/4) (−8 + 8ν + j (17 − 7ν))
turning  = 6π ε / j   per orbit
```

e_t is the eccentricity in the Kepler equation that timing fits, which is the one the papers
give. `post_newtonian_orbit` (`src/dynamics/kepler.cpp`) solves these for E and h and starts
the pair at its farthest apart, where the velocity is across the line between the two.
Integrated, the period then comes out as P to 1 part in 10⁸ for both pulsars. S2 is treated
differently because its source is: GRAVITY's elements are those of the Kepler orbit that fits
the real one at a stated time, and are used as that, at S2's farthest point in 2010.36.

**Horizons.** A black hole is drawn as a black ball of radius GM/c²: its horizon in the
harmonic coordinates of the equations of motion, in which the Schwarzschild radius 2GM/c²,
which measures the horizon's circumference, appears halved. Bodies meeting it stop the
simulation like any impact (section 4); the sheet around one is described in section 8.
**Neutron stars** are given 12 km: not measured for the stars here, but close to, and within
the uncertainties of, the radii NICER measured for two others (central values 12.4 to 13.7 km:
Riley et al. 2019, 2021; Miller et al. 2019, 2021).

**Kinds of body the gravity cannot tell apart.** A pulsar is a neutron star whose beam sweeps
past us; a magnetar is a neutron star with an extremely strong magnetic field, typically 10¹⁰ tesla
or more (a few are known with less). Neither the spin,
the beam nor the field moves anything at the distances shown, so both are neutron stars here.
No magnetar is known for certain to have a companion (the one candidate, SGR 0755−2933 with
the star CPD−29 2176, is disputed), which is why there is no magnetar scenario; a body of any
kind can be given to a scenario of one's own ([USER_GUIDE.md](USER_GUIDE.md) has the file format). A quasar is a black hole of millions to billions
of solar masses made bright by the gas falling into it; the gas, its glow and its jets are
not modelled. OJ 287 is a quasar for which a companion black hole has been proposed to
explain its outbursts. **Not proven:** the model is debated, an outburst it predicted for
2022 was not seen (Komossa et al. 2023), and other estimates of the central black hole's mass
are ten times smaller.

**Bodies put into a scenario by hand** (the What if panel's *Add a body*) are typical ones,
not measured ones: the Moon's DE440 mass; the IAU's nominal Earth, Jupiter and Sun; a red
dwarf of 0.12 M☉ and 0.15 R☉ (Proxima is 0.1221 and 0.1542); a white dwarf of 0.6 M☉, where
their masses cluster, and 0.0126 R☉; a neutron star of 1.4 M☉ and 12 km, which the pulsar
and the magnetar on the list are as well; black holes of 10, 4.3 × 10⁶ (Sagittarius A*) and
10⁹ M☉. A new body starts on a circle at the Newtonian speed for two bodies,
√(G(m₁+m₂)/r), in the plane z = 0, and the system is then put at rest at its post-Newtonian
centre of mass. At a few gravitational radii from a neutron star or black hole that speed is
not the one of a circular orbit in relativity, and the body's path there is neither a circle
nor to be trusted (see the table below for how far the equations go).

**How far the equations can be trusted here.** They are of first post-Newtonian order: what
they leave out is of relative size (v/c)⁴. The Physics panel shows that number for the system
on screen.

| System | (v/c)² at closest | Turning of the orbit: this program | Measured |
|---|---|---|---|
| Hulse–Taylor pulsar | 9 × 10⁻⁶ | 4.2263° a year | 4.226 585(4)° |
| Double pulsar | 5 × 10⁻⁶ | 16.8996° a year | 16.899 323(13)° |
| S2 | 7 × 10⁻⁴ | 12.2′ per orbit | (0.997 ± 0.144) × 12.1′ |
| OJ 287 | 0.08 | 34.8° per orbit | 38.62° in the model fitted to its outbursts |

The first three agree to within what the published masses allow (the last digits of the two
pulsars' rates follow from masses given to four and seven digits). OJ 287 does not, and
cannot: its smaller hole passes the larger at more than a quarter of the speed of light, where
the terms left out are not small beside those kept, and the fitted model also has the larger
hole spin. It is included to show such a pair, and says so in its description.

Not modelled in any of them: gravitational radiation (it brings the Hulse–Taylor pair 3.5 m
closer each year and the double pulsar 7 mm each day; nothing visible in a run of years),
second post-Newtonian order, spin, tides, gas. Tests: `tests/scenario/test_systems.cpp`
(every scenario against states computed by a separate program from the same elements, and
against the periods and sizes in the papers), `tests/dynamics/test_post_newtonian_orbit.cpp`
(the starting state against integration, to second order),
`tests/integration/test_systems_validation.cpp` (the turning rates and periods above, by
integration).

## 3. Motion

Each body is a point mass. Its acceleration is given by the Einstein–Infeld–Hoffmann equations
in the PPN form of Park, Folkner, Williams & Boggs (2021), eq. 27, the equations of the JPL
DE440/DE441 ephemerides:

```
a_i = Σ_{j≠i} GM_j (r_j − r_i) / r_ij³ · { 1
        − 2(β+γ)/c² Σ_{k≠i} GM_k/r_ik
        − (2β−1)/c² Σ_{k≠j} GM_k/r_jk
        + γ (v_i/c)² + (1+γ) (v_j/c)² − 2(1+γ)/c² v_i·v_j
        − 3/(2c²) [ (r_i − r_j)·v_j / r_ij ]²
        + 1/(2c²) (r_j − r_i)·a_j }
    + 1/c² Σ_{j≠i} GM_j/r_ij³ { (r_i − r_j)·[ (2+2γ) v_i − (1+2γ) v_j ] } (v_i − v_j)
    + (3+4γ)/(2c²) Σ_{j≠i} GM_j a_j / r_ij
```

The accelerations a_j on the right are the Newtonian ones; using them instead of the full ones
changes the result at second post-Newtonian order.

- **In the code:** `src/kernels/` (`scalar.cpp` is the reference; `eigen.cpp` the same with
  array expressions; `simd_kernels.inc` the same again for the Highway and xsimd libraries,
  where the build includes them), used through `stf.dynamics` (`PostNewtonianGravity`). The relativistic
  correction is computed on its own, from its small terms, and only then added to the
  Newtonian term, which is 10⁸ times larger. Computed as the equation is written, inside one
  bracket with the 1 that stands for the Newtonian term, eight of its sixteen digits would be
  lost in the rounding of that bracket; added at the end, it keeps them.
- **Newton's law** alone is available as a second force model, for comparison (the "GR on/off"
  choice in the Simulation panel).
- **A body with GM = 0** is a test particle: it follows a geodesic of the others' metric.
- **Not softened:** two bodies at the same place are outside the model.
- **Floating point:** no fast-math, no contraction of `a*b + c` into fused multiply-add
  (`-ffp-contract=off`), so every build computes the same numbers.

Tests: `tests/kernels/test_kernels.cpp` (each implementation against the scalar reference; the
two-body case against its closed 1PN formula; a massless body against the motion of a test
particle in the PPN metric), `tests/dynamics/test_forces.cpp`
(tends to Newton as c grows), `tests/dynamics/test_precession.cpp` (Mercury's perihelion, its
(2 + 2γ − β)/3 scaling, independence of the mass ratio), `tests/spacetime/test_geodesic.cpp`
(the acceleration of a free particle derived from the metric of section 7 equals this one).

### 3.1 What if: changing a body, and the forecast for two

The What if panel changes the system as it is at one instant and starts a new simulation
from there (`stf.scenario` `set_relative_state`, `stf.view` `apply`). The equations of motion
are those above, unchanged; only the initial state is another.

- **What is changed.** A body's position and velocity relative to a second body, and its GM.
  The two share the change in inverse proportion to their masses, so their common centre of
  mass keeps its position and velocity and the rest of the system sees the pair as before.
  Bodies inside the Hill radius of either (the Moon, when the Earth is moved relative to the
  Sun) are moved with it.
- **The forecast** is Newton's two-body problem for that pair alone, μ = G(m₁ + m₂), from the
  energy ε = v²/2 − μ/r and the angular momentum h = |r × v| of the relative motion: the
  speed of a circle √(μ/r) and of escape √(2μ/r); the eccentricity e = √(1 + 2εh²/μ²); the
  nearest distance h²/μ(1 + e); and for ε < 0 the farthest, a(1 + e) with a = −μ/2ε, and the
  period 2π√(a³/μ). The path leads into the other body if its nearest distance is less than
  the sum of the two radii; the time until then is from Kepler's equation.
- **The Hill radius** d ∛(m/3M) is how far out a body of mass m holds a satellite against
  the tide of a heavier body M at distance d: 1.47 million km for the Earth at the start of
  2000. The forecast names it where a heavier third body is present; orbits wider than
  about half of it are not stable.
- **What the forecast leaves out** is everything else, which is what the simulation is for.
  In the Sun–Earth–Moon scenario a Moon given 15 % more speed stays for five years at least
  but ranges further than the two-body ellipse; given 25 % more it has left the Earth within
  a year, though two bodies alone would need 41 %.

Tests: `tests/scenario/test_edit.cpp`, `tests/view/test_whatif.cpp` (the forecast's time of
impact against the simulation's, to 10⁻⁷; the Hill radius; the two outcomes above).

### 3.2 The shapes of the bodies

The Earth is not a sphere: it bulges at the equator, by 21 km on a radius of 6378 km, because
it spins. A bulge pulls a little differently from a point. The Moon feels it as a slow turning
of its orbit, about 0.2 degrees a century of its closest point and as much of its plane;
from the Moon's position as seen by JPL, it is the largest thing a point Earth gets wrong
(23 km after a year). The Sun bulges far less, but Mercury comes close to it. These are the
effect **figures**, on unless switched off (Simulation panel, `simulation_set`, `stf run
--effects`, `stf_set_effect`) and compiled in unless the build leaves it out (`STF_EFFECTS`).

**The field of a shape.** A body that is the same all round its axis has the potential

```
U = GM/r [ 1 − Σ_{n≥2} J_n (R/r)^n P_n(sin φ) ]
```

at distance r from its centre and latitude φ above its equator (Park et al. 2021, the terms of
eq. 28 for the order m = 0). R is the reference radius, P_n the Legendre polynomials, and the
J_n (zonal harmonics) measured numbers: J₂ the flattening, J₃ a difference between north and
south, J₄ and J₅ finer. The acceleration is the gradient of the sum. With s = sin φ = r·p/r and
p the unit vector of the axis, the term of degree n gives

```
a_n = GM J_n R^n / r^(n+2) [ ((n+1) P_n(s) + s P′_n(s)) r/r − P′_n(s) p ]
```

which is eq. 28 of Park et al. (2021), rotated out of the body's frame. The polynomials come
from Bonnet's recursion n P_n = (2n − 1) s P_(n−1) − (n − 1) P_(n−2), their derivatives from
P′_n = P′_(n−2) + (2n − 1) P_(n−1). Each body pulled by a shape pulls the shape back, so that
momentum is kept (eq. 29): a_A = −(GM_B/GM_A) a_B. A body without mass is pulled and pulls
nothing back.

**Which shapes.** The Earth with J₂ to J₅ and the Sun with J₂, the values of DE440 (section 2).
DE440 has the Earth's harmonics act on the Moon, the Sun and planets, and the Sun's J₂ on the
bodies around it. Here every pair is included, the Earth's shape acting on every body and the
Sun's likewise, also where the effect is far below what anything measures.

**Which way the Earth's axis points.** The Earth's axis turns: precession, a circle every
26 000 years, and nutation, a nod of 9″ with the 18.6-year period of the Moon's orbit. As in
DE440 (Park et al. 2021, eqs. 20 to 25), the axis of date carries the main term of the
nutation (Δψ = −17.1996″ sin Ω, Δε = 9.2025″ cos Ω, Ω the longitude of the Moon's ascending
node), is offset by DE440's two estimated small rotations, and is precessed to J2000.0. The
precession here is that of IAU 2006 (Capitaine, Wallace & Chapront 2003; IERS Conventions
2010, eq. 5.40), which DE440's long-term model (Vondrák et al. 2011) matches to
milliarcseconds over the centuries around J2000.0. The Sun's axis is fixed. Every axis is
prescribed, not moved by the pull on the bulge.

**Inside a body** the series is not its field. Within half the reference radius, where only
bodies that overlap can be, it is left out; there the body pulls as a point.

**What is conserved.** Momentum and the barycentre, exactly. Energy, with the potential energy
of the shapes added, exactly while every axis is fixed; the Earth's moving axis changes it by
2 parts in 10¹² of the Earth and Moon's energy a year. Angular momentum is not: the pulls of a
shape are not along the line between the bodies, so they turn the orbits, and what the orbits
give up would go to the bodies' spins, which are not modelled. In the Sun, Earth and Moon over
a month, 1.5 parts in 10¹².

**Not included** (section 11): the Moon's own shape (DE440 has its field to degree 6, which
needs the Moon's turning, integrated with the orbits), the tides the Moon and the Sun raise on
the Earth, one shape pulling on another, the shapes of the other planets (each stands for its
whole system), and the slow change of the Earth's J₂. The harmonics are taken in Newton's law:
their relativistic corrections are some 10⁻⁸ of a part that is itself 10⁻³ of the whole.

- **In the code:** `src/dynamics/figures.cpp` (the axes), `figure_gravity.cpp` (the pull,
  compiled only with the effect), `effects.cpp` (the list of effects); the shapes of the Earth
  and the Sun in `src/scenario/catalogue.cpp`. A scenario file gives a body a shape with
  `figure =` and `pole =` (docs/USER_GUIDE.md).
- **Tests:** `tests/dynamics/test_figures.cpp`: J₂ against its textbook closed form; every
  degree against the numerical gradient of the potential; the momentum of the whole kept;
  energy and the angular momentum about a fixed axis kept over twenty orbits while the rest of
  the angular momentum turns; the mean axis against the IAU 2006 precession angles ψ_A and
  ω_A, which the code does not use, to 0.1″ over a century each way; the axis at J2000.0
  against the nutation of eqs. 21 to 24; the Sun's axis against Carrington's elements of the
  solar equator. Against JPL: section 10.

## 4. Integration

Implicit Gauss–Legendre Runge–Kutta method with 4 stages, of order 8. The step has a **fixed
size**, except while two bodies are close (below).

- Time-symmetric: a step taken backwards undoes a step forwards, and in practice the energy
  does not drift (the tests measure this). For Newtonian gravity the method is also
  symplectic, the property that guarantees this. For the relativistic forces, which depend on
  velocity and are integrated here in positions and velocities, it is time-symmetric but not
  strictly symplectic. It handles forces that depend on velocity, which the usual
  leapfrog-type methods do not.
- The coefficients (`src/dynamics/tableau.cpp`) are generated by
  `tools/gauss_legendre_tableau.py` from the roots of the Legendre polynomials in 60-digit
  arithmetic, so that each rounds to the nearest double; a test checks them independently
  against the order conditions.
- The stage equations are solved by fixed-point iteration to rounding level; the state is
  advanced with compensated summation (Hairer, Lubich & Wanner 2006, section VIII.6), so
  rounding errors behave like a random walk instead of a drift.
- The step is chosen per scenario as a round number giving at least 500 steps per orbit of
  the fastest pair (`suggest_step` in `src/scenario/scenarios.cpp`): one hour for the
  built-in scenarios, all of which contain the Moon. It never changes with the frame rate;
  what is shown between two steps is interpolated for display only.
- **Close passages.** A step that suits an orbit is far too long where two bodies come much
  closer than they started: a Moon slowed to three tenths of its speed passes 18 000 km from
  the Earth, where things change a hundred times faster than at its usual distance. Before
  every step the simulation therefore finds the quickest time in which any pair changes its
  motion: the smaller of the pair's free-fall time √(r³/G(m₁+m₂)), which is its period over
  2π on a circle, and the time r/v in which it covers its own separation. The step is halved
  until it is at most a thirty-second of that. For the built-in scenarios at their own
  steps it never is (a test holds them to the same numbers bit for bit); for that slowed
  Moon it keeps three orbits to a micrometre of the exact Kepler solution, where steps of
  one size are 90 km off. Halving on the state gives up exact time symmetry during such a
  passage; the error it could cause is of the size of the truncation error, which is at
  rounding level.
- **Impact.** Bodies are points, but no step is taken that would end with one inside
  another, each counted as a ball of its radius (a black hole as its horizon). Shorter steps
  bring the two to within metres of touching and there the simulation stops and says which
  two met: what a collision does is not modelled. For a Moon stopped in its orbit the
  instant agrees with the closed form for two points falling from rest to 10⁻⁷.
- A step that does not converge is reported, and the application stops and says so rather
  than continue with a wrong state. A step is halved forty times at most; one that is still
  too long then is not tried at all, because over a step a million million times too long
  the iteration does settle, on bodies that have flown apart in straight lines, with twice
  the energy they began with.
- The classical explicit RK4 is kept as a reference to compare with.

Tests: `tests/dynamics/test_gauss_legendre_tableau.cpp`, `tests/dynamics/test_integrators.cpp`
(convergence at the stated order, reversibility, energy over many orbits against RK4, Kepler
motion against the exact solution), `tests/sim/test_simulation.cpp` (close passages, impact).

## 5. Conserved quantities

The simulation watches its own accuracy through the integrals of the equations of motion:

- **Energy, momentum, angular momentum:** the 1PN integrals of the EIH equations, generalised
  to PPN parameters, from the PPN N-body Lagrangian (Will 2018; for general relativity Landau
  & Lifshitz, section 106). Conserved up to second post-Newtonian order.
- **Barycentre:** the 1PN centre of mass as defined for the JPL ephemerides (Park et al. 2021,
  section 2), in which each body's GM is weighted by 1 + (v²/2 − ½ Σ GM_k/r_ik)/c².
- With c → ∞ these are the Newtonian quantities.

With the shapes of the bodies (section 3.2) the energy includes their potential energy, and
angular momentum is not kept: the orbits trade it with spins that are not modelled.

In the code: `src/dynamics/invariants.cpp`; shown live in the Simulation and Diagnostics
panels. Tests: `tests/dynamics/test_invariants.cpp`.

## 6. Clocks

A clock at the centre of a body runs slow against coordinate time by

```
1 − dτ/dt = ( v²/2 + w_ext ) / c²
```

with v the body's speed and w_ext = Σ GM/r over the *other* bodies. The first term is the
slowing of a moving clock, the second that of a clock deep in a gravitational field. The
body's own potential is left out: for the Earth this makes τ the geocentric coordinate time
TCG, and the long-term mean of the expression is the IAU constant L_C (IAU 2000 Resolution
B1.5; Soffel et al. 2003). Terms of order c⁻⁴, about 10⁻¹⁶, are neglected.

In the code: `src/dynamics/clocks.cpp` (per body), `src/spacetime/metric.cpp` (`clock_rate_offset`,
for any place and velocity, from the full metric and evaluated without cancellation).
Tests: `tests/dynamics/test_clocks.cpp`, `tests/spacetime/test_metric.cpp` (clocks on the
ground slow by 6.97 × 10⁻¹⁰ = IAU L_G; GPS clocks gain 38.5 µs a day), and the ten-year run of
section 10.

## 7. The metric

The metric of the IAU 2000 resolutions (B1.3; Soffel et al. 2003), in coordinates
(ct, x, y, z). The IAU writes it for general relativity; the PPN parameters β and γ are put in
as in the PPN form of the same metric (Klioner & Soffel 2000), and a test checks that free
particles in it move as section 3 says, for any β and γ:

```
g_00 = −1 + 2w/c² − 2β w²/c⁴
g_0i = −2(1+γ) w_i / c³
g_ij = (1 + 2γ w/c²) δ_ij
```

with the potentials of N moving point masses

```
w   = Σ_A GM_A / r_A  +  (1/c²) Σ_A (GM_A / r_A) [ (1+γ) v_A² − (2β−1) Σ_{B≠A} GM_B / r_AB
                                                   − (n_A·v_A)²/2 − (x − x_A)·a_A / 2 ]
w_i = Σ_A GM_A v_A^i / r_A
```

(r_A the distance from body A, n_A the unit vector from A to the point, a_A the Newtonian
acceleration of A).

- What is stored is the *difference* from flat spacetime, h = g − diag(−1, 1, 1, 1): it is
  about 10⁻⁸, and would lose eight digits if kept as 1 + h.
- **Tidal tensor** E_ij = −∂²w/∂x_i∂x_j [1/s²]: the relative acceleration of neighbouring free
  particles per metre between them. E_ij/c² is the leading part of the Riemann tensor
  (its components R_0i0j). For one body, √(E_ij E_ij) = √6 GM/r³.
- **Kretschmann scalar** K = R_abcd R^abcd = 4(1+γ²) E_ij E_ij / c⁴ to leading order outside
  matter; for general relativity and one mass 48 (GM)²/(c⁴ r⁶), the Schwarzschild value to
  leading order (exactly that value when r is the areal radius; here r is the harmonic radius,
  which differs by a fraction of order GM/(c²r)).
- **Inside a body** the potential of a sphere of uniform density is used, GM(3R² − r²)/(2R³),
  so that pictures stay finite. The motion never evaluates the field there.

In the code: `src/spacetime/field.cpp`, `metric.cpp`; the sums over bodies are kernels
(`src/kernels/`). Tests: `tests/spacetime/test_metric.cpp` (the expanded Schwarzschild metric
for a mass at rest; the Lorentz-boosted one for a moving mass; where β and γ enter),
`tests/spacetime/test_field.cpp` (harmonic gauge condition, the wave equation at 1PN order),
`tests/kernels/test_field_kernels.cpp` (gradient and tidal tensor against derivatives of the
potential; Laplace's equation outside matter, Poisson's inside), `tests/spacetime/test_geodesic.cpp`.

## 8. What is drawn: the sheet

The rubber-sheet picture, drawn as a graph with a scale.

- **Depth = clock slowing.** Over one plane through space, the depth of the sheet at a place
  is s = w/c² = Σ GM/(c² r): the fraction by which a clock at rest there runs slow. This is
  the "curvature of time", the part of the metric (g_00) that makes slow bodies fall and
  orbit. It is **not** the shape of space, and nothing in the simulation rolls on it.
- **Scale.** `depth = scale · (s − floor)/reference` (linear) or
  `scale · ln(1 + (s − floor)/reference)` (logarithmic). The factor by which depth exceeds
  true proportion is shown on screen at all times, with a table from depth to slowing and to
  time lost per day.
- **Local field (default).** For an observer falling freely with the body A that the camera
  follows, the value and the slope of the other bodies' potential at A cannot be felt:
  everything in the neighbourhood falls together. The sheet then graphs

  ```
  s_local(x) = [ w(x) − w_ext(x_A) − ∇w_ext(x_A)·(x − x_A) ] / c²
  ```

  with w_ext the potential of every body but A. What remains of the other bodies is their
  tide. This is the potential of the IAU's local (e.g. geocentric) reference systems
  (Resolution B1.3 of 2000; Soffel et al. 2003, section 3.2). *Whole field* graphs s itself.
- **The level, and the flat grid.** Depth is measured from the level s = floor, which is
  the plane itself; with the scale fitted to the view, floor is the slowing at the
  shallowest place on the sheet in view. The flat grid drawn with the sheet is the sheet's
  grid at that level: the sheet as it would be drawn with no well in it, each line straight
  above (along the plane's normal) the line of the sheet that it becomes. It is something to
  compare the sheet with and no more. It is not "space without the body", and with the
  logarithmic scale the gap between the two is not in proportion to the slowing: the legend
  gives the scale.
- **How deep the scale runs.** With the scale fitted to the view, its deep end is the deepest
  level at which a body is placed. For a body large enough to see that is the bottom of its
  well. A body too small to see is drawn as a dot, and the bottom of its well is narrower
  than the dot: with a neutron star and its companion both in view, a hundred-thousandth of a
  pixel. Fitted to that, all the depth would go to a place that cannot be seen and the part
  of the well that can be would be drawn flat; so the deep end is then the bottom the well
  would have if the body had the size of its dot, 1.5 GM/(c² R_dot) plus the other bodies'
  part. The sheet itself is not changed: it goes on down inside the dot. The legend states
  the true bottom and says when it is too narrow to see.
- **Neutron stars and black holes.** The sum GM/(c² r) is the slowing in a weak field. For a
  single body at rest the exact value, in the harmonic coordinates used here, is
  1 − √((r − m)/(r + m)) with m = GM/c². The sum is more than that by 8 % at the surface of
  a neutron star (r ≈ 6 m) and by 21 % at most (at r = √2 m), and both reach 1, clocks
  standing still, at the horizon r = m. The well of a black hole is taken to
  end there: the scale and the legend go no deeper, and what the sheet does inside the
  black ball is the rounding it gives every body, with no meaning.
- **Level of detail** changes only how densely the surface is sampled. The field is evaluated
  exactly at every vertex and again at every pixel.
- **One slice of many.** s is a number at every point of space; the sheet shows it on one
  plane, and the plane is a choice. Three are offered: the ecliptic through the camera's
  focus; the plane through two bodies that is closest to the ecliptic; and the plane through
  a body A that is square to the line from A to a body B. Since GM_A/(c² r) depends on the
  distance from A alone, every plane through the centre of A shows the same well of A. In
  the third plane B is straight above A at its true distance, and (drawn as a true slice,
  heights kept) it floats there. Whether a body appears beside a well or above it is a
  property of the slice.
- **What depth says about motion.** c² times the depth of the well of A, in true proportion,
  is w_A = GM_A/r: the energy it takes to carry a kilogram from rest at r out of the well.
  A body B moving at v relative to A leaves if v ≥ v_esc = √(2G(M_A + M_B)/r), and has the
  fraction (v/v_esc)² of the energy it would need (the Moon: 0.47 to 0.53 round its orbit).
  With the linear scale the slope of the sheet is in proportion to the acceleration, which
  points downhill. That is all the picture has in common with a ball on a rubber sheet:
  nothing in it pulls a body down the slope, and the reason a body in orbit does not fall
  in is its sideways motion, which the sheet does not show.
- **The parts of the sheet.** What the sheet graphs is a sum over bodies, so it can be taken
  apart. In the whole field the part of body B is GM_B/(c² r_B). In the local field around A
  the part of A is that too, and the part of any other body B is what is left of it after
  its value and slope at A are taken off,

  ```
  s_B(x) = [ w_B(x) − w_B(x_A) − ∇w_B(x_A)·(x − x_A) ] / c²
         ≈ GM_B ρ² (3 cos²θ − 1) / (2 c² d³)
  ```

  for a place ρ from A in a direction θ from that of B, which is d away: the tide. It is
  positive (lowers the sheet) towards B and away from it and negative (raises it) across.
  The cross-section plots the sheet along a line, with and without one body's part.

In the code: `src/spacetime/fabric.cpp` (the mapping), `src/gfx/sheet.cpp` (the description
handed to a renderer), `src/view/fabric.cpp` (plane, scale, legend), `src/view/section.cpp`
(the cut and the parts), `src/view/guide.cpp` (the six steps and the numbers they quote),
`src/gfx_dawn/shaders/sheet*.wgsl` and `src/gfx_bgfx/shaders/` (the same in each renderer's
shader language). Tests: `tests/spacetime/test_fabric.cpp`, `tests/gfx/test_sheet.cpp` (the
shader's arithmetic repeated in single precision on the CPU against double precision),
`tests/renderers/test_sheet.cpp` (pixels against the CPU, for each renderer),
`tests/view/test_fabric.cpp`, `tests/view/test_section.cpp`, `tests/view/test_guide.cpp`.

### 8.1 The shells

The same quantity as the sheet's depth, shown in space instead of over a plane.

- **What a shell is.** A level surface of the clock slowing: all places x with s(x) = L, for
  s = Σ GM/(c² r) (*Whole field*) or s_local of section 8 (*As found falling with* the
  followed body), with the same rounding inside a body as the sheet has. For one body it is
  the sphere of radius GM/(c² L). A sheet over any plane has depth L exactly where that
  plane cuts the shell: the cut is the sheet's contour line at that depth, and it is drawn
  on the shells as a bright line.
- **Nothing is exaggerated.** The shells are drawn where they are, at the scale of the
  bodies. The only numbers the picture carries are the levels, and the legend lists them.
- **Which levels.** Round ones: 1, 1.5, 2, 3, 5 and 7 times the powers of ten between the
  least that is found near the edge of the ball the shells are looked for in and the most
  that is found just outside each body as it is drawn; if those are more than asked for,
  1, 2 and 5 times, then 1 and 3 times, then the powers of ten, then every second one. Where
  the most is less than three times the least (the whole field near a planet: the Sun's
  part varies by a part in a hundred across the Moon's orbit) those would be one shell or
  none, and whole multiples of 1, 2 or 5 times a power of ten are taken instead, evenly
  spaced.
- **Falling with a body: closed shells only.** What is left of the other bodies' field
  there is their tide, which is positive along the line to them and negative across it
  (section 8). Far from the followed body the level surfaces of small amounts are therefore
  open sheets that crowd along the cone on which the tide vanishes. They are left out: the
  least level drawn is more than anything found at the edge of the ball, so that every
  shell closes around a body in view. The tide still shows in the shape of those. From so
  far away that no shell closes outside what the body is drawn as, none is drawn and the
  panel says so. Of the whole field there are always shells.
- **How they are found (sampling, not physics).** On the CPU, in double precision
  (`src/spacetime/shells.cpp`): the field is evaluated at the nodes of a grid of spherical
  shells whose spacing grows with the distance from its centre; one corner is put into every
  cell that a level surface passes through and moved onto the surface along the field's
  slope by Newton's method until it is on the surface to rounding error. Where that does
  not settle, or would take the corner out of the direction of its own cell (a shell
  around a body at the grid's centre can be far smaller than the cells there, and the
  steps lead through the body to its far side), the corner is looked for along a stretch
  through the middle of the cell, from its nodes inside the surface to those outside.
  Corners of neighbouring cells are joined into triangles. Each
  corner carries the direction of the field's slope there, from the field and not from the
  triangles. The grid is centred on the camera's focus; around each body elsewhere the
  shells are found again on a finer grid of its own, and the two are blended. The level of
  detail changes the number of cells and nothing else.
- **How they are drawn (presentation).** See-through, adding their light; brighter where
  the line of sight grazes the surface, which outlines it; coloured from blue (least
  slowing) to a warm white; fading towards the edge of the ball. *Cut open* leaves out what
  lies on the side of the plane its normal points to.

In the code: `src/spacetime/shells.cpp` (`SlowingField`, `level_surfaces`, `round_levels`),
`src/view/shells.cpp` (the ball, the levels, the grids, the legend), `src/gfx/shells.cpp`
(what a renderer is given), `src/gfx_dawn/shaders/shells.wgsl` and
`src/gfx_bgfx/shaders/*_shell.sc`. Tests: `tests/spacetime/test_shells.cpp` (spheres of the
right radius around one body to rounding error; closed, outward-facing and without gaps
around two and three; the waist between two bodies; the round levels),
`tests/view/test_shells.cpp` (every scenario, from every body), `tests/gfx/test_shells.cpp`,
`tests/renderers/test_shells.cpp` (pixels of each renderer against where the shells are).

## 9. What is drawn: the lattice

A grid of lines through the space around the bodies. It shows the curvature of *space*
(g_ij), which the sheet does not.

**This picture is an illustration made for this program, not a standard method of physics.**
The effect it draws is real: in general relativity a sphere around a mass holds more volume
than flat space would give a sphere of the same surface area (Feynman's "excess radius",
*Lectures on Physics* vol. II, ch. 42). But how much "more room" there is at a given place is
measured here against the harmonic coordinates of the equations of motion, and other choices
of coordinates draw it differently; the order in which several bodies pull the grid in
(section 9.3) is also a choice made here. The standard picture of curved space is the
embedding diagram (Flamm 1916), which this program does not draw.

### 9.1 What it shows

By the metric of section 7 a small coordinate cube holds more space than its coordinate
volume: its proper volume is larger by the factor

```
√det(g_ij) = (1 + 2γ w/c²)^(3/2) ≈ 1 + 3γ w/c²
```

Around a mass there is more room than its surroundings would hold in flat space. The lattice
makes that visible: it is a grid that is regular in flat space, drawn so that each of its
cells holds the same amount of space. Near a mass the cells are therefore drawn smaller, and
the lines are drawn in towards it.

### 9.2 One body: exact

A node at the distance ρ from the body in the flat lattice is drawn at the distance r at which
the ball around the body holds as much (exaggerated) space as the ball of radius ρ holds in
flat space:

```
outside the body:  ρ³ = r³ + 3A (r² − R²/5)
inside it:         ρ³ = r³ + 3A (r³/R − r⁵/(5R³))          A = k · 3γ GM / (2c²)
```

(the proper volume of a coordinate ball of radius r, from the volume factor above, for a body
of uniform density and radius R; k is the exaggeration).

- The size of a cell as drawn is then exactly 1/(1 + k·3γw/c²) of its size in the flat
  lattice, for any k, however large. No two nodes are drawn at one place.
- **A is the pull.** Far from the body ρ − r → A: every distant node is drawn nearer the body
  by A. In truth (k = 1) A is

  | Sun | Jupiter | Earth | Moon |
  |---|---|---|---|
  | 2.215 km | 2.1 m | 6.65 mm | 0.082 mm |

- To first order in A (the real case) the displacement of a node is
  `u = −A (1 − R²/(5r²)) n`, with `div u = −k·3γw/c²` (`lattice_displacement`).

### 9.3 Several bodies

The lattice is drawn in by one body after another, the lightest first; each pulls in the
lattice as the lighter ones have left it, towards a centre chosen so that every body is drawn
where it is.

- Where the pulls are small, as the real ones are, this is the sum of the single pulls, in
  any order: the first-order law `div u = −k·3γw/c²` for the whole field.
- Where they are exaggerated until they can be seen, it is still a lattice: each pull keeps
  nodes in their order, so cells are squeezed but never folded over. (Adding strong pulls
  would fold them; a test makes sure they are not.)
- **Caveat:** for several bodies the equal-volume law holds exactly around a body on its own
  and to first order for the whole; two bodies of equal mass are treated alike only to second
  order in their pulls.

### 9.4 What it gets right, and what no such picture can

- **Volumes: right** (exactly for one body), measured against the coordinates used here. The
  density of nodes in the picture is the density of space in those coordinates.
- **Shapes of cells: not right.** A radial pull squeezes cells across the direction to the
  body (by 1 − A/r each way, far from it) and hardly along it. In truth, in these
  coordinates, lengths in *every* direction are shortened by the same fraction γGM/(c²r).
  No drawing in flat space can have all lengths right: a map that did would show that the
  space is flat. That it cannot be done is what curvature means.
- It is not an embedding diagram (Flamm's paraboloid is one, for a slice through one body);
  that is a possible next step.

### 9.5 How it is drawn (presentation, not physics)

- **Exaggeration.** One factor k for all bodies, shown on screen with the pull as drawn and
  as it is. It is fitted to the view: as large as it can be without any body drawing the
  lattice in by more than half of its distance from the middle of the view (the body in the
  middle: three tenths of the lattice's radius). The Fabric panel scales it, down to zero.
- **Which bodies.** By default a body far outside the lattice is left out, because it draws
  all of the lattice in almost alike (a shift, an even squeeze, an even bend), which shows
  nothing of that body and hides the others. Its pull comes in gradually from 16 down to 4
  lattice radii away. *Every body* applies all pulls whole; near a planet the Sun's then
  dominates, which is how they compare.
- **Newton's gravity** has flat space (γ = 0 in effect): with it the lattice is a regular
  grid, and the panel says why.
- **Brightness of the lines** shows a real quantity, not exaggerated; only its scale is fitted
  to the view (logarithmic, from the quietest to the strongest place in the lattice):
  - *Curvature* (default): the size of the tidal field, √(E_ij E_ij) [1/s²], of every body
    whole. Unlike the potential it cannot be made to vanish by falling freely.
  - *Clock slowing*: Σ GM/(c² r), as the depth of the sheet. A far body's part, nearly the
    same all over the lattice, is left out to the same degree as its pull.
- Lines also fade towards the edge of the lattice and are fainter on its far side, to keep
  the picture readable. That says nothing about the field.
- **Level of detail:** lines are drawn as short straight pieces between exactly placed
  points, and every other line fades out before the spacing doubles on zooming out. Sampling
  only.

In the code: `src/spacetime/fabric.cpp` (`LatticeMap`, `lattice_shift`), `src/gfx/lattice.cpp`
(what a renderer is given), `src/view/lattice.cpp` (size, exaggeration, which bodies, colour
scale, legend), `src/gfx_dawn/shaders/lattice.wgsl`. Tests: `tests/spacetime/test_lattice.cpp`
(equal volumes, limits, never folds), `tests/gfx/test_lattice.cpp` (the shader's arithmetic in
single precision: nodes within 3 millionths of the lattice's size, also with the Sun pulling
from 1.5 million lattice radii away), `tests/gfx_dawn/test_dawn_lattice.cpp` (pixels against
the CPU), `tests/view/test_lattice.cpp`.

## 10. Validation

Measured by `tests/integration/test_jpl_validation.cpp`. The numbers here are what it measures;
it fails if they grow past limits set somewhat above them (for example 0.1″ for Mercury's
advance, 3 parts in 10⁶ for L_C, 10⁻¹² for the energy and 5 cm for the change of step).
The solar system (Sun, eight planets, Moon, Pluto) is started from JPL's state at J2000.0 and
propagated; the difference from JPL's DE441 is:

| | 30 days | 1 year | 10 years |
|---|--:|--:|--:|
| Planets, with general relativity | 0.7 to 5.6 m | 0.09 to 0.28 km | 3.2 to 4.4 km |
| Planets, Newton alone | up to 9.2 km | up to 99 km | up to 1823 km |
| Moon, with general relativity | 1.8 km | 23 km | 195 km |
| Moon, with general relativity and the shapes of the Earth and the Sun | 36 m | 0.38 km | 6.8 km |
| The same, relative to the Earth | 39 m | 0.50 km | 5.6 km |
| Mercury relative to the Sun, without and with the shapes | 4.2 and 0.5 m | 107 and 14 m | 0.95 and 0.17 km |

The rows without shapes are point masses alone, the model the rest of this section is about.
With the shapes, the Moon comes some fifty times closer to JPL's; what is left of its 5.6 km is
the Moon's own shape and the tides (section 11). The few kilometres all bodies share after ten
years are the asteroids. The planets' distances from JPL above change by at most 0.13 km with
the shapes, the Earth's by 0.5 km, as it mirrors the Moon's (81 times smaller).

(The README has the table per body, under Validation.)

| Check | Result |
|---|---|
| Mercury's perihelion advance from relativity, Sun alone | 42.98″ per century |
| The same in the full solar system, over ten years | 42.96″ (expected 42.98 ± 0.05) |
| Its scaling with the PPN parameters | (2 + 2γ − β)/3 |
| Earth's mean clock rate against TCB over ten years | L_C to 1 part in 10⁶ |
| Energy over 10 000 lunar orbits (Sun, Earth, Moon) | conserved to 2 parts in 10¹⁵ |
| Doubling the step from 6 to 12 hours | moves no body by more than millimetres in a year: the table shows the model, not numerical error |
| Motion against the metric | the geodesic acceleration from section 7 equals section 3, for general relativity and other β, γ |
| Metric against the exact Schwarzschild solution | agrees at rest and Lorentz-boosted, to the order kept |
| Pulsars and S2: turning of the orbit and period by integration (`tests/integration/test_systems_validation.cpp`) | the table of section 2.1 |

### 10.1 A spacecraft: Ulysses

Measured by `tests/integration/test_ulysses.cpp`. The solar system of the table above and
Ulysses, a body without mass (section 2), are started from JPL's states at J2000.0, when the
craft was 4.2 au from the Sun and 35° south of the ecliptic, on its way in. The difference
between where gravity alone takes it and where JPL's trajectory has it:

| | 30 days | 1 year |
|---|--:|--:|
| Position | 125 km | 21 265 km |
| Velocity | 0.096 m/s | 2.1 m/s |
| Of the way travelled (0.23 au, 3.6 au) | 4 × 10⁻⁶ | 4 × 10⁻⁵ |
| Newton alone instead of relativity moves it by | 13 m | 3.9 km |
| Half the step changes it by | nothing | 2 µm |

Compared every second day of the first sixty (not kept as a test: it needs more of JPL's
data than is in the repository), the difference grows smoothly as ½at², 97 % of it along the
line from the Sun with the real craft the nearer: as if a steady a = 3.6 × 10⁻⁸ m/s² pushed
the real craft sunwards, a ten-thousandth of the Sun's pull at that distance. Between days
58 and 60 it jumps by another 15 km.

- **It is not this project's arithmetic.** A Newtonian integration of the same twelve states
  written separately (classical Runge–Kutta, plain Python, steps of an hour and of half an
  hour) ends 124.92 km from JPL's state, and 121.55 km along the line from the Sun: the
  same numbers. The planets in the same run are where JPL has them to metres (the table
  above), so it is not where they are or how they pull either.
- **It is not sunlight,** which pushes away from the Sun, and less: on an antenna of 8.6 m²
  and 350 kg about 1.6 × 10⁻⁷ m/s² at 1 au, 1 × 10⁻⁸ at 4.2 au.
- **What it is has not been established here.** The craft's own gas is the likely cause.
  Anderson et al. (2002, sections II F 2 and V D) describe Ulysses as a craft whose attitude
  was changed regularly throughout its mission, whose failed nutation damper called for
  manoeuvres by the hundred, for which what they measured changed after each manoeuvre and
  was "dominated by (what appear to be) gas leaks", and which could not be used to test
  gravity for that reason. The unmodelled acceleration they report for an earlier part of
  the flight, 1.2 × 10⁻⁹ m/s² towards the Sun, is thirty times less than what is found
  here, so that is not it either. It takes little: about 1.1 newton-seconds a day on 350 kg, which
  is less than a gram of hydrazine a day through a thruster. The craft set out with 33.5 kg.
- **What the test holds the code to.** The limits are what was found with a fifth more
  (150 km and 25 000 km), with the difference along the line from the Sun, and no change
  from halving the step. They would catch a change in how a body without mass is moved;
  they do not test relativity, whose part (13 m in a month) is ten thousand times smaller
  than the push that is not modelled. Two more tests do not depend on JPL's trajectory at
  all: the planets end on the very same numbers with the craft as without it, and a craft
  of 370 kg ends within a centimetre of the one without mass.
- The state JPL gives for 2010 is not compared with: by then its trajectory is a prediction.

### 10.2 Missions

Measured by `tests/integration/test_missions.cpp`. Each mission scenario starts from JPL
Horizons' state of the craft (its navigators' reconstructed trajectory) and the planets'
states (DE441) on one day, and is run with the program's own step control (section 4),
relativity on, to a later day on which its position is compared with JPL's again. Every
start is after the craft's last engine firing before the event shown; the firings after it
are not made. "Nearest" is the least distance between the centres among the steps, which are
short there; the real one is the published height of the pass plus the radius.

| Scenario | Start (TDB) | Compared on | Off by | Nearest here | Nearest, flown |
|---|---|---|--:|--:|--:|
| `voyager-1-jupiter` | 1979-02-01 | 1979-04-01 | 29 123 km | 348 549 km | 348 890 km |
| `voyager-2-saturn` | 1981-07-01 | 1981-10-01 | 49 050 km | 160 343 km | 161 000 km |
| `voyagers-leaving`, Voyager 1 | 1990-01-01 | 2000-01-01 | 181 791 km | | |
| `voyagers-leaving`, Voyager 2 | 1990-01-01 | 2000-01-01 | 43 547 km | | |
| `pioneer-10-jupiter` | 1973-11-01 | 1974-01-15 | 38 325 km | 202 246 km | about 204 000 km |
| `new-horizons-pluto` | 2015-06-15 | 2015-08-15 | 2 341 km | 15 490 km from Pluto and Charon's barycentre | 13 690 km from Pluto's centre |
| `cassini-earth` | 1999-08-15 | 1999-09-15 | 121 701 km | 7 464 km | 7 542 km |
| `juno-earth` | 2013-10-01 | 2013-11-15 | 44 641 km | 6 951 km | 6 930 km |
| `parker-solar-probe` (Venus) | 2024-11-01 | 2025-01-15 | 28 460 km | 6 413 km | about 6 430 km |
| `mangalyaan-mars` | 2014-06-15 | 2014-09-23 | 3 385 km | | |
| `chandrayaan-1-moon` | 2016-07-03 | 2016-07-10 | 661 km | 1 933 km | about 1 940 km |
| `chandrayaan-2-moon` | 2019-08-14 06:00 | 2019-08-20 03:00 | 1 820 km | | |
| `chandrayaan-3-moon` | 2023-08-01 06:00 | 2023-08-05 12:00 | 234 km | | |
| `artemis-1-moon` | 2022-11-17 | 2022-11-21 12:00 | 72 km | | |

Run on to 2026-01-01, the Voyagers are 2.4 million km (Voyager 1) and 1.4 million km
(Voyager 2) from JPL's positions, some 25 and 21 billion km from the Sun: 1 part in 10 000.
Parker Solar Probe comes within 6.86 million km of the Sun's centre on 24 December 2024 here.

- **Where the differences come from** has not been taken apart here: thruster firings too
  small to be called manoeuvres, sunlight and gas (section 10.1 measures such a push on
  Ulysses), the flattening of the planets beyond the Earth, and moons, which matter most where
  a craft passes between them (Voyager 1 passed inside Io's orbit). The Earth's shape
  (section 3.2) is included; of the passes here it changes Cassini's and Juno's, low over the
  Earth, by 9 000 and 200 km at the comparison, and the others by under 3 km. That it moves Cassini
  further from JPL's track says that something larger is missing there, not that the shape
  is wrong: its pass is 78 km lower here than flown. A craft that passes close to a planet
  turns a small error before the pass into a larger one after it.
- **The heights of the passes** come out within some tens of kilometres for the Earth and
  Venus, where the pass is a few days after the start. Where the start is weeks before, the
  difference grows with the time.
- **The limits in the test** are these numbers with about half again as much room; they
  catch a change in how bodies without mass are moved or how the step is shortened near a
  body.

## 11. Not modelled

In order of size.

| Left out | Size of the effect | Note |
|---|---|---|
| **The Moon's shape and turning; the tides** | Moon: 0.5 km after a year and 5.6 km after ten, relative to the Earth, of what is left with the Earth's shape (section 3.2) | DE440 integrates the Moon's turning with the orbits for its field to degree 6, and the tides that the Moon and the Sun raise on the Earth, which slow the Moon's orbit (3.8 cm a year further out). **The largest error for the Moon.** |
| Asteroids and Kuiper-belt objects | a few km for every planet after ten years | DE440 includes 343 asteroids, 30 Kuiper-belt objects and a ring for the rest. |
| Moons of other planets | none on the system's barycentre at this level | Each such planet stands for its whole system (GM and barycentre), as in the JPL ephemerides. The planet itself is not where the barycentre is: up to about 2000 km for Pluto, well under the planet's radius for the others. |
| Frame dragging by the Sun's spin (Lense–Thirring) | about −0.002″ per century on Mercury's perihelion | In DE440; g_0i here carries only the bodies' motion, not their spin. |
| Second post-Newtonian order | 10⁻¹⁶ of the Newtonian acceleration in the solar system; under 10⁻¹⁰ for the pulsars, 5 × 10⁻⁷ for S2 at its closest, 0.6 % for OJ 287 | (v/c)⁴; section 2.1 has what it does to each of those systems. |
| Gravitational radiation | none measurable in the solar system; the Hulse–Taylor pair comes 3.5 m closer a year, the double pulsar 7 mm a day | Nothing visible in a run of years. Needs 2.5PN radiation reaction. |
| Spin, tides and gas in the systems of section 2.1 | Cygnus X-1's star nearly fills the region its own gravity holds; OJ 287's larger hole spins | Every body is a point there too. |
| Engine firings of spacecraft | — | None is made: each mission scenario starts after one and its flight differs from the real one from the next (section 10.2). |
| Sizes of bodies in the motion | — | Bodies are points. The simulation stops where two touch (section 4): what a collision does is not modelled, nor that a body held together by its own gravity is pulled apart before it gets there (inside the Roche limit, about 2.4 radii of the heavier body for equal densities). |
| Light | — | No light rays, lensing or Shapiro delay yet; pictures are drawn as if light were instantaneous. |
| Non-gravitational forces | Planets: none that matters. **A spacecraft: 3.6 × 10⁻⁸ m/s² for Ulysses, which is 125 km after a month and 21 000 km after a year** | Sunlight, heat given off unevenly, thrusters and leaking gas. For a craft of a few hundred kilograms these are the largest thing left out by far: section 10.1. A spacecraft here is a body without mass in free fall, and a manoeuvre is not something a scenario can hold yet. |

In the pictures, additionally: the inside of a body is that of a uniform sphere; the sheet and
the lattice use the leading potential w = Σ GM/r without its c⁻² corrections (10⁻⁸ of what is
drawn).

## 12. Keeping this current

When one of these changes, the places to update are:

| If | Then |
|---|---|
| JPL revises the trajectory of a spacecraft (Horizons says when its file was made) | `tools/fetch_horizons.sh`, commit the file, and measure sections 10.1 and 10.2 again: their numbers and the limits in `tests/integration/test_ulysses.cpp` and `test_missions.cpp` are of the trajectory downloaded on 2026-12-15. |
| JPL releases a new planetary ephemeris (after DE440/DE441) | New GM values in `src/core/constants.cppm` (and the expected values in `tests/scenario/test_catalogue.cpp`); run `tools/fetch_horizons.sh` and commit the new `data/horizons/`; re-run the release tests and update the validation tables here and in the README; check whether the dynamical model of the new ephemeris changed (its paper's section on equations of motion). |
| CODATA adjusts G | `stf::constants::G`. Display only. |
| The IAU revises a resolution used here (reference systems, L_C, nominal radii) | Sections 1, 6, 7 and the constants. |
| New measurements of β, γ | Nothing by default: general relativity is β = γ = 1. The Simulation panel takes other values. |
| An item of section 11 is implemented | Move it out of that table, add its equations and source above, add its test to section 10, and update the Physics panel (`src/ui/panels.cpp`), which lists the same items to the user. |

Rules that keep the ledger honest:

- A constant enters the code only with its source in a comment beside it.
- Every equation has a test against something independent of its implementation: a closed
  form, an exact solution, a different derivation, or JPL's numbers.
- Level of detail may change how densely something is *sampled for drawing*. It never changes
  what the physics computes.
- Anything exaggerated for display carries its factor on screen.

## 13. References

Every source cited here, with its full reference, is listed in [REFERENCES.md](REFERENCES.md),
which is also compiled into the programs (`spacetime_fabric --credits`, `stf credits`).
