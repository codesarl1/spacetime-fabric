# Spacetime Fabric

<img src="docs/icon.svg" alt="" width="96" align="right">

A program that moves planets, stars and black holes by Einstein's theory of gravity, and draws
in 3D the "fabric of spacetime" around them, with the real numbers behind every picture.

**Not a scientific instrument.** It is made by an engineer who loves space, not by an
astrophysicist, with an AI model doing most of the work (see [Who made it](#who-made-it)). It
tries hard to follow published science and says where it does not know. Corrections are
welcome.

## Gravity in plain words

Everything that has mass pulls on everything else. That is gravity: it is why a dropped ball
falls, why the Moon goes round the Earth and why the Earth goes round the Sun. Isaac Newton
wrote down rules for this pull in 1687, and they are still good enough to fly to the Moon.

In 1915 Albert Einstein found a deeper explanation, called **general relativity**. Heavy
things change the space and the time around them:

- **Time runs slower near a heavy body.** A clock on the ground loses about 60 millionths of a
  second a day compared with a clock far from the Earth. That is far too little to notice, but
  it has been measured, and the GPS satellites in your phone's maps have to be corrected for
  it, or they would drift off by kilometres a day.
- **There is a little more room near a heavy body** than there would be if it were not there.
- Something moving freely, like the Moon, follows the straightest path it can through this
  changed space and time. Those paths are the orbits we see.

This changed space and time is often called the **fabric of spacetime**, and pictured as a
stretched rubber sheet with a heavy ball making a dent in it. That picture helps, but it also
misleads, and this program explains why. It draws the real numbers in three ways, and a guide
inside the program goes through what the most famous picture shows and what it does not, in
six steps.

## What it does

- **Moves bodies by Einstein's equations**, in the form NASA's Jet Propulsion Laboratory
  (JPL) uses for its tables of where the planets are, and checks the result against those
  tables (see [Validation](#validation)).
- **Draws the fabric** in three ways: as the familiar sheet, as shells in space on which
  clocks run equally slowly, and as a grid drawn in towards the masses. The effects are far
  too small to see, so the sheet and the grid are exaggerated, and by how much is always on
  the screen; the shells are drawn as they are.
- **Comes with real systems:** the Earth and Moon, the solar system, the nearest stars,
  pulsars, and black holes, each from published measurements, and missions that flew:
  Voyager 1 and 2, Pioneer 10, New Horizons, Cassini, Juno, Parker Solar Probe, Mangalyaan,
  Chandrayaan-1, -2 and -3, Artemis I and Ulysses, started where JPL had them.
- **Graphs anything against anything:** distance, speed, energy, eccentricity or clock
  slowing of any body, measured from any other, against time or against each other; every
  graph reads off its values under the mouse and zooms in on the smallest detail.
- **Answers "what if?":** give the Moon more speed, take a planet away, add a black hole, and
  watch what happens.
- **Works without a person:** the engine is a library for other programs, a command-line
  tool, and a set of commands another program (or an AI assistant) can drive.

The [user guide](docs/USER_GUIDE.md) explains how to use it and how to read every picture.

## How true is it?

The motion of the bodies comes from equations and measurements published by scientists, each
listed with its source in [docs/PHYSICS.md](docs/PHYSICS.md) and
[docs/REFERENCES.md](docs/REFERENCES.md). The pictures are drawings of those numbers, and a
drawing always has to choose. Each is marked:

| What is shown | How true is it? |
|---|---|
| Where the bodies are and how they move | Real, to the accuracy in [Validation](#validation) |
| Spacecraft | Real starting points; gravity alone after that, no engine firings |
| The sheet ("gravity well") | A standard teaching picture, drawn as a graph of how slowly clocks run |
| The shells | Standard: surfaces on which clocks run equally slowly |
| The lattice | This program's own way of drawing a real effect |
| OJ 287's two black holes, the planet Proxima d | **Not proven:** a proposed model, and a candidate planet not yet confirmed |

Near black holes, and wherever bodies move at a good part of the speed of light, the equations
used here are no longer accurate; the program says so where it matters.

## Who made it

Spacetime Fabric is by **Jaydeep Saravaiya**, an engineer who follows space exploration and
the theories that get discovered, tested and sometimes overturned.

**Most of the work was done by Claude, an AI model made by Anthropic.** Claude wrote nearly
all of the code, the tests and the documentation, and looked up the physics and the published
measurements. Jaydeep decided what to build, chose between the options, tried the program
out, asked for changes, and is responsible for what is published.

Jaydeep is not an astrophysicist and cannot vouch for the physics as an expert could. If you
find a mistake, please open an issue: see [CONTRIBUTING.md](CONTRIBUTING.md).

The program is built on a great deal of open-source software and on data from NASA/JPL:
[CREDITS.md](CREDITS.md) lists all of it.

## Download

Each [release](https://github.com/codesarl1/spacetime-fabric/releases) has the programs ready
to run:

| System | File | Needs |
|---|---|---|
| macOS | `spacetime-fabric-<version>-macos-arm64.zip` | A Mac with Apple silicon (M1 or later) and macOS 26 or newer |
| Linux | `spacetime-fabric-<version>-linux-x86_64.tar.gz` | A 64-bit PC with Ubuntu 24.04 or a system as recent (glibc 2.39 or newer), and Vulkan or OpenGL drivers |
| Windows | `spacetime-fabric-<version>-windows-x86_64.zip` | 64-bit Windows 10 or 11 |

Unpack it and start `bin/spacetime_fabric` (`bin\spacetime_fabric.exe` on Windows). Beside it
are `stf`, the program for the command line, and the engine's libraries and header for
programs of your own; `share/doc/SpacetimeFabric` has the licence and the credits.

The programs are not signed, so the first time the system warns about them:

- **macOS** says the developer cannot be verified. Clear the mark macOS puts on downloaded
  files with `xattr -dr com.apple.quarantine spacetime-fabric-*`, or allow the program once
  under System Settings → Privacy & Security → Open Anyway.
- **Windows** shows "Windows protected your PC": choose More info → Run anyway.

To check a download, `SHA256SUMS` beside the packages has the checksum of each:
`shasum -a 256 -c SHA256SUMS --ignore-missing` on macOS, `sha256sum -c SHA256SUMS
--ignore-missing` on Linux. Each package also has an attestation, signed through GitHub, that
it was built by this repository's CI from the release's tag; [GitHub's command
line](https://cli.github.com) checks it with `gh attestation verify <file> --repo
codesarl1/spacetime-fabric`.

## Quick start

To build it yourself, on macOS with [Homebrew](https://brew.sh):

```sh
brew install llvm ninja cmake
cmake --preset release && cmake --build --preset release   # the first build takes a while
build/release/src/app/spacetime_fabric                     # the Earth and the Moon
build/release/src/app/spacetime_fabric --guide 1           # the guide to the sheet, from step 1
```

On Windows, with the [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/)
(the workload "Desktop development with C++", for Microsoft's C++ library and the Windows
SDK), LLVM 23 from [its releases](https://github.com/llvm/llvm-project/releases) or the LLVM
installer, Ninja, CMake and Python 3, in Git Bash or PowerShell 7 (Windows PowerShell 5.1
has no `&&`: there, run the commands one after the other):

```sh
cmake --preset release && cmake --build --preset release   # the first build takes a while
build/release/src/app/spacetime_fabric.exe
```

LLVM is looked for in `C:\Program Files\LLVM`; unpacked anywhere else (no administrator's
rights needed), the environment variable `STF_LLVM_ROOT` says where. CMake cannot run the
`python` of pyenv-win, which is a script: name the interpreter itself with
`-DPython3_EXECUTABLE=<path to python.exe>`. Visual Studio's own Ninja will do
(`Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja` in the Build Tools).

What else it can be asked, and how to read what it shows: [docs/USER_GUIDE.md](docs/USER_GUIDE.md).

## Requirements

### To build anything

| | Minimum | Tested with |
|---|---|---|
| C++ compiler | Upstream LLVM/Clang 23, with its libc++ | Clang 23.1.7 |
| CMake | 3.30 | 4.1.2 |
| Ninja | 1.11 | 1.13.2 |
| git | any recent version | |
| Network | at the first configure: the dependencies are downloaded into `.deps/`, each pinned to a commit | |

The project's own code is written as C++20 named modules in C++23, which only a recent
upstream Clang builds reliably. Apple's clang cannot build it (it ships with modules
disabled), so macOS uses upstream LLVM from Homebrew, installed beside Apple's compiler:

```sh
brew install llvm ninja
```

Binaries built this way use the C++ runtime that ships with macOS and do not depend on Homebrew.

**Platforms.** Everything has been built and tested on **macOS 27.2 on an Apple M4** (Metal),
and on **Windows 11 on an Intel x86-64 laptop with an NVIDIA RTX 3070 and Intel UHD
graphics** (Clang 23.1.7 with the Visual Studio 2026 Build Tools; Direct3D 12 and 11,
Vulkan, OpenGL, and WARP on the CPU). Linux has a toolchain description in
`cmake/toolchains/` and is built and tested by the CI workflow, but has not been run on a
desktop yet.

### What each part needs

The engine is always built; everything else is optional and has a switch. Dependencies are
downloaded at configure time only when a switch needs them.

| Part | Modules and programs | Built | Switch | Needs, besides the toolchain |
|---|---|---|---|---|
| Engine | `stf.core`, `stf.kernels`, `stf.dynamics`, `stf.scenario`, `stf.spacetime`, `stf.sim`, and `stf.engine` for all of them | always | | Eigen 5.0.1 |
| More kernel sets | the Highway and xsimd implementations in `stf.kernels` | optional; on in every preset but `minimal` | `STF_ENABLE_HIGHWAY`, `STF_ENABLE_XSIMD` | Highway 1.4.0, xsimd 14.3.0 |
| The picture as data | `stf.gfx`, `stf.view` | always (they need no GPU) | | |
| C interface | `stf::c` (static), `libstf` (shared) | always; the shared one optionally | `STF_C_API_SHARED` (on) | |
| Command line | `stf` | always | | |
| Automation | `stf.control`, `stf serve`, `spacetime_fabric --serve` | optional, on by default | `STF_AUTOMATION` | nlohmann/json 3.12.0 |
| Dawn renderer | `stf.gfx_dawn` | optional, the default renderer except on Windows | `STF_RENDERERS` contains `dawn` | Dawn (0.6 GB of sources), Python 3 (Dawn generates code at build time) |
| bgfx renderer | `stf.gfx_bgfx` | optional, the default renderer on Windows | `STF_RENDERERS` contains `bgfx` | bgfx, bx and bimg (0.4 GB of sources) |
| Application | `stf.renderers`, `stf.ui`, `spacetime_fabric` | when there is at least one renderer | `STF_RENDERERS` is not `none` | GLFW 3.5.1, Dear ImGui 1.93.1 (docking), ImPlot 1.1, stb_image_write; the typefaces of `STF_FONTS` |
| Tests | `tests/` | optional, on by default | `STF_BUILD_TESTS` | Catch2 3.16.1 |
| Layout targets | `format`, `format-check` | when clang-format is found | | clang-format (comes with LLVM) |

On Linux, the application also needs the development packages of the window system and of
OpenGL and Vulkan (X11, Wayland, xkbcommon, Mesa: the CI workflow lists them). On Windows it
needs the Windows SDK.

### The smallest builds

| To get | Preset | Downloads | Build tree |
|---|---|---|---|
| The engine, the C interface, `stf` and their tests | `minimal` | 40 MB (Eigen, Catch2) | 0.8 GB |
| The same with every kernel set and automation | `headless-release` | 80 MB | 0.9 GB |
| The application, optimised, with one of each alternative (bgfx alone) | `lean` | 0.5 GB | 1.1 GB |
| The application, optimised, with both renderers | `release` | 1.1 GB | 1.3 GB |
| Everything, for development (Debug, sanitizers) | `dev` | 1.1 GB | 7.4 GB |

Sizes are measured on macOS. All build trees share the one `.deps/` directory. Building runs
one compiler per processor core; if the machine runs short of memory, run fewer
(`cmake --build --preset release -j4`). The project was developed on a machine with 24 GB;
less has not been tried.

### To run the application

A GPU, or a CPU adapter that offers one of these interfaces:

| System | Through Dawn | Through bgfx |
|---|---|---|
| macOS | Metal | Metal |
| Windows | Direct3D 12, Direct3D 11, Vulkan | Direct3D 12, Direct3D 11, Vulkan, OpenGL 4.3 |
| Linux | Vulkan, OpenGL, OpenGL ES | Vulkan, OpenGL 4.3, OpenGL ES 3.0 |

Metal and the Windows interfaces have been exercised, Linux's only in CI
([docs/RENDERERS.md](docs/RENDERERS.md#gpu-apis-each-reaches) has the details). On Windows,
bgfx is the one used unless Dawn is asked for. Dawn compiles its shaders when the program
starts: through Direct3D 12 with Microsoft's DXC, which the build downloads (release 1.10)
and puts beside the programs, in a second; through Direct3D 11, which has only FXC, in
nearly seven minutes the first time, while the window says what it is compiling. It keeps them in the
per-user cache, and later starts take under a second. Without a GPU, `--gpu-software` takes the system's software adapter: WARP
on Windows (through Direct3D), Mesa on Linux (for bgfx, WARP only). `spacetime_fabric --list-gpu` lists what the
build can use on the machine, and `--gpu-api` chooses. The engine, the C interface and `stf`
need no GPU at all.

## Build and test

```sh
cmake --preset headless          # physics and tests only, no graphics dependencies
cmake --build --preset headless
ctest --preset headless
```

With the renderer and the application:

```sh
cmake --preset release           # optimised: the one to run
cmake --build --preset release   # first build compiles Dawn and bgfx's shader compiler: some minutes
build/release/src/app/spacetime_fabric

cmake --preset dev               # Debug, sanitizers on our own code, lightly optimised: the one to develop with
cmake --build --preset dev
ctest --preset dev               # everything that needs no GPU
ctest --preset dev-gpu           # draws pictures and the whole interface on the GPU; windows appear briefly
```

Presets: `headless`, `headless-release`, `dev`, `release`, `minimal` (no renderer, no
SIMD library, no automation and no effects beyond point masses: the leanest configuration,
kept building and tested), and
`lean`: the whole application with one of each alternative (bgfx, the smaller renderer,
through the system's own GPU API; one typeface; no SIMD library). What it still offers is
what every build has: the inner loops as plain loops or with Eigen, its typeface or Dear
ImGui's own, and the settings of the shaders' arithmetic:

```sh
cmake --preset lean && cmake --build --preset lean
build/lean/src/app/spacetime_fabric
ctest --preset lean && ctest --preset lean-gpu
```

The `dev` build checks every memory access and is only lightly optimised (`-O1`, the
`STF_OPTIMIZE_DEBUG` switch), which makes the physics three to nine times slower than in
`release`; without that switch it would be forty to several hundred times. The application
stays smooth in all of them: the physics gets a fixed share of each frame, and a time warp it
cannot keep up with runs slower than asked (and says so) rather than taking longer steps.

The Debug presets (`headless`, `dev`) skip the tests tagged `[long]`, which simulate ten years
and more and take minutes without optimisation. The release presets run everything:

```sh
cmake --preset headless-release && cmake --build --preset headless-release
ctest --preset headless-release
```

Dependency sources are downloaded once into `.deps/` (about 1 GB with both rendering
libraries: Dawn 0.6 GB, bgfx 0.4 GB) and shared by all build trees; each is pinned to a
commit. For Dawn only the sub-dependencies of the enabled GPU APIs are fetched.


## The engine without the display

The program that draws is one user of the engine, and not a necessary one. The engine is
installed as a library that knows nothing of pictures, to be used from a program of your
own:

```sh
cmake --preset headless-release && cmake --build --preset headless-release
cmake --install build/headless-release --prefix <prefix>
```

| | |
|---|---|
| From C++ | `find_package(SpacetimeFabric)`, link `stf::engine`, `import stf.engine;` (with the Clang that built it) |
| From C, with any compiler | `#include <stf/stf.h>`, link `stf::c` or `libstf`: 71 functions for scenarios, stepping, the law of gravity, what is conserved, changing the system, the field, and the three forms of the fabric as numbers |
| From anything that loads C libraries | `libstf`, e.g. with Python's `ctypes` ([examples/python/shells.py](examples/python/shells.py)) |
| From a shell | `stf run solar-system --for 1yr --every 30d > planets.csv` (also `list`, `scenario`, `--format json`, `--model newton`, `--effects none`, `--file`) |

[examples/](examples) is a project of its own that builds against an installed copy, in C,
C++ and Python, and a test does exactly that with every build. [docs/ENGINE.md](docs/ENGINE.md)
has the rest.

## Driven by a program

Nothing here needs a person at the mouse. Everything that can be done to a session (load
and change scenarios, move time, put bodies in and take them out, choose what is shown and
from where, read back what the picture says) is a command with a name, and the commands are
offered as JSON-RPC 2.0 and as tools of the Model Context Protocol (MCP), by which the
clients of language models drive programs:

```sh
stf serve solar-system                # a session at the other end of a pipe: a line of JSON in, a line out
spacetime_fabric --serve --paused     # the same with the window: a program drives, a person watches
```

```json
{"mcpServers": {"spacetime-fabric": {"command": "/path/to/bin/stf", "args": ["serve", "solar-system"]}}}
```

The program with the window has the commands that take one as well: the picture or the
whole window saved as a PNG file, the panels, the guide, and what the Preferences panel
chooses. [docs/AUTOMATION.md](docs/AUTOMATION.md) lists the 33 commands, and says what the
server will not do: it writes scenario and picture files and no others, over nothing
unasked, and it listens nowhere.

## Build switches

Every alternative integration is a switch, so configurations can be compared and a lean build
compiles nothing it does not use.

| CMake option | Values | Effect |
|---|---|---|
| `STF_RENDERERS` | `dawn` (default; `bgfx` on Windows), `bgfx`, both (`dawn;bgfx`), `none` | Rendering libraries to build; with both, the first is the one used unless `--renderer` or the Preferences panel chooses the other, except on Windows, where bgfx comes first. `none` is headless. The `dev` and `release` presets build both. |
| `STF_DXC_DIRECTORY` | a folder; empty: DXC 1.10.2611, downloaded from Microsoft's release on GitHub and checked against its hash | Windows, with Dawn: where another `dxcompiler.dll` is (DXC 1.8.2502 or newer, open source; the Windows SDK's `Redist/D3D/x64` has one). It goes beside the programs and into the package, and Direct3D 12 compiles Dawn's shaders with it in a second. A folder without it leaves Dawn FXC, which takes minutes the first time. |
| `STF_GPU_APIS` | `auto` (default), `native`, or a list of `metal`, `d3d12`, `d3d11`, `vulkan`, `opengl`, `opengles` | Native GPU APIs compiled in. `auto` is everything the OS offers; `native` is its own one alone (Metal, Direct3D 12 or Vulkan). |
| `STF_BUNDLE_SOFTWARE_RENDERER` | `OFF` (default), `ON` | Build a CPU renderer into the application. |
| `STF_FONTS` | `plex;b612` (default), either alone, `none` | Typefaces compiled into the interface (420 kB of the program for `plex`, 250 kB for `b612`); the first is the one used unless `--font` or the Preferences panel chooses another. `none` leaves Dear ImGui's built-in one, which is always there as `classic`. |
| `STF_SIMD` | `scalar`, `eigen` (default), `highway`, `xsimd` | Kernel implementation used unless `--simd` or the Preferences panel chooses another. |
| `STF_EFFECTS` | `figures` (default), `none` | What the motion can take into account beyond point masses, compiled in: `figures` is the shapes of the Earth and the Sun. Each effect built in is on unless switched off while the program runs (Simulation panel, `simulation_set`, `stf run --effects`, `stf_set_effect`). `none` is point masses alone; the `minimal` preset chooses it. |
| `STF_ENABLE_HIGHWAY`, `STF_ENABLE_XSIMD` | `OFF` (default), `ON` | Also build those kernel sets (and fetch the library), to choose at run time and to compare. The presets turn both on. |
| `STF_C_API_SHARED` | `ON` (default), `OFF` | Also build the engine's C interface as a shared library (`libstf`), for programs in other languages. The static one (`stf::c`) is always built. |
| `STF_AUTOMATION` | `ON` (default), `OFF` | Build what lets a program drive a session: the module `stf.control`, the command `stf serve` and the option `spacetime_fabric --serve` (JSON-RPC 2.0 and MCP). Fetches nlohmann/json. The `minimal` preset turns it off. |
| `STF_CXX_STANDARD` | `23` (default), `26` | Language standard for the project's own code. |
| `STF_SANITIZE` | `OFF`, `ON` | AddressSanitizer and UBSan on the project's own code (Linux and macOS; on Windows LLVM's sanitizers need the release C runtime, so they are left out). |
| `STF_OPTIMIZE_DEBUG` | `OFF` (default), `ON` | Compile the project's own code with `-O1` in Debug builds: the tests run several times faster, a debugger shows a little less. The `dev` and `headless` presets turn it on. |
| `STF_STATIC_RUNTIME` | `OFF` (default), `ON` | Link the C++ library into the programs (Linux: LLVM's libc++; Windows: Microsoft's), so that they run where it is not installed. The packages are built with it. On macOS the programs use the system's own libc++, which every Mac has. |
| `STF_WARNINGS_AS_ERRORS` | `ON` (default), `OFF` | Stop the build at a warning in the project's own code. |
| `STF_DEPS_CACHE` | a folder; default `.deps` in the source folder | Where the libraries the build fetches are downloaded, once for every build folder. |

Not every value is implemented yet (`STF_BUNDLE_SOFTWARE_RENDERER=ON` is not); an
unimplemented choice fails at configure time with a message saying so.

Both rendering libraries draw the same pictures from the same description of a frame, which
the tests hold them to. [docs/RENDERERS.md](docs/RENDERERS.md) compares what each costs to
build, how large and how fast it is, and which GPU APIs it reaches
(`build/release/tests/bench/stf_render_bench` repeats the timing).

The typefaces are IBM Plex Sans (IBM), a neutral technical sans, and B612 (Airbus, Intactile
Design, ENAC and Université de Toulouse), drawn to be read at a glance on the displays of an
aircraft's cockpit. Both are under the SIL Open Font License 1.1, which allows building them
into a program; their licence texts are downloaded next to them into `.deps/`, and a copy of
the program handed on must come with them. Both have figures of one width, so numbers do not
jitter as they change, and the signs the interface prints (², ³, µ, ×). Every typeface is
drawn at the same size, so choosing another changes the letters and not the layout.

All kernel sets compute the same numbers to within rounding (the last digit or so), which the
tests hold them to; they differ in speed.
[docs/BENCHMARKS.md](docs/BENCHMARKS.md) has the measurements (`build/headless-release/tests/bench/stf_bench`
repeats them).

## Validation

The solar system (Sun, eight planets, Moon, Pluto) is started from JPL's positions and
velocities at J2000.0 and propagated; the table shows how far each body then is from where
JPL's DE441 ephemeris puts it, with general relativity and with Newtonian gravity alone, the
bodies as points; the last row adds the shapes of the Earth and the Sun.
The numbers here are what `tests/integration/test_jpl_validation.cpp` measures; the tests fail
if they grow past limits set somewhat above them.

| Difference from JPL | 30 days | | 1 year | | 10 years | |
|---|--:|--:|--:|--:|--:|--:|
| | relativity | Newton | relativity | Newton | relativity | Newton |
| Mercury | 5.6 m | 9.2 km | 0.17 km | 58 km | 3.8 km | 1823 km |
| Venus | 2.4 m | 1.7 km | 0.28 km | 99 km | 3.6 km | 901 km |
| Earth–Moon barycentre | 2.8 m | 0.64 km | 0.18 km | 61 km | 3.5 km | 609 km |
| Mars | 0.8 m | 0.21 km | 0.21 km | 40 km | 4.4 km | 341 km |
| Jupiter | 0.7 m | 4.1 m | 0.09 km | 0.63 km | 3.2 km | 71 km |
| Moon | 1.8 km | 1.2 km | 23 km | 71 km | 195 km | 466 km |
| Moon, with the shapes of the Earth and the Sun | 36 m | | 0.38 km | | 6.8 km | |

- Changing the integration step from 6 to 12 hours moves no body by more than a few
  millimetres after a year (the test allows 5 cm), so what the table shows is the model, not
  numerical error.
- **The shapes of the bodies** (the effect `figures`, on unless switched off): the Earth's
  bulge, with the finer unevenness of its field (the zonal harmonics J₂ to J₅ of DE440) and
  its axis turning as precession and nutation turn it, and the Sun's flattening. The Earth's
  bulge turns the Moon's orbit by about 10⁻⁷ radians a day; with it the Moon comes some fifty
  times closer to JPL's, and Mercury, relative to the Sun, five times closer after ten years.
  What is left for the Moon (5.6 km after ten years, relative to the Earth) is its own shape
  and the tides, which JPL models and this project does not yet
  ([docs/PHYSICS.md](docs/PHYSICS.md), section 3.2).
- The few kilometres that every body shares after ten years are consistent with the asteroids
  and Kuiper-belt objects, which JPL includes and this project does not.
- The fabric and the motion are the same physics: the acceleration of a free particle derived
  from the metric that is drawn (IAU 2000 resolutions) equals what the equations of motion
  (JPL) give, for general relativity and for other values of the PPN parameters. The metric
  itself is checked against the exact Schwarzschild solution, at rest and Lorentz-boosted.
- Clock rates from the metric reproduce the constants of timekeeping: clocks on the ground run
  slow by 6.97 × 10⁻¹⁰ (IAU L_G), GPS clocks gain 38.5 µs a day.
- **A spacecraft: Ulysses** (`tests/integration/test_ulysses.cpp`). Started where JPL's
  navigators had it at J2000.0 and moved by gravity alone, as a body without mass, it is
  125 km from its tracked path after 30 days and 21 000 km after a year, in which it travels
  3.6 au: 4 and 40 parts in a million of the way. The real craft was pushed towards the Sun
  by a steady 3.6 × 10⁻⁸ m/s², a ten-thousandth of the Sun's pull out there. That is not
  gravity (an integration written apart from this project finds the same 125 km), and not
  sunlight, which pushes the other way; the craft's own gas, from thrusters and leaks, is the
  likely cause and is not modelled ([docs/PHYSICS.md](docs/PHYSICS.md), section 10.1). The
  planets move exactly as they do without it, to the last digit.
- **Missions** (`tests/integration/test_missions.cpp`): Voyager 1 and 2, Pioneer 10, New
  Horizons, Cassini, Juno, Parker Solar Probe, Mangalyaan, Chandrayaan-1, -2 and -3 and
  Artemis I, each started where JPL had it after an engine firing and moved by gravity alone,
  pass Jupiter, Saturn, the Earth, Venus and the Moon as they did (the heights of the Earth's
  and Venus's passes within some tens of kilometres) and stay near the flown path: the
  Voyagers within a few million kilometres over 36 years ([docs/PHYSICS.md](docs/PHYSICS.md),
  section 10.2).
- Outside the solar system (`tests/integration/test_systems_validation.cpp`): the turning of
  the orbits of the Hulse–Taylor pulsar, the double pulsar and S2 comes out as measured (see
  [Stars, pulsars and black holes](docs/USER_GUIDE.md#stars-pulsars-and-black-holes)), and the pulsars keep
  their measured periods to 1 part in 10⁸.
- Other checks: relativity advances Mercury's perihelion by 42.98″ per century with the Sun
  alone, and by 42.96″ in the full solar system measured over ten years (expected 42.98 ± 0.05);
  the Earth's clock runs slow by the IAU constant L_C = 1.4808 × 10⁻⁸ (to 1 part in 10⁶ over
  ten years); energy is conserved to 2 parts in 10¹⁵ over 10 000 lunar orbits.

## Layout

```
cmake/          build switches, compiler settings, dependency pins, toolchains
data/horizons/  state vectors from JPL Horizons, compiled into the program
docs/           PHYSICS.md (equations, constants, sources, what is left out), ARCHITECTURE.md,
                BENCHMARKS.md (the kernel sets timed side by side), RENDERERS.md (the two
                rendering libraries compared), ENGINE.md (the engine without the display),
                AUTOMATION.md (driving it from a program: the commands, JSON-RPC and MCP),
                STYLE.md (how the code is written)
examples/       programs in C, C++ and Python that use an installed engine: a project of its own
include/stf/    stf.h, the engine's interface in C
src/<module>/   one static library and one named module (stf.<module>) per module directory;
                src/capi (the C interface), src/cli (stf) and src/app (the application) are
                not modules
tests/          tests per module, whole-system validation, the benchmark programs, the C++23
                portability canary
third_party/    glue for dependencies that have no build system of their own
tools/          scripts that generate or download data (not needed to build)
```

| Module | Contents |
|---|---|
| `stf.core` | constants with their sources, compensated summation, vector types and arrays |
| `stf.kernels` | the force and field computations, in switchable implementations (scalar, Eigen, Highway, xsimd) |
| `stf.dynamics` | force models, integrators, conserved quantities, clock rates, Kepler orbits |
| `stf.scenario` | JPL Horizons reader, body catalogue, built-in scenarios |
| `stf.spacetime` | the metric around the bodies, clock rates, tidal curvature, and the mappings that turn them into the drawn sheet and lattice |
| `stf.sim` | the simulation with its fixed physics step, time-warp pacing, trail history and live diagnostics |
| `stf.engine` | the six above under one name: what a program without our display imports |
| `stf.gfx` | what drawing needs that does not depend on a rendering library: double-precision camera, the description of a frame, meshes, the sheet and the lattice as the renderer is given them, and the interface a renderer implements |
| `stf.view` | turns the simulation into the description of a picture (bodies, trails, the sheet with its plane, scale and legend, or the lattice with its size, pull and legend) and its recorded past into series to plot (conservation, orbits); the running session (simulation, pacing, camera) |
| `stf.control` | everything that can be done to a session as commands with names, and the messages that carry them: JSON-RPC 2.0 and MCP |
| `stf.gfx_dawn` | the renderer on Dawn (WebGPU): Metal, Direct3D, Vulkan or OpenGL underneath, chosen at run time |
| `stf.gfx_bgfx` | the same renderer on bgfx |
| `stf.renderers` | the renderers of the build by name (`dawn`, `bgfx`): the one place that knows which exist |
| `stf.ui` | the Dear ImGui panels around the viewport, with ImPlot for the plots |
| `stf.icon` | the program's icon, drawn at every size it is wanted at (`docs/icon.svg` is its drawing) |

`src/app` is the executable: the command line, the window and the frame loop. The last five
modules and the application are built only in configurations with a renderer (and each
renderer only if `STF_RENDERERS` names it); everything above them is built and tested headless
as well. `src/capi` is the engine in C (`stf::c`, `libstf`) and `src/cli` the program `stf`,
the engine from the command line: both are built in every configuration and use nothing
below `stf.engine` in the table, but for `stf serve`, which holds a session for another
program to drive and so uses `stf.view` and `stf.control` (and nothing that draws).

Positions are kept in double precision and made relative to the camera before they are handed
to the GPU as single-precision numbers, and depth is stored reversed in floating point, so
that a moon a thousand kilometres away and a star an astronomical unit behind it are both
drawn where they are. The renderer is immediate-mode: every frame the scene is described
again from the simulation and nothing about it is kept on the GPU.


## C++23 rule

A C++23 feature may be used only if it is exercised in
`tests/portability/cxx23_subset.cpp`. That file is built on every platform, so it is the
definition of what the code base may rely on.


## Possible next steps

The shapes of the Earth and Moon and the tides (the largest gap in the validation above),
asteroids, light rays and gravitational lensing, and an embedding diagram of curved space
(Flamm's paraboloid), the picture physicists use for the curving of space.

## Documentation

| | |
|---|---|
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | Using the program, and how to read each picture |
| [docs/PHYSICS.md](docs/PHYSICS.md) | Every equation and constant with its source; what is not modelled, and how much that matters |
| [docs/REFERENCES.md](docs/REFERENCES.md) | The scientific papers and data the program is built on |
| [docs/ENGINE.md](docs/ENGINE.md) | Using the engine without the display: C++, C, Python, the command line |
| [docs/AUTOMATION.md](docs/AUTOMATION.md) | Driving a session from another program: JSON-RPC 2.0 and MCP |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the program is put together |
| [docs/RENDERERS.md](docs/RENDERERS.md) | The two rendering libraries compared |
| [docs/BENCHMARKS.md](docs/BENCHMARKS.md) | The implementations of the inner loops compared |
| [CONTRIBUTING.md](CONTRIBUTING.md), [docs/STYLE.md](docs/STYLE.md) | Taking part, and how the code is written |
| [CHANGELOG.md](CHANGELOG.md) | Changes from version to version |
| [CREDITS.md](CREDITS.md) | Who made it, and everything it is built on |

## Licence

Copyright © 2026 Jaydeep Saravaiya.

Spacetime Fabric is licensed under the [Mozilla Public License 2.0](LICENSE). In short, and
the licence itself is what counts: anyone may use, change and distribute it, in programs
that are open or closed, as long as the copyright notices and the licence stay with it. Whoever
distributes a changed version of a file of this project has to make that file's source
available under the same licence. Their own files, kept apart, may be under any licence.

Each source file starts with the notice the licence asks for:

```
Copyright (c) 2026 Jaydeep Saravaiya
SPDX-License-Identifier: MPL-2.0
```

The open-source libraries, typefaces and data it is built with keep their own licences, all
of which allow this use; [CREDITS.md](CREDITS.md) lists them. Every program carries them as
well: `spacetime_fabric --credits`, `stf credits`, and *Help → About Spacetime Fabric* print
the credits, the scientific references, the full licence text of every open-source component
in that build, and this licence. An installation puts the same files (`LICENSE`,
`CREDITS.md`, `REFERENCES.md` and `THIRD_PARTY_NOTICES.txt`) in `share/doc/SpacetimeFabric/`.
