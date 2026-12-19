# Architecture

How the program is put together, and the rules that keep it that way. What it computes, and
from which equations, is in [PHYSICS.md](PHYSICS.md).

## 1. The idea in one paragraph

The physics is a library that knows nothing about pictures. It advances bodies in double
precision with a fixed step and can be asked for the metric anywhere. A second layer turns the
state of that simulation into a *description of a picture*: plain data, built again from
nothing every frame. A renderer draws the description and keeps nothing between frames. The
user interface reads and changes the simulation and the settings of the picture. Everything
below the renderer is built and tested without a GPU.

## 2. Modules

Each directory under `src/` is one static library and one C++ named module, `stf.<name>`.
An arrow means "is used by".

```
stf.core ──► stf.kernels ──► stf.dynamics ──► stf.scenario ──► stf.sim ──┐
   │              │                                                      │
   │              └────────► stf.spacetime ──────────────────────────────┤
   │                                                                     ▼
   └───────────────────────► stf.gfx ──────────────────────────────► stf.view
                              │  │                                       │
              ┌───────────────┘  └───────────────┐                       ▼
              ▼                                  ▼                    stf.ui
        stf.gfx_dawn ──► stf.renderers ◄── stf.gfx_bgfx                  │
                               │                                         ▼
                               └───────────────────────────────────────► app ◄── stf.icon
```

