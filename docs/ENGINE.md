# The engine without the display

Spacetime Fabric is two things: an engine that computes, and a program that shows what it
computes. This document is about using the first without the second: from a program of
your own, in C++, in C or in any language that can load a C library, or from the command
line. How the engine is built inside is in [ARCHITECTURE.md](ARCHITECTURE.md); what it
computes, and from which equations, in [PHYSICS.md](PHYSICS.md).

Built and tested on macOS, Windows and Linux (see the README's *Platforms*).

## 1. What the engine is

| In the engine | Not in the engine |
|---|---|
| Bodies moving under gravity: Newton's law, or general relativity at first post-Newtonian order | Cameras, pictures, colours, windows |
| The built-in scenarios, scenario files, bodies added and taken away | Panels, the guide, the remembered preferences |
| What is conserved, how slow each body's clock runs | Which shells or which part of a sheet a view needs |
| The field at any place: clock slowing, pull, tide | The GPU |
| The three forms of the fabric as numbers: the slowing a sheet is drawn from, the displacement of a lattice's nodes, the shells as triangles | |

The engine is the modules `stf.core`, `stf.kernels`, `stf.dynamics`, `stf.scenario`,
`stf.spacetime` and `stf.sim`. None of them includes a graphics header, and a build with
`STF_RENDERERS=none` (the presets `headless`, `headless-release` and `minimal`) fetches no
rendering library and needs neither a GPU nor a window system. The program
`spacetime_fabric` is one user of the engine: the visualiser that comes with it. Everything
it shows of the physics it gets through the same functions described here.

There are four ways in:

| Way in | For | What it needs |
|---|---|---|
| `stf::engine` (`import stf.engine;`) | C++ programs that want all of it, with its types | the Clang that built the library, Ninja, C++23 |
| `stf::c` (`stf/stf.h`, static) | C and C++ programs with any compiler | a C compiler, and a C++ linker |
| `stf::c_shared` (`libstf`) | any language that loads C libraries; C built by other means | nothing but the library |
| `stf` | scripts, spreadsheets, a first look | a shell |

## 2. Building and installing

```sh
cmake --preset headless-release          # the engine alone; `release` for the display as well
cmake --build --preset headless-release
cmake --install build/headless-release --prefix <prefix>
```

Install from a build without the sanitizers (not `dev` or `headless`): libraries built with
them only link into programs built with them too.

| Under `<prefix>` | |
|---|---|
| `include/stf/stf.h` | the C interface |
| `lib/libstf_c.a` | its library, static |
| `lib/libstf.dylib` (`.so`; on Windows `bin/stf.dll`, with `lib/stf.lib` to link it) | the same, shared: built unless `-DSTF_C_API_SHARED=OFF` |
| `lib/libstf_core.a` … `libstf_engine.a` | the engine's own libraries, for C++ |
| `lib/cmake/SpacetimeFabric/` | the CMake package, with the module interfaces under `modules/` |
| `include/stf/eigen3/` | Eigen as the engine was built with it: the engine's C++ interfaces are written with it |
| `lib/libhwy.a` | Highway, in a build with that kernel variant |
| `bin/stf` | the engine from the command line |
| `bin/spacetime_fabric` | the visualiser, in a build with a renderer |
| `share/doc/SpacetimeFabric/` | the licence (MPL-2.0), `CREDITS.md`, `REFERENCES.md` (the scientific sources), `THIRD_PARTY_NOTICES.txt` (the licence of every open-source component in the build), and those of the typefaces built into the visualiser |

The installed tree can be moved, and used on a machine that does not have this project's
sources. (One wart, which is CMake's: beside each installed module interface it records
where that file was when the library was built. Nothing reads that; the test of the package
makes those records point nowhere and builds against it all the same.)

## 3. From CMake

```cmake
find_package(SpacetimeFabric 0.1 REQUIRED)     # with -DCMAKE_PREFIX_PATH=<prefix>

add_executable(mine main.c)
target_link_libraries(mine PRIVATE stf::c)          # or stf::c_shared

add_executable(mine_too main.cpp)
target_link_libraries(mine_too PRIVATE stf::engine)
set_target_properties(mine_too PROPERTIES CXX_STANDARD 23 CXX_SCAN_FOR_MODULES ON)
```

`stf::c` and `stf::c_shared` work with any compiler. `stf::engine` gives the engine as C++
modules, and a program that imports a module compiles that module's interface again with
its own compiler. That has to be the compiler the libraries were built with (the package
says which, in `SpacetimeFabric_CXX_COMPILER_ID` and `_VERSION`, and prints a note when
another one is in use), with a generator that builds modules (Ninja). The floating-point
rule of the project (`-ffp-contract=off`, see ARCHITECTURE.md) is recorded with the modules
and applied to them in the program's build; the project's warnings are not.

[`examples/`](../examples) is such a project: `cpp/clocks.cpp` imports the modules,
`c/moon.c` uses the C interface (linked once with the static and once with the shared
library), `python/shells.py` loads the shared library with `ctypes`.

## 4. The C interface

One header, [`include/stf/stf.h`](../include/stf/stf.h), which is also its reference: every
function is described there. 71 functions, `STF_API_VERSION 1`.

```c
#include <stf/stf.h>
#include <stdio.h>

int main(void) {
    stf_simulation* simulation = stf_simulation_create("earth-moon");
    if (simulation == NULL) {
        fprintf(stderr, "%s\n", stf_last_error());
        return 1;
    }
    stf_step(simulation, 24, 1); /* a day forwards, in the scenario's steps of an hour */

    double position[6];          /* x, y, z of the Earth, then of the Moon [m] */
    stf_state(simulation, position, NULL, 2);
    double slowing;              /* how slow a clock at the Moon's place runs */
    stf_clock_slowing(simulation, position + 3, 1, &slowing);
    printf("after %.0f s the Moon is at %.0f %.0f %.0f m; clocks there run slow by %.3e\n",
           stf_time(simulation), position[3], position[4], position[5], slowing);

    stf_simulation_destroy(simulation);
    return 0;
}
```

```sh
cc day.c -I<prefix>/include -L<prefix>/lib -lstf -Wl,-rpath,<prefix>/lib -o day
```

| Group | Functions |
|---|---|
| The library | `stf_api_version`, `stf_version`, `stf_last_error`, `stf_free`, the constants, `stf_kernels*` (which implementation of the inner loops) |
| Built-in scenarios | `stf_scenario_count`, `_key`, `_name`, `_group`, `_description` |
| A simulation | `stf_simulation_create` (built in), `_create_from_text`, `_create_from_file`, `_destroy`, `_scenario_text` (the system as it is now, as a scenario file), `_save`, `_name` |
| Its bodies | `stf_body_count`, `_key`, `_name`, `_gm`, `_radius`, `_kind_of`, `_find` |
| Where things are | `stf_time`, `stf_julian_date`, `stf_state`, `stf_state_between_steps` |
| Moving on | `stf_step` (forwards or backwards), `stf_step_size`, `stf_set_step_size`, `stf_steps_taken`, `stf_impact`, `stf_reset` |
| The law | `stf_model`, `stf_set_model` (Newton or relativity), `stf_ppn`, `stf_set_ppn` |
| Effects beyond point masses | `stf_effects_count`, `_key`, `_name` (those this build has), `stf_effect`, `stf_effect_acting`, `stf_set_effect` |
| What it keeps | `stf_conserved_now` (energy, momentum, angular momentum, centre of mass), `stf_clocks` |
| Changing the system | `stf_set_body_state`, `stf_set_body_gm`, `stf_add_body`, `stf_remove_body` |
| The field | `stf_clock_slowing`, `stf_pull`, `stf_tide`, `stf_trend_at_body` |
| The fabric | `stf_lattice_displacement`, `stf_shells_find` and what reads its result, `stf_round_levels` |

Its rules, in short (the header has them in full):

- SI units. A mass is its GM. Arrays of vectors are x, y, z of the first, then of the next.
- A function that fails says so in what it returns and leaves the reason, in words, for
  `stf_last_error()`. Nothing is thrown across the interface and nothing is printed.
- One thread at a time for one simulation; different simulations may be used from different
  threads at once.
- A step is as long as `stf_step_size()` says, unless that is too long for the system (more
  than a 32nd of the time in which the quickest pair of bodies changes its motion): then the
  engine halves it of its own accord, as often as it takes, and `stf_time()` tells how far
  time went. A step set too long is shortened every time; otherwise it happens while two
  bodies pass close to each other.
- The shared library shows the functions of the header and nothing of the engine behind
  them (a test compares what it exports with the header).

## 5. Drawing the fabric yourself

The three forms the visualiser draws are three things the engine hands out as numbers.
What is drawn of them, and why, is in PHYSICS.md, sections 8 and 9.

| Form | What it shows | From C | From C++ |
|---|---|---|---|
| The sheet | how slow clocks run at each place of a plane, as depth | `stf_clock_slowing` at the points of your grid; `stf_trend_at_body` for what someone falling with a body does not notice | `stf::evaluate_potential`, `stf::SheetMapping` |
| The lattice | that space near a mass holds more than Euclid allows | `stf_lattice_displacement` for the nodes of your grid | `stf::lattice_displacement` |
| The shells | the surfaces in space on which clocks run equally slow | `stf_shells_find` (corners, normals, triangles), `stf_round_levels` | `stf::level_surfaces`, `stf::round_levels` |

How much to exaggerate, where to look from and what to leave out are the display's
decisions, and yours if you write one. `stf.view` and `stf.gfx`, where the visualiser makes
them, are built without a GPU as well, but they are its own and are not installed.

## 6. From the command line

```sh
stf list                                   # the built-in scenarios
stf scenario earth-moon > mine.stf         # one of them as a scenario file, to change
stf run --file mine.stf --for 30d --every 1d > moon.csv
stf run solar-system --for 1yr --every 30d --format json
stf run earth-moon --model newton --step 10min --for 2h
```

`run` prints where the bodies are: at the start, then at every `--every`, and at the end;
without that option, at the start and at the end. As CSV (a header, then one line for each body at each
instant: time, Julian date, body, position, velocity) or as JSON, one object a line. A state
is printed after the first step at or past each instant asked for; nothing is interpolated.
A summary (steps, time, how well the energy was kept) goes to the error output, so that it
does not get into the table. A step longer than the system allows is halved until it is short
enough, and the summary says so: for the Earth and the Moon anything from about 3.3 hours up
becomes 3 hours.

| Status | Meaning |
|---|---|
| 0 | done |
| 1 | could not be done: no such scenario, a file that cannot be read or is not a scenario |
| 2 | asked wrongly: an unknown command or option, a value that is none |
| 3 | the run stopped early: two bodies met, the step is too long for the system, or two bodies are at the same place. Where it got to is printed, and why is said on the error output |

`stf --help` has every option; `stf --version` says which implementations of the inner
loops the build has.

## 7. Tests

- `tests/capi/test_capi*.cpp`: every function of the C interface against the engine it
  wraps, bit for bit, and what each refuses.
- `tests/capi/test_c.c`: a program in C11, compiled as C with the warnings the project
  holds itself to, linked once with the static and once with the shared library.
- `capi.the_shared_library_shows_only_its_interface`: what the shared library exports is
  the functions of the header, all of them and nothing else.
- `capi.python_uses_the_shared_library`: `examples/python/shells.py` (builds without the
  sanitizers).
- `tests/cli/`: what `stf` prints, what it says on the error output and the status it ends
  with, for everything it can be asked and everything it refuses.
- `package.an_outside_project_builds_against_the_installed_engine`: installs the build,
  moves the result, builds `examples/` against it as a project of its own and runs what
  comes out (builds without the sanitizers).

These tests are themselves checked by breaking the C interface and `stf` on purpose, in 213
ways, one at a time (a value handed through wrongly, a check left out, a count off by one, a
message or a status changed), and seeing a test fail for each. Among what they cover: that a
change to the system keeps β and γ, that the field knows a new body's radius, that a time
given as `inf` is refused, and that a step so long that forty halvings do not make it short
enough is refused rather than taken ([PHYSICS.md](PHYSICS.md), section 4).

## 8. Driving a whole session

Driving a whole session from another program (scenarios, time, bodies, the view, and what the
picture says, as JSON-RPC 2.0 and MCP) is `stf serve`, and `spacetime_fabric --serve` for the
program with the window: [AUTOMATION.md](AUTOMATION.md).
