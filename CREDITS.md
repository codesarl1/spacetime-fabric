# Credits

## Who made Spacetime Fabric, and how

Spacetime Fabric is a project by **Jaydeep Saravaiya**, an engineer who is enthusiastic
about space exploration and about the technology and theories that are discovered (and
sometimes debunked) along the way.

**Most of the work was done by Claude, an AI model made by Anthropic.** Claude wrote nearly
all of the code, the tests and the documentation, and looked up the physics and the
published measurements the program uses. Jaydeep decided what to build, chose between the
options, tried the program out, asked for changes, and is responsible for what is published.

## A note on accuracy

The author is not an astrophysicist, and cannot vouch for the physics as an expert could.
What the program computes follows published equations and measurements, each with its source
(docs/REFERENCES.md), and is tested against data from NASA's Jet Propulsion Laboratory. Where
a picture is this program's own way of showing something, rather than a method physicists
use, the program and its documentation say so. Where science has not settled a question, or
something has not been observed, that is said too.

Even so, there will be mistakes. If you find one, please open an issue on the project's
GitHub page: corrections from people who know the subject are very welcome.

## Open-source software in the programs

Spacetime Fabric is built on the open-source projects below: its programs contain their code,
and are in that sense works derived from them. Each is the work of its own authors and is
used under its own licence, as published, at the version the build pins; none of them
endorses Spacetime Fabric. Thank you to all of their authors. The full
licence texts of everything a build contains are in THIRD_PARTY_NOTICES.txt, which is made
with the build, installed beside the programs, and shown by `spacetime_fabric --credits`,
`stf credits` and *Help > About* in the application.

- **Eigen** (MPL-2.0) - vectors, matrices and linear algebra.
  https://eigen.tuxfamily.org
- **Highway** by Google (Apache-2.0 or BSD-3-Clause) - fast inner loops (SIMD).
  https://github.com/google/highway
- **xsimd** by the xtensor developers (BSD-3-Clause) - fast inner loops (SIMD).
  https://github.com/xtensor-stack/xsimd
- **JSON for Modern C++** by Niels Lohmann (MIT) - the messages by which other programs
  drive the program. https://github.com/nlohmann/json
- **Dawn** by Google, with its shader compiler **Tint** (BSD-3-Clause) - drawing with the GPU
  through WebGPU. https://dawn.googlesource.com/dawn
- **Abseil** by Google (Apache-2.0), **WebGPU headers** (BSD-3-Clause) and **SPIR-V Headers**
  by Khronos (MIT-style) - used inside Dawn.
- **bgfx**, **bx** and **bimg** by Branimir Karadzic (BSD-2-Clause) - drawing with the GPU,
  the second renderer. https://github.com/bkaradzic/bgfx
- **ASTC Encoder** by Arm (Apache-2.0) - used inside bimg.
- **GLFW** (Zlib) - the window, keyboard and mouse. https://www.glfw.org
- **Dear ImGui** by Omar Cornut (MIT) - the panels and controls.
  https://github.com/ocornut/imgui
- **ImPlot** by Evan Pezent (MIT) - the plots. https://github.com/epezent/implot
- **stb_image_write** by Sean Barrett (MIT or public domain) - saving screenshots.
  https://github.com/nothings/stb
- **IBM Plex Sans** by IBM, and **B612** by Airbus, Intactile Design, ENAC and Universite
  de Toulouse (SIL Open Font License 1.1) - the typefaces of the interface.

## Open-source software used to build and test

These are not part of the programs, but the project could not be built or tested without them.

- **LLVM and Clang** (Apache-2.0 with LLVM exceptions) - the compiler, its C++ library, and
  clang-format. https://llvm.org
- **CMake** (BSD-3-Clause) and **Ninja** (Apache-2.0) - the build. https://cmake.org,
  https://ninja-build.org
- **Catch2** (BSL-1.0) - the tests. https://github.com/catchorg/Catch2
- **Python**, with **Jinja2** and **MarkupSafe** (BSD-3-Clause), which Dawn uses to generate
  code while it is built.
- bgfx's shader compiler and the projects inside it: **glslang**, **SPIRV-Tools**,
  **SPIRV-Cross**, **Tint** and others (BSD- and Apache-style licences) - turning the bgfx
  renderer's shaders into the languages of the GPU interfaces.

## Data

- **NASA/JPL Horizons** (https://ssd.jpl.nasa.gov/horizons/), which provides the starting
  positions and velocities of the Sun, the planets, the Moon, Pluto and the Ulysses
  spacecraft, and the ephemeris the simulation is checked against (DE441). Data courtesy of
  NASA/JPL-Caltech.
- **NAIF** at JPL, for the masses (GM values) of the DE440 ephemeris.
- The masses and orbits of the stars, pulsars and black holes come from the scientific papers
  listed in docs/REFERENCES.md.

## Science

Every equation, constant and measurement the program uses is listed with its source in
docs/REFERENCES.md (also in the program, beside these credits), and docs/PHYSICS.md explains
how each is used.