| Module | Responsibility | Depends on |
|---|---|---|
| `stf.core` | Constants with their sources, PPN parameters, compensated summation, time (Julian dates), vector types, structure-of-arrays containers, version, and the credits, references and licence texts compiled into every program | Eigen |
| `stf.kernels` | The inner loops: Newtonian and post-Newtonian accelerations of N bodies, and potential, gradient and tidal tensor at many points. A table of implementations, switchable at run time | core |
| `stf.dynamics` | `State`, force models (Newton, EIH), effects beyond point masses (`Effect`, `Perturbation`, `PerturbedGravity`: the shapes of the bodies, `FigureGravity`), integrators (Gauss–Legendre 4/6/8, RK4), conserved quantities, clock rates, Kepler orbits | core, kernels |
| `stf.scenario` | JPL Horizons reader, the body catalogue, the built-in scenarios of the solar system (the Horizons files are compiled in) and of stars, pulsars and black holes (`systems.cpp`: from published orbits), with the step and the pace that suit each. Changing a scenario (a body's speed, mass or place; bodies added and removed) and scenarios as text and as files (`read_scenario_file`, `write_scenario_file`, `scenario_files`) | core, dynamics |
| `stf.spacetime` | The metric and its potentials at a point, clock rate, curvature; the mappings that define the sheet and the lattice; the shells (surfaces of equal clock slowing) as triangles | core, kernels |
| `stf.sim` | `Simulation` (a scenario being advanced step by step), `Pacer` (simulated against real time), `History` (the recent past, for trails and plots) | core, dynamics, scenario |
| `stf.engine` | The six modules above under one name, re-exported: what a program that uses the engine without our display imports. Nothing of its own | core, kernels, dynamics, scenario, spacetime, sim |
| `src/capi` | The engine in plain C: `include/stf/stf.h` and the libraries `stf::c` (static) and `stf::c_shared` (`libstf`). Not a module: source files (the library, a simulation, the field and the shells) that turn each C function into calls of the engine, with `internal.hpp` for what they share: catching what is thrown and keeping the reason as text | engine |
| `src/cli` | `stf`: scenarios listed, printed and run from the command line, without a window; and `stf serve`, a session for another program to drive through a pipe | engine; for `serve`: view, control |
| `stf.gfx` | What drawing needs that does not depend on a rendering library: double-precision camera, `SceneFrame` and `SceneBuilder`, meshes, the sheet and the lattice as a renderer is given them, and the `Renderer` interface | core |
| `stf.view` | `SceneComposer`: simulation + settings → `SceneFrame` (bodies, trails, sheet or lattice, legends). Diagnostics as series to plot. `Preferences`: what the program remembers between runs, as a value, as text and as a file. `Session`: simulation, pacing, camera and settings together. The cut through the sheet (`cut_sheet`) and the guide to it (`Guide`). "What if" (`BodyChange`, `forecast`, `apply`): a change to one body, what two bodies alone would do with it, and a session carrying on with the changed system (`Session::change`, `revert`). Scenarios of one's own: typical bodies to put in (`body_templates`, `with_body`), taking one out (`without_body`), and the running system kept in and listed from the user's directory (`keep`, `kept_scenarios`) | core, dynamics, gfx, scenario, sim, spacetime |
| `stf.control` | A session driven by a program: one table of commands (name, JSON Schema of what it takes, what it does to a `view::Session`), `run()` for a caller in the same process, and `Server`, which answers JSON-RPC 2.0 and MCP messages. `Exchange` hands messages from other threads to the one that owns the session. JSON is text at its interface: the library behind it is its own business | core, dynamics, scenario, sim, spacetime, gfx, view; nlohmann/json |
| `stf.gfx_dawn` | The `Renderer` on Dawn (WebGPU): adapter choice, pipelines, WGSL shaders (compiled in as text), Dear ImGui drawing | gfx; Dawn, GLFW, Dear ImGui |
| `stf.gfx_bgfx` | The `Renderer` on bgfx: the same, with shaders compiled when the program is built | gfx; bgfx, GLFW, Dear ImGui |
| `stf.renderers` | The renderers of the build by name: `renderer_names`, `list_adapters`, `create_renderer`. The only module that knows which rendering libraries exist | gfx, and the renderer modules that are built |
| `stf.ui` | The workspace: viewport and panels | gfx, view (and the modules below them); Dear ImGui, ImPlot |
| `stf.icon` | The program's icon, drawn at any size (`draw`), as SVG (`svg`, which is `docs/icon.svg`), PNG and a Windows `.ico`. `stf_write_icons` writes its files when the program is built: Windows builds the `.ico` into the program, Linux installs the PNGs and the SVG | stb_image_write |
| `src/app` | `spacetime_fabric`, with its own module `stf.app` (not installed): the command line (`options.cpp`), the scenario, preferences and session it starts with (`startup.cpp`), the window and frame loop (`run.cpp`), screenshots, the icon where the system takes it from the running program (`icon.cpp`: the Dock on macOS, the window on Linux with X11) | all of the above |

**The engine and its display are apart.** `stf.engine` and what is below it compute; they
know nothing of cameras, pictures or windows, are installed as a library with a CMake
package (`cmake/Install.cmake`), and are what `src/capi` and `src/cli` are built on.
`stf.gfx`, `stf.view` and everything after them are the visualiser that comes with the
engine: one user of it, through the interfaces any other program has. Nothing in the
engine imports them. [ENGINE.md](ENGINE.md) is about using the engine alone.

**A person is not needed either.** The panels change a `view::Session`, and so do the
commands of `stf.control`, through the same functions: what the What if panel does to a
body, `body_change` does, and what the picture's legend says, `picture_describe` says. The
commands are one table, and `run()`, JSON-RPC and MCP are three ways into it and nothing
more, so none can do what another cannot; what a command takes is held against the schema
that the lists show, so there is no second set of limits. The module needs no renderer and
no window, and is built headless as well. What takes a window (a picture as a file, the
panels, how the program runs) the program around the session does for the commands,
through functions it hands over (`control::Host`): the application hands over its own, and
answers what another program asks between two frames, on the thread that draws
(`control::Exchange`). [AUTOMATION.md](AUTOMATION.md) is about using it.

The renderer modules, `stf.renderers`, `stf.ui`, `stf.icon` and the application exist only
in builds with a renderer (`STF_RENDERERS` not `none`), and each renderer module only if that
switch names it. No module above them in the table includes a graphics header, and nothing but
`stf.renderers` imports a renderer module: the interface, the application and the tests ask
for a renderer by name.

## 3. One frame

```
glfwPollEvents()
renderer.begin_frame(w, h)                 window surface; false: skip (minimised)
session.update(seconds since last frame)   Pacer: whole physics steps up to the displayed time
renderer.begin_ui(); ImGui::NewFrame()
workspace.draw(session, renderer, stats)
    Viewport panel:
        frame = session.compose(w, h)      SceneComposer: state → SceneFrame (plain data)
        renderer.render_scene(frame)       draws it into an offscreen picture
        renderer.show_scene(rect)          places that picture in the panel
        labels, legend, mouse              drawn by ImGui over it
    other panels                           read and change session.simulation(), .settings()
ImGui::Render(); renderer.end_frame()      interface to the window; present
wait out the rest of 4 ms                  only if the frame was to keep step with the display
                                           and came back sooner (a hidden window, with bgfx)
```

### Time

- The physics advances in steps of the size that is set. The step is never shortened or
  lengthened to suit the display; accuracy does not depend on the frame rate. It is
  shortened for the physics alone: halved, as often as it takes, while two bodies are much
  closer than a step of that size can follow (`Simulation::next_step_size`), and cut short
  where two bodies would end up inside each other, which is where a simulation stops
  (`Simulation::impact`).
- `Pacer` moves the displayed time forward by real time × time warp and has the simulation
  take as many whole steps as that needs. What is drawn between two steps is a cubic
  interpolation, for display only.
- If the computer cannot keep up, work does not pile up and the step is not lengthened: the
  pacer takes what steps it is allowed per frame (a count and a share of the frame's time),
  lets the displayed time fall back, and reports that it is behind. The simulation runs slower
  than asked and the interface says so.
- A run is a pure function of the scenario, the options and the sequence of steps: bit for
  bit the same every time. Automated runs (`--frames`) pretend each frame took 1/60 s for the
  same reason.

## 4. Numbers

Rules that the physics depends on:

- **Double precision, SI units, GM instead of mass** everywhere in the physics.
- **No fast-math and no fused multiply-add** (`-ffp-contract=off`): every build computes the
  same numbers, and kernel implementations can be compared bit for bit.
- **Small things are stored as themselves, not as 1 + small:** the relativistic correction to
  an acceleration is computed apart from the Newtonian term; the metric is stored as its
  difference from flat spacetime; clock slowing is 1 − dτ/dt.
- **Compensated summation** for the state and for long sums.
- **Structure of arrays:** positions and velocities are kept as separate x, y, z arrays
  (`Vec3Array`), which is what vectorised kernels want.
- **Shaders compute as written, too.** The single-precision arithmetic of the sheet and the
  lattice on the GPU is arranged like that of the physics (differences taken before sums, small
  things kept apart from large). A graphics API that rearranges it for speed undoes that:
  Metal's default did, and drew lines of the sheet three pixels from their place far from its
  centre. Renderers therefore ask for IEEE arithmetic where the API has a choice
  (`RendererOptions::shader_math`: `exact` unless `--shader-math` or the Preferences panel
  asks for less). Between that and the GPU's own there is `exact_geometry`: as written in
  the shaders that place things, the vertex shaders, and as the GPU likes in those that
  colour them, which is where the time goes. [RENDERERS.md](RENDERERS.md) has what each costs.

### Kernels

`stf.kernels` holds a table (`KernelSet`) of function pointers, one entry per implementation:

| Set | Written with | Processor instructions | Built |
|---|---|---|---|
| `scalar` | plain loops; the reference | what the compiler makes of the loops | always |
| `eigen` | Eigen array expressions | fixed when the program is built | always |
| `highway` | Google Highway | chosen when the program runs, from what the processor has | with `STF_ENABLE_HIGHWAY` |
| `xsimd` | xsimd | fixed when the program is built | with `STF_ENABLE_XSIMD` |

`STF_SIMD` chooses the default; `--simd`, the Preferences panel and `kernels::set_active`
switch at run time. `--list-simd` and the Performance panel say which instructions each set
uses on the machine (`KernelSet::instructions`).

The Highway and xsimd sets are one piece of code, `simd_kernels.inc`, written with a dozen
small functions (`v_add`, `v_sqrt`, `v_select`, …) that `highway_kernels.cpp` and
`xsimd_kernels.cpp` each define with their library before including it. Those two are
ordinary source files, not units of the module: Highway compiles its file once for every
instruction set by including it again, which a module unit cannot do. `simd_abi.hpp` is what
they share with the module (plain pointers and numbers), and `simd_glue.cpp` the unit of the
module that adapts the one to the other. A build without the two switches contains none of
this.

The rule for an implementation: kernels that are independent per point (the field kernels)
must match the scalar reference **bit for bit**; where a sum over bodies is reordered, the
difference must stay within a few units in the last place. No implementation uses fused
multiply-add, by its own calls or by the compiler's contraction. `tests/kernels/` holds every
compiled set to that, and to one thing more: with one or two massive bodies among massless
ones no sum has more than two terms that are not zero, so there is nothing to reorder and
every set must give the reference's numbers exactly. That pins the arithmetic of each pair.

`tests/bench/stf_bench` times the sets side by side on the same work;
[BENCHMARKS.md](BENCHMARKS.md) records what it measured and what follows from it.

## 5. Drawing

### The description of a picture

`SceneFrame` (in `stf.gfx`) is everything a renderer needs for one frame: camera matrices,
sphere instances, line strips, and the sheet, the shells or the lattice. It is plain data with no handles
to anything on a GPU. `SceneBuilder` fills it from positions in world coordinates.

- **Precision.** Positions are metres in double precision, up to 10¹³. `SceneBuilder` makes
  each relative to the camera's eye *in doubles* and only then converts to single precision,
  so what is near the camera, and therefore large on screen, keeps full precision. Depth is
  stored reversed in 32-bit floating point (nearer is larger), which keeps resolution from
  kilometres to light-hours in one picture.
- **Two projections.** `OrbitCamera` draws in perspective or, with `orthographic`, in
  parallel: every line of sight has the camera's direction, and what is as far away as the
  focus has the same size in both. Orthographic depth is linear between a near and a far
  plane a hundred camera's distances before and behind the focus, still reversed. Shaders
  need to know which rule depth follows in three places (how far to draw a line on the sheet
  in front of it, which way the viewer is from a ball's surface, which lattice lines are on
  the far side); they are told by one number, `SceneFrame::depth_rule`: the near distance in
  perspective, minus the depth of one camera's distance otherwise. `gfx::sight_line` is the
  inverse of `project_to_screen` for both.
- **Immediate mode.** Nothing of the scene is retained between frames. That is what makes
  replacing the renderer in the middle of a run (another GPU API, chosen in the Preferences
  panel) a matter of creating a new one.

### The sheet and the lattice

Both are *defined* in `stf.spacetime`, in double precision, and *evaluated per vertex and per
pixel on the GPU* in single precision. Three things keep those two the same:

1. `stf.gfx` turns the description (`SheetDescription`, `LatticeDescription`) into what the
   GPU receives (`SheetFrame`, `LatticeFrame`): lengths in units of the picture's size, places
   relative to its centre, and sums arranged so that single precision suffices (a far body's
   pull on the lattice is given as the *difference* from its pull on the lattice's centre).
   The sheet is a mesh of patches, each starting from the level at its own centre
   (`SheetPatch::baseline`). A body far from a patch adds its difference from that centre,
   which is small; the body a patch is centred in adds its part whole
   (`sheet_takes_whole`), because at the centre of a neutron star or a black hole that part
   is ten million times the range the sheet shows. Lengths on the sheet are in metres, and
   the shaders square them: nothing is cubed (the cube of the radius of a black hole of
   billions of solar masses is beyond single precision), and the camera goes no farther
   than 10¹⁷ m (`OrbitCamera::max_distance`), which leaves the squares a thousandfold to
   spare.
2. `tests/gfx/` repeats the shader's arithmetic on the CPU in single precision and compares it
   with the double-precision definition.
3. `tests/renderers/` renders on the GPU, reads the picture back and compares pixels with the
   CPU, with every renderer of the build in turn; and it compares the renderers' pictures of
   the same frame with each other.

Level of detail is confined to sampling: how fine the sheet's mesh is, how many straight
pieces a lattice line is drawn in, which lattice lines are shown at a zoom level. The field is
evaluated exactly at every point that is drawn.

The lattice has no vertex buffers: each instance is one straight piece of one line, and the
vertex shader works out which, and where its ends are drawn, from the instance number.

### The shells

The shells are the exception to "evaluated on the GPU": a surface on which a sum over bodies
has one value cannot be placed by a vertex shader, so the engine finds them, in double
precision, and the GPU only draws triangles.

1. `stf.spacetime:shells` (`level_surfaces`) takes a field, a grid and the levels and returns
   corners, their normals and triangles: one corner in every cell of the grid that a surface
   passes through, moved onto the surface by Newton's method until it is there to rounding
   error. A corner stays in the direction of its own cell as seen from the grid's centre.
   Where the steps would take it elsewhere (around a body at the grid's centre a shell can
   be far smaller than the cells there, and the steps lead through the body to its far
   side), or do not settle, it is looked for along a stretch through the middle of the
   cell instead, from the cell's nodes inside the surface to those outside. The grid is of
   spherical shells whose spacing grows with the distance from its
   centre, so one grid serves from a body's surface to the edge of the view. It knows
   nothing of cameras or pictures, and a program that draws for itself can call it directly.
2. `stf.view:shells` (`plan_shells`) decides what the picture needs: the ball around the
   camera's focus, the round levels (`round_levels`), and a finer grid around each body that
   is not at the centre, where the main grid's cells are too large for that body's shells
   (at most fifteen, the largest). The grids are searched side by side, each but the first
   on a thread of its own (`std::async`): they share nothing but the field they read, and
   what is found is, bit for bit, what searching them one after the other finds, which a
   test holds it to. These are the only threads the program starts itself. A `ShellPlan`
   owns all of it. `SceneComposer` keeps the
   plan from one picture to the next for as long as nothing it was made from has changed
   (`ShellInputs`), which is all the time while the simulation is paused, and counts how
   often it has been worked out (`shells_worked_out`), so that a test can hold it to that.
3. `stf.gfx:shells` (`fill_shell_frame`) makes what a renderer receives: corners relative to
   the eye in single precision, with the colour of their level and the number of their
   grid's ball. Triangles wholly outside their own ball are left out (decided by the nearest
   point of the triangle to the centre, not by its corners). Where two grids found the same
   shell, the fragment shader gives each its share by how deep the pixel is inside the finer
   grid's ball, so the shell is drawn once and without a seam.
4. Each renderer draws them last, after everything else: adding their light (the picture's
   own alpha is left alone), tested against depth but not written to it, both faces. The
   fragment shader makes a shell brighter where the line of sight grazes it, draws the line
   where it crosses the plane of the sheet, fades it towards the edge of its ball, and
   discards what is above the plane when the shells are cut open.

Tests: `tests/spacetime/test_shells.cpp` (the surfaces: on their level to rounding error,
closed, facing outwards, without holes; also where a shell is far smaller than the cells
around a body, and where two shells pass through one cell), `tests/gfx/test_shells.cpp`,
`tests/view/test_shells.cpp` (every scenario from every body), `tests/renderers/test_shells.cpp`
(pixels of each renderer), `tests/renderers/test_renderers_agree.cpp` (the renderers against
each other), and `tests/view/test_guide.cpp` (the guide's second step, which shows them, has
some to show in every scenario).

### The renderer

`gfx::Renderer` is the interface a rendering library implements (section 3 shows all of it
that the application calls). There are two implementations, `stf.gfx_dawn` and
`stf.gfx_bgfx`; `STF_RENDERERS` says which are built, and `stf.renderers` hands them out by
name. Both do the following:

- The library chooses Metal, Direct3D 12/11, Vulkan or OpenGL at run time; only the APIs named
  in `STF_GPU_APIS` are compiled in. `--list-gpu` lists what a build can use.
- The scene is drawn into its own multisampled (4×) picture, resolved, and shown inside the
  Viewport panel; the interface is drawn to the window around and over it. The picture can be
  read back (`read_scene`, `read_window`), which is how screenshots and the GPU tests work.
- Order within the scene: the spheres; the lines (lattice, trails); the sheet, which may be
  see-through and of which only the nearest surface is drawn (its depth first, then its
  colour); the flat grid of the sheet's plane, if it is asked for, as lines on one square,
  hidden by what is nearer; the lines once more, so that those on or in front of the
  sheet are not dimmed by it; and the shells, which add their light to all of that.
- `error_count()` counts what the GPU reports. Anything but zero is a bug; the tests and the
  automated runs of the application fail on it.

Where they differ:

| | `stf.gfx_dawn` | `stf.gfx_bgfx` |
|---|---|---|
| Shaders | WGSL in `src/gfx_dawn/shaders/`, compiled into the program as text (`cmake/EmbedText.cmake`) and translated by Dawn when the renderer starts | bgfx's GLSL dialect in `src/gfx_bgfx/shaders/`, compiled by bgfx's `shaderc` when the program is built, once for each shading language the build's APIs need (`cmake/BgfxShaders.cmake`) |
| Data for shaders | uniform blocks mirrored by C++ structs whose sizes are checked with `static_assert` | arrays of four-component vectors, the only kind bgfx has |
| Lines | each piece is an instance that reads its two ends from one buffer of points, bound twice a point apart | the pieces are laid out on the CPU, one instance each (bgfx gives a draw call one stream of instances) |
| Renderers at a time | any number | one in a process: bgfx's state is global |
| Adapters | all the system has, by name and kind | one per API, known by vendor and device numbers |

Replacing a renderer by one of the other library works like replacing it by one of another
API: the old one is destroyed, the new one created on the same window, and the next frame is
drawn by it. [RENDERERS.md](RENDERERS.md) compares the two in build time, size, speed and reach.

## 6. Interface

`ui::Workspace` draws a dock space with the Viewport and twelve panels (Simulation, Physics,
View, Fabric, Diagnostics, Bodies, Performance, Cross-section, Guide, What if, Preferences,
Graph).
Panels hold no state of the simulation: each frame they read `view::Session` and write
changes to it. The layout is Dear ImGui's and is kept in the per-user settings directory;
automated runs neither read nor write it.

**Preferences.** What can be chosen while the program runs among the things it is built with
(rendering library, GPU API, the shaders' arithmetic, pacing by the display, kernel set,
typeface) is one value, `view::Preferences`. The Preferences panel shows the one in use and
asks for another (`Workspace::take_preferences`); it changes nothing itself. The application
answers: a kernel set or a typeface changes from one frame to the next, anything about
drawing replaces the renderer; then it writes what is in use to `preferences.ini` beside the
layout, as the lines that differ from the build's own choices (`view::preferences_text`), so
that what was never chosen follows the program when its defaults change. At the start the
order is: the build's choices, changed by the file, changed by the command line. A file
that asks for what this build or this machine has not is no reason not to start: what cannot
be used is said and left as the program chooses. The rule for a new alternative: if it can
change in a running program it goes into `Preferences`; a CMake switch is for what cannot.

Whatever is exaggerated in the picture is labelled in the picture: the viewport carries a
caption with the factor, and the Fabric panel a legend in numbers.

The typefaces of the build (`STF_FONTS`) are compiled into the program as arrays of bytes
(`cmake/EmbedBinary.cmake`) and all loaded when the style is applied; Dear ImGui rasterises
only the characters and sizes that are used. They share one base size, each scaled to look
as large as the others, so `ui::set_font` only changes which one is the default, between
frames, and the layout stays as it is.

Sizes are labelled too, in a corner of the picture and not on the sheet.
`view::fit_scale_bar` picks the round length for the bar, `view::describe_grid` words the
sizes of the small and the large squares of the sheet's grid, which are written under the
bar, and `view::describe_length` words lengths from metres to light-years. What the mouse does to the view is in `stf.view` as well, so that it can be
tested without a window: `look_from` turns the camera to the plan, the elevation, the
isometric and the oblique view; `pan_shift` converts a drag in pixels into a shift of the
focus along the sheet's plane (`ViewSettings::focus_offset`, counted from the body the camera
follows, so the camera goes on following it). The sheet's grid is anchored at that body
(`SheetDescription::grid_anchor`), not at the centre of the sheet, which moves with the view.

The camera's angles are counted from a ground (`gfx::OrbitCamera::ground`), a rotation whose
columns are the two axes of a plane and its normal. `view::view_ground` gives the ecliptic's,
or the axes of the sheet's plane where a sheet is drawn (`view::sheet_axes`), and the session
sets it with every update and every picture. So "from above" is straight down on the sheet
however the sheet lies, and a sheet laid across the line between two bodies is level in the
picture with the second body above it.

The two panels that explain the sheet are thin: what they show is worked out in `stf.view`.
`view::cut_sheet` samples the sheet along a line through two bodies (evenly, and closely
around each mass, whose well may be a ten-thousandth of the cut wide), `sheet_share` and
`read_section` take the sheet apart into what each body adds, and `level_ticks` finds round
values of the clock slowing to mark the depth with. The composer makes the cut and draws its
line when `SectionSettings::shown` is set, which the Cross-section panel does for as long as
it is in sight. `view::Guide` holds the six steps: for each a text with places for the
scene's numbers (`guide_facts`, `fill`) and a scene, which is nothing but settings and a
camera; it saves the user's view at the start and restores it at the end.

## 7. Build

- **Toolchain:** upstream LLVM/Clang 23, CMake ≥ 3.30, Ninja, on every platform
  (`cmake/toolchains/`). Apple's clang cannot build C++ modules.
- **Language:** C++23, compiler extensions off. A C++23 feature may be used only if
  `tests/portability/cxx23_subset.cpp` exercises it; that file is the definition of what the
  code may rely on.
- **Modules:** the project's own code is named modules. Third-party libraries stay headers,
  included in the *global module fragment* of the units that use them. `import std` is not
  used. Tests are ordinary source files that import the modules.
- **Warnings are errors** (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion
  -Wdouble-promotion` and more) on the project's own targets only.
- **Dependencies** (`cmake/Dependencies.cmake`, `RendererDependencies.cmake`) are compiled
  from source as static libraries, pinned to a release tag *and* the commit it pointed to, and
  downloaded once into `.deps/` for all build trees. Only what the chosen switches need is
  fetched; for Dawn, only the sub-dependencies of the enabled GPU APIs.

  | Library | Version | Used for | When |
  |---|---|---|---|
  | Eigen | 5.0.1 | vectors, small matrices | always |
  | Highway | 1.4.0 | a kernel set | `STF_ENABLE_HIGHWAY` |
  | xsimd | 14.3.0 | a kernel set | `STF_ENABLE_XSIMD` |
  | nlohmann/json | 3.12.0 | the messages of `stf.control` (header-only) | `STF_AUTOMATION` |
  | Catch2 | 3.16.1 | tests | tests |
  | GLFW | 3.5.1 | window, input | a renderer |
  | Dear ImGui (docking), ImPlot | 1.93.1, 1.1 | interface, plots | a renderer |
  | Dawn | v20261211.183201 | WebGPU on Metal/D3D/Vulkan/GL | `dawn` in `STF_RENDERERS` |
  | bgfx, with bx, bimg and bgfx.cmake | v1.175.9682-625 | rendering on Metal/D3D/Vulkan/GL, and its shader compiler | `bgfx` in `STF_RENDERERS` |
  | stb_image_write | a pinned commit (stb has no releases) | PNG screenshots | a renderer |
  | IBM Plex Sans; B612 | 2.0.0; 1.008 | typefaces of the interface (two files each, by SHA-256) | `plex`, `b612` in `STF_FONTS` |

- **Switches** (`cmake/Options.cmake`; the README lists them): which renderers, which GPU
  APIs, which kernel sets, the language standard, sanitizers, optimisation of Debug builds. An unimplemented choice fails at
  configure time and says so.
- **Presets:** `headless` and `headless-release` (physics and tests only), `dev` (Debug with
  AddressSanitizer and UBSan on the project's code), `release`. These four build every kernel
  set, and the last two both renderers, so that the tests and the benchmarks cover them all;
  `minimal` is the leanest configuration (no renderer, no SIMD library, no automation), kept
  buildable and tested; `lean` is the whole application with one of each alternative (bgfx
  through the system's own GPU API, one typeface, no SIMD library), and the Preferences panel
  states a setting the build leaves no choice in rather than offering it.
- **Debug builds are lightly optimised in the presets** (`STF_OPTIMIZE_DEBUG`: `-O1` on the
  project's own code). Unoptimised, the physics under the sanitizers is forty to several
  hundred times slower than in release (BENCHMARKS.md has the numbers), which would make the
  tests slow and the application in a `dev` build sluggish at any time warp. The option is
  off unless a preset or the command line turns it on.
- `stf_add_library` and `stf_add_test` (`cmake/StfTargets.cmake`) define every library and
  test the same way.
- **Installing** (`cmake/Install.cmake`, `cmake --install <build> --prefix <prefix>`) puts
  the engine's libraries with their module interfaces, the C interface, Eigen's headers as
  the engine was built with them, the package `SpacetimeFabric` for `find_package`, `stf`
  and (in a build with a renderer) the application under the prefix. What a program outside
  this build is given with an installed module: the language standard and the
  floating-point rule, not the project's warnings (those are for building it here, and are
  wrapped in `$<BUILD_INTERFACE:…>` for that reason, as are the include directories that
  only the libraries' own sources need). Only the engine's libraries are compiled as
  position-independent code, which the shared library needs; the renderers and their
  dependencies are left as they are.

## 8. Tests

One test executable per module under `tests/<module>/`, plus `tests/integration/` (the whole
simulation against JPL), `tests/app/` (the executable run with options), `tests/bench/` (the
benchmark programs, run briefly as tests) and `tests/portability/`.

The engine as others get it has three more: `tests/capi/` (every function of the C interface
against the engine it wraps, bit for bit; a program in C linked with the static and with the
shared library; what the shared library exports compared with the header), `tests/cli/`
(what `stf` prints, says and ends with, checked by `expect.cmake`) and `tests/package/`
(the build installed, the result moved, and `examples/` built against it as a project of
its own: in builds without the sanitizers).

The tests of the renderers (`tests/renderers/`) and of the interface (`tests/ui/`) are written
against the `Renderer` interface and built once for each renderer of the build, which they
get by name; CTest lists them with the renderer in front (`dawn: …`, `bgfx: …`). The
application's GPU tests likewise run once with each (`app.dawn.…`, `app.bgfx.…`).

- Catch2 tags become CTest labels. `[long]` (minutes without optimisation) is skipped by the
  Debug presets; `[gpu]` needs a GPU and a window system and runs with
  `ctest --preset dev-gpu` (or `ctest --test-dir build/release -L '^gpu$'`).
- **What a test compares with** is something independent of the code under test: a closed
  form, an exact solution, another derivation, JPL's numbers, or the same quantity computed
  in double precision on the CPU.
- **Mutation checks.** When tests for something new are written, the code is broken on
  purpose in the ways that matter (a wrong coefficient, a term left out, a limit removed) to
  see that a test fails each time. A test that cannot fail is rewritten.
- GPU tests render offscreen, read the picture back and compare pixels; interface tests draw
  every panel for every scenario in unusual states and check layout and the absence of GPU
  errors, and work the interface as a user's clicks would (pressing buttons, closing tabs,
  moving the mouse) through Dear ImGui's own entry points for that.
- A command line that must be refused is tested as a run of one frame, so that a build which
  wrongly accepts it ends at once and fails, instead of waiting in a window.
- **What a program must print is one pattern.** To CTest a `PASS_REGULAR_EXPRESSION` is a
  list, and a test passes if its output matches any entry; a semicolon inside a pattern
  therefore splits it into fragments that are far easier to match, and a test could pass
  that should not. Patterns write `[;]` for a semicolon, and the
  configuration stops if any test expects more than one pattern
  (`cmake/TestPatterns.cmake`).

## 9. Extending

| To add | Do |
|---|---|
| A body or an epoch | Add it to `tools/fetch_horizons.sh` and run it; add the body to the catalogue in `src/scenario/catalogue.cpp` with its GM (and the source) and radius. |
| A spacecraft | The same, in the list of spacecraft in `catalogue.cpp` (GM 0), with the name of its file in `src/scenario/CMakeLists.txt`. Compare it with its flown path as `tests/integration/test_ulysses.cpp` does before trusting a limit: what moves a spacecraft besides gravity is not modelled (PHYSICS.md, section 10.1). |
| A mission (a spacecraft on a day of its flight) | Add the day to `MISSIONS` in `tools/fetch_horizons.sh` and a `fetch` of the craft at that day and at a later one to check it at, run it, then a `BuiltInScenario` with that epoch in `scenarios.cpp` (start it after an engine firing: none is made) and a case in `tests/integration/test_missions.cpp` (PHYSICS.md, section 10.2). |
| A scenario | An entry in `src/scenario/scenarios.cpp`: key, name, description, bodies, origin. |
| A force | A `ForceModel` in `stf.dynamics`; its inner loop as a kernel if it is hot. Its equations and source go into PHYSICS.md, with a test against something independent. |
| An effect beyond point masses (tides, the Moon's shape, sunlight on a spacecraft) | A `Perturbation` in `stf.dynamics`, which adds its accelerations to those of the law and depends on the state and the time alone; an `Effect` with its entry in `effects.cpp` and in `make_perturbation`; its name among those `STF_EFFECTS` takes (`cmake/Options.cmake`), which compiles its source only when chosen (`src/dynamics/CMakeLists.txt`) and defines `STF_HAVE_EFFECT_<NAME>`; what the bodies need for it in `BodyInfo`, in the scenario files and in the catalogue; its key in the schema of `simulation_set`. The switches of the Simulation panel, the C interface and `stf run --effects` take it from the list. |
| A kernel implementation | A new `KernelSet` in `src/kernels/`, registered in `registry.cpp` behind its `STF_ENABLE_*` switch. The existing tests then compare it with the scalar reference, and the benchmark gives it a column. Another SIMD library needs only a file like `xsimd_kernels.cpp`: the small functions, then `simd_kernels.inc`. |
| A renderer | A module implementing `gfx::Renderer` from a `SceneFrame`, behind `STF_RENDERERS`, and its name in `stf.renderers`. The GPU tests, the interface tests, the application's tests and `stf_render_bench` then run with it, and its pictures are compared with the others'. |
| A panel | A `draw_*_panel` in `stf.ui`, its name in `Workspace::panel_names()`; the interface tests then draw it in every state. |
| Something to draw | Its definition in `stf.spacetime` (double precision), its description for a renderer in `stf.gfx`, its composition in `stf.view`, its shader in the renderer; and the three kinds of test of section 5. |

## 10. Not verified

- Only macOS on Apple silicon with Metal has been built and run. The Linux and Windows
  toolchain files and the CI workflow (`.github/workflows/ci.yml`) exist but have not been
  exercised; Direct3D, Vulkan, OpenGL and software rendering are therefore untested.
- Switching the GPU API at run time has only been exercised as replacing a Metal renderer by
  another Metal renderer (of the same or of the other rendering library).
- Of the bgfx renderer, likewise, only Metal: its shaders have never been compiled for
  Direct3D (which bgfx's compiler can only do on Windows), Vulkan or OpenGL, and the depth
  range and picture orientation of OpenGL are handled in code that has never run. Asking for
  exact shader arithmetic does nothing there yet. [RENDERERS.md](RENDERERS.md) lists it all.
- High-DPI displays other than the development machine's.
- The kernel sets have only run on an Apple M4, where every set uses NEON (two doubles at a
  time). Highway's choice among SSE4, AVX2 and AVX-512 on x86, its SVE code on Arm, and xsimd
  and Eigen built for AVX have never been executed: the tests that hold them to the
  reference are written for any vector length but have not run there.
