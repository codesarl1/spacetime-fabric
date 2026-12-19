# Changelog

What changes from one version to the next, for people who use the program or the engine. The
format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html): before 1.0, a minor version may
change the C interface, the commands and the CMake package.

## [Unreleased]

### Added

- The program has an icon: a square lattice drawn in toward a body at its centre. It is drawn
  by the program itself at every size. Windows shows it on the program and its window; macOS
  shows it in the Dock while the program runs; Linux shows it on the window with X11, and
  the installation puts it, with an entry for the desktop's menus, where desktops look.

### Changed

- The `GPU:` line, the Performance panel and the Preferences panel say which shader arithmetic
  is in effect where the GPU API does not let it be chosen: Vulkan and OpenGL leave it to the
  driver, and bgfx's shaders for Direct3D are always exact.
- The Preferences panel calls keeping step with the display **VSync**, and gives frame rate
  limits as plain numbers.
- `picture_save` and `picture_describe` take pictures up to 8192 pixels a side, the largest
  every GPU draws (16384 was offered, and a picture that wide came out squeezed).
- `picture_describe` gives the sheet's exaggeration at its level and in its deepest well, as
  its legend does.
- The automation no longer offers the MCP revision 2025-03-26, which has servers take lists of
  messages.

### Fixed

- **In step with the display on Windows:** the program drew at most about 60 pictures a
  second with Dawn, and about 110 with bgfx, whatever the display's rate. A frame that came
  back from the display sooner than one could take it was waited out with a sleep that
  Windows ends only at the next tick of its 15.6 ms clock. It is now waited out with the
  precise timer the frame rate limit uses, and only if it took less than half the time
  between two pictures on the fastest display connected: 165 a second on a 165 Hz display.
- The engine stops a step that would give positions or speeds that are not numbers (two
  bodies at one place, or numbers too large) instead of going on with them, and says why;
  `stf run` says when steps were shortened. A step of zero or less is refused.
- Scenario files: two bodies at one place, and the keys `barycentre`, `barycenter` and
  `every`, are refused with the line they are on; a leading byte-order mark is skipped; only
  ordinary files of at most 16 MB are read (a pipe made `stf serve` wait for ever).
- Automation: a file name with a NUL or another control character in it is refused (the name
  was cut at the NUL, so `scenario_save` could write a file of another kind).
- The C interface reads and writes file names as UTF-8 on every system, keeps the clocks
  through changes to the system, and refuses colours outside 0 to 1.
- The Cross-section went on below a black hole's horizon; it ends there.
- Numbers on screen: the colours of the trails and the Graph panel's readings ran out of units
  ("0.00 mm/s²"), and the guide's clock slowings stopped at milliseconds; one of a unit is
  singular ("1 hour").
- The Physics panel described the spacecraft scenarios as systems of stars.
- Two bodies of one name could not be told apart in the lists of bodies; numbers typed into a
  slider are held to its range; the slider hints say Cmd-click on macOS.
- Dawn: a pipeline the GPU cannot make is left out instead of crashing the program. Both
  renderers: a picture read back too late no longer writes to freed memory.
- The licence notices list SPIR-V Tools, the Vulkan Headers and the Vulkan Utility Libraries
  where Dawn builds them in. On Windows, the DXC library in the download cache is checked
  against its archive at every configure.

## [0.1.0] - 2026-12-19

The first public version.

### Added

- **Physics:** N bodies under the first post-Newtonian equations of general relativity
  (Einstein–Infeld–Hoffmann, with the PPN parameters β and γ), or Newton's law for comparison,
  integrated by implicit Gauss–Legendre Runge–Kutta methods of order 4, 6 and 8. Conserved
  quantities, clock rates, the metric and the tidal curvature anywhere.
- **The shapes of the bodies:** the pull of the Earth's equatorial bulge and of the rest of its
  shape that is the same all round its axis (the zonal harmonics J2 to J5, about an axis that
  precesses and nods as in JPL's DE440), and of the Sun's flattening (J2); each body is pulled
  back in return. Over ten years they bring the Moon from 195 km off JPL's ephemeris to 7 km.
  Effects beyond point masses can be left out of a build (`STF_EFFECTS`) and switched off
  while the program runs (the Simulation panel, `stf run --effects`, `simulation_set`,
  `stf_set_effect`).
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
- **Automation:** 33 commands as JSON-RPC 2.0 and as MCP tools, through `stf serve` and
  `spacetime_fabric --serve`.
- **Credits in every program:** `spacetime_fabric --credits`, `stf credits` and *Help → About*
  show who made the program, the scientific references, the licence of every open-source
  component in the build, and the program's own licence; an installation carries the same
  files. The About window lays out the credits and references as their Markdown means, with
  links that open in the browser. See [CREDITS.md](CREDITS.md).
- **Documentation for beginners:** a user guide ([docs/USER_GUIDE.md](docs/USER_GUIDE.md))
  that says which pictures are standard science, which are this program's own illustrations,
  and what is not proven.

[Unreleased]: https://github.com/codesarl1/spacetime-fabric/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/codesarl1/spacetime-fabric/releases/tag/v0.1.0
