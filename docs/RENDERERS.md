# Renderers: Dawn and bgfx behind one interface

The program draws through a narrow interface of its own (`gfx::Renderer`; see
[ARCHITECTURE.md](ARCHITECTURE.md), "The renderer"), and a build can contain two
implementations of it: one on **Dawn**, Google's implementation of WebGPU, and one on
**bgfx**. Both are given the same description of a frame and draw the same picture, which the
tests hold them to. This page records what each costs and what each can do, so that it can be
decided which is worth having.

Measured on 2026-12-15 on one machine and through one graphics API, Metal. What could not be
measured is listed at the end, and it is most of what could tell the two apart: every other
API and operating system.

## Summary

- **The pictures are the same.** Over the six pictures of the application that are timed
  below, the two renderers differ by at most 0.002 of the 255 levels of a colour on
  average, and no pixel differs by much. The tests compare them, and the timing program
  fails if they differ by more than 0.01.
- **Comparing them catches what neither shows alone.** Metal compiles shaders with "fast"
  arithmetic unless told otherwise, which rearranges sums that the shaders arrange with care:
  with it, bgfx draws grid lines far from the centre of the sheet up to three pixels from their
  place, and Dawn, which asks Metal for a milder setting, keeps the lines in place but not
  quite the colours. Both renderers therefore ask for arithmetic as written (see [Exact shader arithmetic](#exact-shader-arithmetic)); it makes
  the sheet two to three times as expensive to draw, and can be turned off.
- **Speed is the same** to within a fifth either way: bgfx is faster where the GPU has much
  to compute (the sheet), Dawn where it has little (bodies, trails, the lattice around a
  planet). No picture takes more than 6.0 ms at 1440 × 900; at four and a half times as many
  pixels the heaviest takes more than a frame at 60 a second, with either.
- **bgfx makes the smaller program, not the quicker build.** bgfx adds 1.9 MB to the
  application and Dawn 8.9 MB (8.2 MB with bgfx alone, 15.2 MB with Dawn alone). But built
  from nothing the program takes 2 min 13 s with bgfx and 2 min 11 s with Dawn, against 35 s
  without a renderer: bgfx itself compiles in seconds, and its shader compiler, a tool that
  is needed to build the program and is not part of it, is as much work to build as all of
  Dawn.
- **Dawn is the more complete thing.** It lists the adapters of the machine by name and
  kind, checks every call and says in words what was wrong with it in every build,
  translates one shader source for every API when the program starts, and has exact
  arithmetic as a switch of its interface on Metal and Direct3D. With bgfx each of these is
  missing or is worked around (see [How the two differ](#how-the-two-differ)).
- **Reach is nearly the same.** Both cover Metal, Direct3D 12 and 11, Vulkan and OpenGL on
  Linux. Only bgfx has OpenGL on Windows. Neither has OpenGL on macOS.

**Recommendation.** Keep Dawn as the renderer the program uses unless told otherwise. Keep
bgfx as a switch: it is the lean build, and a second renderer that must agree with the first to
a hundredth of a level is the strongest test either has (see the summary above). Decide whether to keep maintaining two sets of shaders after both have run on
Windows and Linux, where they differ most and where nothing has been run yet. One thing
weighs against bgfx there in advance: its shader compiler has no switch for exact arithmetic
with Direct3D, so the defect found here on Metal may be waiting on Windows without a remedy
of the kind used here.

**On Windows.** The defect was waiting there, and the shaders themselves now carry the remedy
(see [Not done for the other APIs](#exact-shader-arithmetic)). Dawn had a problem of its own
there: through Direct3D it hands its shaders, translated to HLSL when the program starts, to
a Microsoft compiler. FXC, which is all Direct3D 11 has, takes half a minute over the
sheet's and more than three over the lines on it. DXC takes a fifth of a second over the
same. Dawn reaches DXC only when it is built for it (`DAWN_USE_BUILT_DXC`, which builds DXC
from its sources, an LLVM of its own); all that needs at run time is `dxcompiler.dll`, which
Microsoft publishes, built and signed, with every release of DXC, free to give out with a
program. It is open source, and from DXC 1.8.2502 on it signs the shaders itself, as
Direct3D asks, which before only `dxil.dll` did, a library of Microsoft's that is not. So
Dawn is compiled as if it had built DXC; the build downloads release 1.10.2611 from GitHub,
checked against its SHA-256, and puts its `dxcompiler.dll` beside the programs and into the
package (`STF_DXC_DIRECTORY` names another, such as the Windows SDK's); and Dawn on Direct3D
12 starts the application in about a second, on an NVIDIA RTX 3070 laptop GPU and on WARP
alike. A program without it beside it tells Dawn to use FXC, which works, slowly.

Two things make the wait shorter where it is long, and say what it is. Dawn keeps what it
compiles when it is given a place (`RendererOptions::shader_cache`; the application's
per-user cache unless told otherwise): its cache is asked by a key that names the shader,
the adapter, its driver, the toggles and Dawn's own version, and keeps one file a key. And
the scene's eight pipelines are made on Dawn's own threads (`CreateRenderPipelineAsync`), side
by side: the application draws its interface meanwhile, with what is being compiled in place
of the picture, and `render_scene` waits for whatever is not done. The interface's own
pipeline and the one that puts the picture in the window are made first, before the scene's
are begun, as they would otherwise wait behind them (on Direct3D 11, 24 s of a black window).
On Direct3D 11 the first start took 6 min 48 s: seven of the pipelines were done in 24 s, and
the rest was FXC over the one that draws lines on the sheet, which no number of threads
shortens. The next start took 0.9 s. On Direct3D 12 with DXC the cache takes a start from
0.8 s to 0.65 s. bgfx stays first on Windows, as it was made while Dawn took minutes there.

Drawing through Direct3D 11 is slow with Dawn: a frame of the sheet keeps that RTX 3070 busy
for 21 ms with exact geometry and 30 ms with exact arithmetic, where Direct3D 12 (DXC) and
bgfx through Direct3D 11 (shaders compiled with the build) take about 1 ms. Dawn has FXC
compile at its lowest level of optimisation unless told otherwise. Telling it not to optimise
at all (Dawn's `d3d_skip_shader_optimizations`, which the environment variable
`STF_DAWN_TOGGLES` turns on, as it does any of Dawn's toggles: `a,b,-c` turns a and b on and
c off) takes the first start from minutes to 17 s, and a frame of the sheet from 21 ms to 32.
Whether FXC's full optimisation (`fxc_optimizations`) makes the frames short has not been
measured: it takes longer still to start (over fifteen minutes, three starts side by side).
Frame rates measured while Dawn is compiling count the pictures that say so, which take next
to nothing: a run that simulated no time measured them.

A compile cannot be stopped, and a Dawn device that is destroyed waits for those under way.
So a renderer that is replaced while it compiles (another API chosen in the Preferences panel)
only lets go of the window (`Renderer::let_go_of_window`) and is destroyed once it has
finished, and a program that ends meanwhile hides its window and exits without waiting.

## Choosing

| Where | How |
|---|---|
| When the program is built | `STF_RENDERERS`: `dawn`, `bgfx`, `dawn;bgfx` or `none`. The first named is the one used unless another is asked for; on Windows bgfx comes first, and bgfx alone is the default (see above). The `dev` and `release` presets build both. |
| When it is started | `--renderer dawn` or `--renderer bgfx`; `--list-gpu` lists the adapters of each. |
| While it runs | The Preferences panel: the renderer is replaced between two frames, like for another GPU API. The choice is remembered. |
| In tests | `--switch-renderer <n>` changes to the next library after n frames. |

A build with one renderer contains nothing of the other.

## What is compared

| | Dawn | bgfx |
|---|---|---|
| Version | v20261211.183201 | v1.175.9682-625 (API version 175), with bx and bimg |
| What it is | WebGPU, a standard interface, implemented on the native APIs | an interface of its own on the native APIs |
| Our renderer | `src/gfx_dawn`: 1213 lines of C++ | `src/gfx_bgfx`: 1333 lines of C++ |
| Shaders | 723 lines of WGSL in 7 files | 890 lines of bgfx's GLSL dialect in 17 files, the same arithmetic line for line |
| How shaders reach the GPU | as text in the program; Dawn translates them for the API in use when the renderer starts | compiled when the program is built, by bgfx's `shaderc`, once for each shading language the build's APIs take; the results are in the program |
| Dear ImGui | drawn by Dear ImGui's own WebGPU backend | drawn by our renderer (Dear ImGui ships no backend for bgfx) |
| Downloaded sources | 0.6 GB | 0.4 GB |

## How it was measured

- **Machine:** Apple M4 (4 performance and 6 efficiency cores), 24 GB, macOS 27.2. Both
  renderers draw through Metal on the M4's GPU.
- **Build:** the `release` preset: Clang 23.1.7, `-O3`; CMake 4.1.2, Ninja 1.13.2 with its
  default of 12 jobs at a time.
- **Build times** are of fresh build trees with the sources already downloaded, configured
  with `-DSTF_RENDERERS=dawn`, `=bgfx` and (for what is left without a renderer) the
  `headless-release` preset, one after the other with nothing else running.
- **Drawing** is timed by `tests/bench/stf_render_bench`, without a window. Six pictures of
  the application are composed once, as the application composes them after two seconds of
  running, and each renderer draws each picture in batches (200 pictures, then one read
  back, which waits for the GPU to finish). The batches of the renderers take turns; the
  fastest of nine counts. "Handing over" is the time the program spends telling the renderer
  what to draw, during which the GPU is already working; "drawn" is the whole batch, to the
  point where the last picture has been read back, per picture. Before timing, the pictures
  of the renderers are compared.
- **Without the flat grid.** The application draws a flat grid with its sheets to compare
  them with; the sheets timed here are without it.
  `stf_render_bench --flat-grid` adds it. The three pictures with a sheet then take 19 to
  36 % longer with either library (drawn: 1.98, 2.45 and 7.15 ms with Dawn, 1.58, 2.04 and
  6.25 ms with bgfx), and the libraries' pictures differ by as little as without it.
- **Repeatability:** the program was run three times with exact arithmetic and twice with
  the GPU's own; the last run of each is the one shown. The cells of the pictures with the
  sheet agree between the runs to within 0.5 %, all cells to within 8 %.

To repeat:

```sh
cmake --preset release && cmake --build --preset release
build/release/tests/bench/stf_render_bench                     # the tables below
build/release/tests/bench/stf_render_bench --shader-math fast  # with the GPU's own arithmetic (or: geometry)
```

## Results

### Building

| Fresh build of the program and its tests | Configuring | Building | Processor time | Steps |
|---|--:|--:|--:|--:|
| without a renderer (`headless-release`) | 1.9 s | 35 s | 3 min 24 s | 380 |
| with Dawn | 11.2 s | 2 min 11 s | 18 min 32 s | 1232 |
| with bgfx | 2.6 s | 2 min 13 s | 18 min 41 s | 1238 |

Where the time goes, from Ninja's own log (the durations of the steps added up; they run
twelve at a time and slow each other down, so the sums are larger than the processor time):

| Steps | With Dawn | With bgfx |
|---|--:|--:|
| Dawn, with Tint and Abseil | 766 steps, 1060 s | |
| bgfx, bx and bimg, the libraries | | 67 steps, 40 s |
| `shaderc`, with glslang, SPIRV-Tools and SPIRV-Cross | | 690 steps, 1043 s |
| our twelve shaders compiled for Metal | | 12 steps, 3 s |
| the program, its tests and the other dependencies | 466 steps, 417 s | 469 steps, 423 s |

- The two cost the same to build from nothing. Of what bgfx adds, 96 % is `shaderc`. A
  project that kept a built `shaderc` beside its sources would build bgfx in well under a
  minute; this one compiles every dependency from its pinned source, and so it does not.
- A build with both was not timed from nothing; nothing is shared between the two but what
  the last row holds.
- After a change to the program's own code neither library is built again, so this is the
  cost of a first build, of a new build tree, and of the CI.
- Dawn generates part of its code with Python while configuring and building, which is why it
  needs Python and takes longer to configure.

### Size

| | Application | Without its symbols |
|---|--:|--:|
| with Dawn | 15.2 MB | 12.1 MB |
| with bgfx | 8.2 MB | 7.2 MB |
| with both | 17.1 MB | 13.7 MB |

So Dawn adds 8.9 MB to the program and bgfx 1.9 MB; the 6.3 MB that are left are the program
itself with Dear ImGui, ImPlot, GLFW and the data compiled into it. These are release builds,
statically linked, with Metal as the only API; with more APIs compiled in, both grow.
`shaderc` is 19 MB and stays in the build tree.

### Drawing

<!-- stf_render_bench output begins -->
Pictures of 1440 x 900 pixels; 200 in a batch, the fastest of 9 batches. Shader arithmetic: exact.

| Renderer | Draws through | Created in | First picture after another |
|---|---|---:|---:|
| dawn | metal, Apple M4 | 22 ms | 6 ms |
| bgfx | metal, Apple GPU (vendor 0x106b, device 0x03f1) | 21 ms | 6 ms |

| Picture | dawn: handing over | dawn: drawn | bgfx: handing over | bgfx: drawn | Pictures differ by |
|---|---:|---:|---:|---:|---:|
| Earth and Moon on the sheet | 1.067 ms | 1.558 ms | 1.229 ms | 1.253 ms | 0.0003 levels |
| Earth and Moon, no fabric | 0.074 ms | 0.104 ms | 0.120 ms | 0.125 ms | 0.0000 levels |
| Sun, Earth and Moon: the sheet around the Earth | 1.232 ms | 1.799 ms | 1.466 ms | 1.496 ms | 0.0005 levels |
| Solar system on the sheet, whole field | 4.127 ms | 6.023 ms | 5.173 ms | 5.250 ms | 0.0018 levels |
| Sun, Earth and Moon: the lattice around the Earth | 0.100 ms | 0.147 ms | 0.169 ms | 0.176 ms | 0.0000 levels |
| Solar system in the lattice, whole field | 0.259 ms | 0.379 ms | 0.338 ms | 0.348 ms | 0.0000 levels |
<!-- stf_render_bench output ends -->

- **"Drawn" is the figure to compare.** Dawn hands a picture over without waiting for the GPU,
  which is then still a third of the batch behind (in every row "drawn" is 1.46 times "handing
  over"). bgfx's end of a frame evidently waits for the GPU on Metal: its two columns nearly
  coincide.
- **With the sheet**, where the GPU evaluates the field at every pixel, bgfx takes 13 to 20 %
  less time than Dawn for the same arithmetic. The shaders are the same line for line; what
  differs is who translates them for Metal (Tint for Dawn, glslang and SPIRV-Cross for bgfx).
  Why that makes this difference has not been looked into.
- **Without the sheet** the GPU has little to do, and what counts is the work of handing
  over: bgfx takes 20 % more time for bodies and trails and for the lattice around the Earth
  (it lays out the pieces of the lines on the CPU and ends a frame for every picture), and 8 %
  less for the lattice of the whole solar system.
- **A frame at 60 a second has 16.7 ms.** At 1440 × 900 the heaviest picture, the whole solar
  system on the sheet, takes a third of that. At 3024 × 1964, a full-screen window on a
  high-density display, short runs (three pictures a batch, so that reading the picture back
  counts for about a millisecond of each) gave 19 ms with Dawn and 18 ms with bgfx for that
  picture and 6 to 7 ms for the other two with the sheet. That is more than a frame, and
  nearly all of it is the price of exact arithmetic: with the GPU's own it is 7.5 and 8.1 ms.

### Starting

| | Dawn | bgfx |
|---|--:|--:|
| Creating the renderer (adapter, device, shaders, pipelines) | 20 ms | 25 ms |
| The first picture after that | 6 ms | 9 ms |
| The application from start to exit, one frame drawn | 0.12 s | 0.10 s |

Each in a build with that renderer alone, the fifth run in a row. The first run after a
build, when the operating system has not compiled the shaders before, took 37 + 9 ms with
Dawn and 41 + 12 ms with bgfx; in a build with both, the renderer that is created first also
pays for what the process loads once (up to 170 ms in a first run). Starting is not where
the two differ.

### In a window

Not compared. The machine's screen was locked while this was measured, so the windows of the
application were hidden, and a hidden window shows the libraries' habits rather than their
speed: Dawn went on at 9 to 11 ms a frame whether or not it was asked to keep step with the
display; bgfx does not present to a window that cannot be seen and came back after 0.9 ms,
for 1130 frames a second of the whole interface that nobody saw.

That last is not a way for a program to behave, whoever's habit it is. The application now
waits out the rest of 4 ms when a frame that was to keep step with the display comes back
sooner (no display takes frames faster), and a test holds it to that: bgfx with a hidden
window then draws 180 frames a second. `--no-vsync` still means what it says. A frame limit
(`--frame-limit`, or the Preferences panel) holds either to fewer, to within a frame a second:
on Windows the wait is a high-resolution timer, where a plain sleep would end on the system's
15.6 ms tick.

## Exact shader arithmetic

The sheet and the lattice are evaluated on the GPU in single precision, with the arithmetic
arranged so that single precision is enough: places are taken relative to the nearest patch
of the mesh before anything is added up, and small terms are kept apart from large ones.
That only works if the GPU computes what is written.

Metal does not promise to. Its compiler has three settings: *fast* (the default: sums and
products may be regrouped, among other liberties), *relaxed*, and *safe* (as written, by
IEEE 754). bgfx leaves the default. Dawn asks for *relaxed* unless a shader module is created
with `strictMath`, which gives *safe*.

What that did, measured by `tests/renderers/test_sheet.cpp` ("grid lines are where they
belong in a patch far from the centre of the sheet"): a star, a planet thirty astronomical
units out, the sheet with a well four billion kilometres deep seen at an angle, and the
places of 304 grid lines in the picture compared with where the same sheet computed in double
precision puts them.

| Arithmetic | Dawn: worst line | bgfx: worst line |
|---|--:|--:|
| Metal's default (fast) | (Dawn does not use it) | 3.00 pixels |
| relaxed | 0.11 pixels | 3.00 pixels |
| safe (as written) | 0.12 pixels | 0.12 pixels |

A tenth of a pixel is what the measurement itself resolves. With a level sheet seen from above
all of these are right: the error is in how far down the mesh is pushed, which the vertex
shader works out.

And in colours, for the picture of the whole solar system on the sheet (1440 × 900):

| Compared | Mean difference | Largest | Pixels that differ | by more than 16 levels |
|---|--:|--:|--:|--:|
| Dawn safe and bgfx safe | 0.002 levels | 10 | 0.6 % | 0 |
| Dawn relaxed and Dawn safe | 0.021 levels | 9 | 6.0 % | 0 |
| bgfx fast and bgfx safe | 0.084 levels | 44 | 11.6 % | 1064 |

So both renderers ask for *safe* unless told otherwise (`RendererOptions::shader_math`, which
is `exact` by default). With Dawn it is the `strictMath` of the shader modules. bgfx has no
such switch; our renderer puts the line `#pragma METAL fp math_mode(safe)` in front of the
Metal source of each compiled shader before handing it to bgfx.

### Three settings

Where a line is drawn is worked out in the vertex shaders, which push the mesh down; the
fragment shaders colour what is there, and it is they that take the time. So there is a
setting between the two: *exact geometry*, as written in the vertex shaders and as the GPU
likes in the fragment shaders. With Dawn the text of a shader is then compiled twice, once
strictly for its vertex stage; with bgfx the line above goes in front of the vertex shaders
only.

| `--shader-math`, Preferences panel | Vertex shaders | Fragment shaders |
|---|---|---|
| `exact` (default) | as written | as written |
| `geometry` (Exact geometry) | as written | as the GPU likes |
| `fast` | as the GPU likes | as the GPU likes |

The time to draw a picture of 1440 × 900 (the "drawn" of the tables above), measured with
`stf_render_bench --shader-math <setting>`:

| Picture | Dawn: exact | geometry | fast | | bgfx: exact | geometry | fast |
|---|--:|--:|--:|---|--:|--:|--:|
| Earth and Moon on the sheet | 1.637 ms | 0.691 ms | 0.686 ms | | 1.322 ms | 0.586 ms | 0.560 ms |
| Sun, Earth and Moon: the sheet around the Earth | 1.913 ms | 0.759 ms | 0.744 ms | | 1.603 ms | 0.664 ms | 0.613 ms |
| Solar system on the sheet, whole field | 6.588 ms | 3.098 ms | 2.060 ms | | 5.763 ms | 2.658 ms | 1.808 ms |
| Earth and Moon, no fabric | 0.099 ms | 0.102 ms | 0.100 ms | | 0.120 ms | 0.131 ms | 0.122 ms |
| Sun, Earth and Moon: the lattice around the Earth | 0.146 ms | 0.147 ms | 0.128 ms | | 0.174 ms | 0.181 ms | 0.148 ms |
| Solar system in the lattice, whole field | 0.378 ms | 0.379 ms | 0.188 ms | | 0.346 ms | 0.351 ms | 0.205 ms |

- **Exact costs two to three times fast** for a sheet, and twice for the lattice of many
  bodies.
- **Exact geometry costs 1 to 8 % more than fast for the sheet of a few bodies and half as
  much again for the solar system's**, where eleven bodies are summed at every point of the
  mesh; that is still less than half of exact.
- **For the lattice it buys nothing**: a lattice is all vertex shader, so exact geometry
  costs what exact does.

What exact geometry gives up, in the picture the tests use for it (a deep sheet seen at an
angle, 30 astronomical units from its centre): an eighth of the pixels differ from the exact
picture, by a level or two (0.04 levels in the mean), and none by more than 16, which is
what a displaced line would do. Its lines are within 0.2 pixels of where the CPU puts them,
like the exact picture's (`tests/renderers/test_sheet.cpp`). With `fast`, bgfx draws 13 % of
that picture's pixels more than 16 levels off: the lines are elsewhere. The two renderers
agree with each other under exact geometry as they do under exact (0.0003 to 0.0004 levels
in the pictures above); under `fast` their pictures of the solar system on the sheet are
0.63 levels apart, which the timing program reports and, in that mode, does not count as a
failure.

Everything is exact unless something else is chosen, in keeping with the rule that speed is
not bought with accuracy without being asked. The Preferences panel offers the three
settings and remembers the choice; `--shader-math` sets it for a run (`--fast-shader-math`
is the same as `--shader-math fast`), and the application says on its `GPU:` line when it is
not exact. Where the GPU API does not let it be chosen (see below), the `GPU:` line and the
Performance panel say what the API gives instead: `shader arithmetic as vulkan has it: fast`. At high resolutions the cost of exact is real (see [Drawing](#drawing)), and
exact geometry is the setting for a display where it does not fit into a frame.

**Not done for the other APIs.** With Dawn, `strictMath` also reaches Direct3D 11 and 12 (as
the compiler's IEEE strictness); Dawn has no such feature for Vulkan and OpenGL. With bgfx,
Direct3D's shaders are compiled when the program is built, by `shaderc`, which has no switch
for strictness, and SPIR-V and GLSL allow a multiplication and an addition to be fused unless
told otherwise, which `shaderc` does not tell them.

With Direct3D 12 it showed: the lines on the sheet were up to 3 pixels from where the CPU puts
them where the sheet is deep, and a black hole's well was not as deep as it is. The shaders
now say it themselves. A value declared `STF_EXACT` (`src/gfx_bgfx/shaders/frame.sh`) is HLSL's
`precise`, which FXC computes as written, and so is everything it is computed from: where a
vertex lands, and the colour a fragment shader gives. With that, bgfx on Direct3D 12 passes
the tests of the sheet's lines and of the black hole's depth. One test fails there for both
renderers, the flat grid's: on that NVIDIA GPU two pictures of the same thing differ by one
level of the value shading, Dawn's as bgfx's, so it is the API or the driver. With
Vulkan and OpenGL `STF_EXACT` is nothing yet, and the tests of exactness have not been run
through them.

## The shells

The surfaces of equal clock slowing ([PHYSICS.md](PHYSICS.md), section 8.1) are the one
form of the fabric that the GPU does not evaluate. They are found on the CPU in double
precision, and a renderer is handed finished triangles: one list of corners of 28 bytes
each (place relative to the eye, normal, colour, and which ball of the view it belongs to)
and one list of indices. What is left for the shaders is how bright a piece is: more where
the line of sight grazes it than where it meets it squarely, faded out towards the edge of
its ball, passed over to a finer ball where there is one, a line where it crosses the
plane, and nothing above the plane when the shells are cut open. Both renderers draw them
last, adding their light to what is there, tested against the depth of the bodies and
written to no depth, seen from both sides.

Measured on 2026-12-16 with the same program and settings as the tables above (a run in
which the other rows came out 15 to 20 % slower than recorded there):

| Picture | dawn: handing over | dawn: drawn | bgfx: handing over | bgfx: drawn | Pictures differ by |
|---|---:|---:|---:|---:|---:|
| Sun, Earth and Moon: the lattice around the Earth, for comparison | 0.116 ms | 0.171 ms | 0.199 ms | 0.208 ms | 0.0000 levels |
| Sun, Earth and Moon: the shells around the Earth | 0.121 ms | 0.182 ms | 0.308 ms | 0.315 ms | 0.0000 levels |
| Solar system in shells, whole field | 0.833 ms | 1.219 ms | 1.437 ms | 1.469 ms | 0.0000 levels |

- **Drawing them is cheap**: the shells of the whole solar system take a sixth to a fifth
  of what its sheet does. With the arithmetic left to the GPU (`--shader-math fast`) they take 0.67 ms
  with Dawn and 0.70 ms with bgfx, and the two libraries' pictures are the same either way.
- **Finding them is what costs.** While the simulation runs the shells are found anew for
  every picture, and `stf_render_bench` reports that part in a table of its own ("Put
  together in"): 3.5 ms around the Earth and 12 ms for the solar system, against 0.05 ms
  or less for a sheet or a lattice. That is on ten cores: each ball of the view is searched
  on a thread of its own (the solar system's view has ten), which brought the application's
  frame of the solar system from 24 ms to 11 ms without changing a bit of what is found.
  While the simulation is paused, or nothing they depend on changes, they are kept. Nothing
  further has been done to make it faster.
- **Eight bits a colour set a limit.** The picture is kept in eight bits a channel, and each
  piece of a shell adds its light to it rounded to those: by half a level at most each time.
  A line of sight through eleven shells passes 22 pieces, and the errors add up: where the
  exact sum is 140 levels the picture has 132. The test that compares the GPU's shells with
  the CPU's arithmetic allows for it by the number of passages. A picture kept in more bits
  would not have it; none is, so far.

## GPU APIs each reaches

| | Dawn | bgfx |
|---|---|---|
| Metal (macOS) | yes; **run** | yes; **run** |
| Direct3D 12 (Windows) | yes; **run**, the tests (DXC; seven minutes of starting with FXC) | yes; **run**, the tests |
| Direct3D 11 (Windows) | yes; **run** the application (FXC: 6 min 48 s the first time, 0.9 s from the cache; the sheet 21 to 30 ms a frame) | yes; **run** |
| Vulkan (Windows, Linux) | yes; **run** on Windows | yes; **run** on Windows |
| OpenGL (Linux) | yes | yes, 4.3 |
| OpenGL (Windows) | no; Direct3D 11 is its fallback | yes, 4.3; **run** |
| OpenGL ES (Linux) | yes | yes, 3.0 |
| OpenGL (macOS) | no | no: Apple's stops at 4.1 |
| On the CPU | whatever adapter of that kind the system has (WARP on Windows, **run** through Direct3D 12; Mesa on Linux), by `--gpu-software` | WARP with Direct3D, by `--gpu-software` (**run**); elsewhere only if the system's driver is one |

The cells marked have been run: on macOS on an Apple M4, on Windows 11 on an NVIDIA RTX 3070
laptop GPU (the Windows cells). "Yes" otherwise means: the library has it, our build
files turn it on, and our renderer has code for what differs (the depth range and the
orientation of pictures in OpenGL, for one). `STF_GPU_APIS` chooses which are compiled in,
for both.

## How the two differ

How the two libraries differ to work with, beyond the numbers.

| | Dawn | bgfx | What it meant |
|---|---|---|---|
| Renderers in a process | any number | one: bgfx's state is global | `create_renderer` refuses a second bgfx renderer with a message; the tests that compare libraries hold one of each. |
| Adapters | all of the system's, with name and kind | one per API, known by vendor and device numbers | `--list-gpu` shows "Apple M4" for Dawn and "Apple GPU (vendor 0x106b, device 0x03f1)" for bgfx. On a machine with two GPUs, bgfx takes the system's choice. |
| When something is drawn | passes are encoded in order and submitted | draw calls go into numbered "views", drawn in that order when the frame ends | The scene is ended as a frame of its own that shows nothing, then the interface as the frame that is shown. |
| Shader language | WGSL: one source, translated when the program starts | GLSL with bgfx's macros, compiled by `shaderc` when the program is built | A build with bgfx builds `shaderc` first (most of bgfx's build time). Direct3D's shaders can only be compiled on Windows. |
| Data for shaders | blocks laid out like C++ structs | single vectors and matrices, and arrays of them | The sheet's and the lattice's parameters are arrays of four numbers, addressed by index in C++ and in the shader; nothing checks that the two agree but the tests of the pictures. |
| Per-instance data | several buffers, or one bound twice at different offsets | one buffer | A piece of a line needs its two ends. Dawn reads them from one buffer of points bound twice; for bgfx the pieces are written out on the CPU, 64 bytes each. |
| Mistakes in using it | every call is checked, in every build, and reported in words | checked in bgfx's debug build only | `error_count()`, which the tests and automated runs require to be zero, says less with bgfx in a release build. |
| Exact arithmetic | a switch on Metal and Direct3D | none | See above. |
| Which faces are culled | named for what is removed (front, back) | `CULL_CW` and `CULL_CCW`, which mean front and back whatever the winding of front faces is set to | Easy to read the wrong way round; bodies drawn inside out fail five tests. |
| Reading a picture back | copy to a buffer, map it | copy to a texture made for reading, ask for it, end frames until it has arrived | On Metal it has arrived after one. |
| A hidden window | goes on presenting | does not present, and returns at once | The application does not rely on the renderer for its pace: see [In a window](#in-a-window). |

## Tests

Everything that tests a renderer is written against the interface and runs once for each
renderer of the build: `tests/renderers/` (pixels against the CPU's arithmetic),
`tests/ui/` (every panel in every state), `tests/app/` (the program run with options, as
`app.dawn.…` and `app.bgfx.…`). On top of that:

- `tests/renderers/test_renderers_agree.cpp` has every library draw the same bodies and
  lines, sheet, far sheet (alone and with its flat grid), lattice and shells (whole and cut
  open), and requires the pictures to differ by less than 0.01 levels on average with no
  more than 0.02 % of the pixels more than 16 levels apart.
- `stf_render_bench` compares the application's own pictures before it times them, and is run
  briefly as a test.
- `tests/renderers/test_renderers.cpp` and `test_bgfx.cpp` cover the choice by name and the
  one-at-a-time rule.

The tests of the renderers are themselves checked by breaking the code on purpose (mutation
testing) and seeing a test fail. Of 29 such changes to the renderers (a state left out, a count
halved, an option ignored, the wrong library handed out), every one that changes the picture
is caught: among them the scene shown upside down in the window, the interface drawn without
its clipping, and the underside of the sheet lit like its top. Four change nothing that can
be seen on Metal: waiting for a picture that has already arrived; the stored length of a
shader source, which bgfx reads to its end anyway; and, twice, the cut of a line at the
camera's plane, which the GPU's own clipping makes as well.

Of 38 such changes to the orthographic projection, the grid's anchor and the mouse's part in
moving the view, all are caught, among them: a ball in an orthographic picture shaded as if
seen from the eye point, lines on the sheet brought closer by the rule for perspective, and
the lattice sorted into near and far by distance from the eye point instead of along the
line of sight.

## Not measured, not verified

- **Linux, and Windows beyond one machine.** On Windows, one laptop (an NVIDIA RTX 3070 and
  Intel UHD graphics) has run what the [table](#gpu-apis-each-reaches) marks; the timings
  above are all of the Mac. Linux has run only in CI, on software Vulkan.
- **Dawn's tests through Direct3D 11.** It has only FXC, and its first start takes nearly
  seven minutes: longer than a test is given. The application has run through it.
- **Frames in a visible window**: latency, resizing, a high-density display. Keeping step
  with a 165 Hz display on Windows has been measured (164 and 165 a second with bgfx and
  Dawn); on the Mac the screen was locked.
- **Start-up on a machine that has never run the program.** The operating system keeps
  compiled shaders; the figures above are with them, or of a first run after a build.
- **Power**, and the efficiency cores.
- **Machines with more than one GPU**, where the two choose differently.
- **Large scenes.** The application's pictures have eleven bodies. The CPU-built line pieces
  of the bgfx renderer are its one cost that grows with the scene.
