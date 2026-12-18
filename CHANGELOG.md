# Changelog

What changes from one version to the next, for people who use the program or the engine. The
format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html): before 1.0, a minor version may
change the C interface, the commands and the CMake package.

## [Unreleased]

The first public version, 0.1.0.

### Added

- **Physics:** N bodies under the first post-Newtonian equations of general relativity
  (Einstein–Infeld–Hoffmann, with the PPN parameters β and γ), or Newton's law for comparison,
  integrated by implicit Gauss–Legendre Runge–Kutta methods of order 4, 6 and 8. Conserved
  quantities, clock rates, the metric and the tidal curvature anywhere.
- **Validation** against JPL: the solar system from JPL Horizons at J2000.0 against the DE441
  ephemeris over 30 days, a year and ten years; Mercury's perihelion advance; Earth's clock
  rate against the IAU's L_C; the Ulysses spacecraft against the path it was tracked on.
- **Scenarios:** the solar system and its parts, stars, pulsars and black holes from published
  orbits; changing a body's speed, distance or mass while it runs (What if); bodies put in and
  taken out; scenarios of one's own kept as text files.
- **Inner loops** in four switchable implementations (scalar, Eigen, Highway, xsimd) that
  compute the same numbers to within rounding, with a benchmark.
- **The fabric drawn** as a sheet of clock slowing with a scale and a profile, as shells of
  equal clock slowing in three dimensions, or as a lattice through space; a guide that
  explains the sheet in six steps.
- **Two renderers**, Dawn (WebGPU) and bgfx, chosen at build time and switchable while the
  program runs, held by the tests to draw the same pictures. On Windows bgfx is the one used
  unless Dawn is asked for; Dawn on Direct3D 12 compiles its shaders with Microsoft's DXC
  (release 1.10, which the build downloads and puts beside the program). Dawn keeps what it
  compiles in the per-user cache for the next start (`--shader-cache`, `--no-shader-cache`;
  the Preferences panel and `--clear-shader-cache` delete it), and compiles on threads of its
  own while the window says what it is doing; closing the window or choosing another API
  meanwhile does not wait for it.
- **The application** with Dear ImGui panels, preferences that are remembered, screenshots and
  a command line for every setting; pictures in step with the display, and a frame rate
  limit with or without it (`--frame-limit`, the Preferences panel, `preferences_set`); what
  each mouse button and Shift do over the picture, the direction of the wheel and how far a
  notch zooms, set in the Preferences panel. Plots are marked in the unit that suits their
  numbers, named on the axis, rather than in powers of ten: time from nanoseconds to
  centuries; lengths from ångströms through kilometres, light-seconds, million km, au,
  light-days and light-months to light-years (each of the large ones from half of one);
  angles from microarcseconds to degrees; energies and momenta with the SI prefixes.
- **The engine as a library:** C++ modules (`stf.engine`), a C interface (`stf.h`, static and
  shared), the command-line program `stf`, and an installed CMake package.
- **Automation:** 32 commands as JSON-RPC 2.0 and as MCP tools, through `stf serve` and
  `spacetime_fabric --serve`.
- **Credits in every program:** `spacetime_fabric --credits`, `stf credits` and *Help → About*
  show who made the program, the scientific references, the licence of every open-source
  component in the build, and the program's own licence; an installation carries the same
  files. The About window lays out the credits and references as their Markdown means, with
  links that open in the browser. See [CREDITS.md](CREDITS.md).
- **Documentation for beginners:** a user guide ([docs/USER_GUIDE.md](docs/USER_GUIDE.md))
  that says which pictures are standard science, which are this program's own illustrations,
  and what is not proven.

[Unreleased]: https://github.com/codesarl1/spacetime-fabric/commits/main
