# Contributing to Spacetime Fabric

Thank you for wanting to help. Corrections of the physics, reports of what does not build or
run on your machine, tests, documentation and code are all welcome.

By taking part you agree to the [Code of Conduct](CODE_OF_CONDUCT.md). Security problems are
reported privately, as [SECURITY.md](SECURITY.md) says, not in a public issue.

## Before you start

- **Small fixes** (a typo, a wrong sentence, an obvious bug with its test): open a pull
  request directly.
- **Anything larger** (a new feature, a new dependency, a change to the physics, a change to
  the C interface or the commands): open an issue first and say what you have in mind, so we
  can agree on the approach before you spend time on it.
- **Physics:** a change to an equation or a constant needs its source (a paper, a standard,
  a JPL or IAU document), and goes into [docs/PHYSICS.md](docs/PHYSICS.md) with it.

## Setting up

The [Requirements](README.md#requirements) section of the README lists the toolchain and what
each part of the project needs. In short: upstream LLVM/Clang 23 or newer, CMake 3.30 or
newer, Ninja, Python 3 and git. Dependencies are downloaded at configure time into `.deps/`.

```sh
cmake --preset dev               # Debug, sanitizers, both renderers, every kernel set
cmake --build --preset dev
ctest --preset dev               # everything that needs no GPU
ctest --preset dev-gpu           # the renderers and the interface; windows appear briefly
```

Without a GPU, or to work on the engine alone, the `headless` preset builds and tests
everything but the display in a fraction of the time.

## What a pull request needs

1. **It builds without warnings.** Warnings are errors in the project's own code
   (`STF_WARNINGS_AS_ERRORS`), with a strict set: shadowing, implicit conversions (sign
   included), implicit promotion to double, unused entities and more (see `cmake/CompilerSettings.cmake`).
2. **The tests pass**, in the presets your change touches:
   - `ctest --preset dev` always (it runs under AddressSanitizer and UBSan);
   - `ctest --preset dev-gpu` if you changed anything that draws (`gfx*`, `renderers`, `ui`,
     `app`), on its own: window tests must not run in parallel with other window tests;
   - `ctest --preset headless-release` if you changed the physics: it runs the long
     validation against JPL that the Debug presets skip;
   - `cmake --preset minimal && cmake --build --preset minimal` if you changed what is built
     when (CMake, the switches, `#if STF_HAS_...`).
3. **It comes with tests.** Every change in behaviour has a test that fails without it. Tests
   compare with something independent of the code under test: a closed form, a published
   value, JPL's ephemeris, the scalar kernels, the CPU's version of what the GPU draws. A test
   that only repeats what the code computes proves nothing.
4. **It is laid out as `.clang-format` says:** `cmake --build --preset dev --target format`
   does it, and `--target format-check` checks it (as CI does).
5. **It follows [docs/STYLE.md](docs/STYLE.md)**: what a formatter cannot check.
6. **New files start with the licence notice** (see [Licence of contributions](#licence-of-contributions)).
7. **The documentation says what changed**: the README for what a user sees, `docs/` for the
   physics, the architecture, the engine's interfaces and the commands, and
   [CHANGELOG.md](CHANGELOG.md) under *Unreleased*.

## Commits

- One logical change per commit, which builds and passes the tests on its own.
- The subject says what the change does for someone using the program or the engine, in a
  plain sentence of at most about 72 characters, without a full stop, for example
  *Follow close passages, stop where bodies touch, and let scenarios be changed*.
- The body, after a blank line, says why, and anything a reviewer should know: what was
  measured, what was not tested, what was left for later.

## Making a release

Releases are made by CI from a version tag, by those who can push to the repository:

1. Set the version in `CMakeLists.txt` (`project(spacetime_fabric VERSION x.y.z ...)`) and in
   `CITATION.cff` (`version`, and `date-released`).
2. In [CHANGELOG.md](CHANGELOG.md), head the *Unreleased* section `[x.y.z] - YYYY-MM-DD`,
   start an empty *Unreleased* above it, and add the version's link at the bottom.
3. Commit that on `main`, then tag the commit and push the tag:
   `git tag -a vx.y.z -m "Spacetime Fabric x.y.z"` and `git push origin vx.y.z`.

CI then builds and tests everything on the three systems as it does for `main`. When all of it
has passed, its `release` job checks that the tag, `CMakeLists.txt`, `CITATION.cff` and the
changelog give the same version, and publishes the GitHub release: the changelog's section as
its notes, the three packages, `SHA256SUMS`, and an attestation for each package of where it
was built. A tag with a suffix, such as `v0.2.0-rc.1`, makes a pre-release, with notes from a
changelog section headed `[0.2.0-rc.1]`.

## Where things are

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) describes how the program is put together, and
the README's [Layout](README.md#layout) gives the directories and modules. In short, each
module directory of `src/` is one static library and one C++20 named module, with its tests in
the same directory under `tests/`; `src/capi`, `src/cli` and `src/app` are the C interface and
the two programs. Modules low in the list never import modules higher up: the
engine (`core` to `sim`) knows nothing of drawing, and `view` and `control` nothing of any
rendering library.

## Licence of contributions

The project is under the [Mozilla Public License 2.0](LICENSE). By contributing you agree
that your contribution is licensed under it too (the "inbound = outbound" convention; there
is no separate agreement to sign).

Every source file that can hold a comment begins with the notice, with the comment style of
its language:

```cpp
// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
```

You may add a `Copyright (c) <year> <your name>` line of your own above the SPDX line of a
file you wrote or changed substantially.

Code copied from elsewhere must be under a licence compatible with the MPL 2.0, keep its own
notice, and be named in the pull request. A new dependency goes into
`cmake/Dependencies.cmake` pinned to a commit, and into the third-party table of the README.
