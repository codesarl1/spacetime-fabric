# Benchmarks: the inner loops, implemented four ways

The forces between the bodies and the field at points are computed by *kernels*, and the build
can contain up to four implementations of them (see [ARCHITECTURE.md](ARCHITECTURE.md),
"Kernels"). All four compute the same numbers, which the tests hold them to. This page
records how fast each is, so that it can be decided which of the integrations are worth
having. ([RENDERERS.md](RENDERERS.md) does the same for the two rendering libraries.)

Measured on 2026-12-15 on one machine. What could not be measured is listed at the end, and
it is a lot: every processor that is not an Apple M4.

## Summary

- **Highway and xsimd are twice as fast as the plain loops for many bodies** (32 and more),
  1.4 to 1.5 times for the 8 to 11 bodies of a solar system, level at 4, and 3 to 6 % slower
  than the plain loops over a whole step with 2 or 3 bodies. Twice is the most that this
  processor's vectors of two doubles can give.
- **The two are equally fast here**, to within the noise. They are the same code
  (`simd_kernels.inc`) compiled to the same NEON instructions; they differ in how the
  instructions are chosen, which this machine cannot show.
- **The Eigen kernels are not faster than the plain loops anywhere, and half as fast or worse
  where it matters**: 0.2 to 0.7 times for up to 11 bodies, 0.5 to 0.7 times on the fields,
  level only from 32 bodies on. They are the default (`STF_SIMD=eigen`), so the application
  as built by default takes twice as long per step of the Earth and Moon as it would with
  `--simd scalar`.
- **For the field at points no library gains anything**: the compiler vectorises the plain
  loops by itself.
- **No speed was bought with accuracy.** The fields are the same bit for bit in all four;
  the forces differ by at most 8 rounding errors of the largest value, from the order of
  adding (the tests allow 64).

**Recommendation.** Make `highway` the default where it is built (the presets build it), and
`scalar` the default otherwise; keep `xsimd` as a switch until it has been measured on x86,
where the two libraries differ; stop using Eigen for kernels (it stays as the library for
vectors and matrices everywhere else). The default is `eigen` until that is decided.

## What is compared

| Kernel set | Written with | Instructions used | Here |
|---|---|---|---|
| `scalar` | plain loops; the reference the others are held to | what the compiler makes of the loops | NEON for the field loops, one number at a time for the forces |
| `eigen` | Eigen 5.0.1 array expressions | fixed when the program is built | NEON |
| `highway` | Google Highway 1.4.0 | chosen when the program runs, from what the processor has | NEON (`NEON_BF16`) |
| `xsimd` | xsimd 14.3.0 | fixed when the program is built | NEON (`arm64+neon`) |

`spacetime_fabric --list-simd` prints what each set reports about itself on the machine it
runs on.

None of them uses fused multiply-add, and the build forbids the compiler to introduce it
(`-ffp-contract=off`), because it changes results. That costs some speed which a program
with looser rules would have; it is not measured here, since it is not on offer.

## How it was measured

- **Machine:** Apple M4 (4 performance and 6 efficiency cores), 24 GB, macOS 27.2.
- **Build:** the `headless-release` preset: Clang 23.1.7, `-O3`, no fast-math, no contraction.
  One thread.
- **Program:** `tests/bench/stf_bench`. Each cell is one piece of work done by one kernel set.
  The work is repeated in batches of at least 25 ms; the batches of the four kernel sets take
  turns, so that whatever else the machine does falls on all alike; the fastest of 11 batches
  counts. Before timing, the results of every kernel set are compared with the reference's,
  and the program fails if they are not the same to within what the tests allow.
- **Repeatability:** the program was run four times; the last run is the one shown. Most cells
  agree between the runs to within 3 %, all but one to within 7 %. That one (a step of the
  solar system with Highway) came out 40 % slower in one run than in the other three, with
  nothing changed; treat a single surprising cell as a reason to run again.

To repeat:

```sh
cmake --preset headless-release && cmake --build --preset headless-release
build/headless-release/tests/bench/stf_bench
```

## Results

The output of the program (its headings moved one level down, nothing else changed). In
brackets: how many times faster than `scalar`.

<!-- stf_bench output begins -->
### Kernel sets of this build

| Kernel set | Instructions |
|---|---|
| scalar | as the compiler chooses |
| eigen (default) | ARM NEON |
| highway | NEON_BF16 |
| xsimd | arm64+neon |

Compiler: Clang 23.1.7.

Each cell is the fastest of 11 batches of at least 25 ms; in brackets, how many times faster than scalar.

### Forces between the bodies

#### Newtonian gravity between N bodies (one evaluation)

| Bodies | scalar | eigen | highway | xsimd |
|---|---:|---:|---:|---:|
| 2 | 7.2 ns | 21.1 ns (0.34×) | 8.5 ns (0.85×) | 8.3 ns (0.87×) |
| 3 | 10.6 ns | 40.9 ns (0.26×) | 11.8 ns (0.90×) | 11.7 ns (0.90×) |
| 4 | 18.9 ns | 50.7 ns (0.37×) | 20.1 ns (0.94×) | 19.8 ns (0.96×) |
| 8 | 85.6 ns | 158.6 ns (0.54×) | 60.1 ns (1.42×) | 60.3 ns (1.42×) |
| 11 | 169.7 ns | 299.4 ns (0.57×) | 116.0 ns (1.46×) | 114.8 ns (1.48×) |
| 32 | 1.52 µs | 1.55 µs (0.98×) | 836.4 ns (1.81×) | 844.4 ns (1.80×) |
| 128 | 24.97 µs | 24.26 µs (1.03×) | 12.90 µs (1.94×) | 12.90 µs (1.94×) |
| 1024 | 1.62 ms | 1.82 ms (0.89×) | 807.10 µs (2.00×) | 807.93 µs (2.00×) |

#### Post-Newtonian correction between N bodies (one evaluation)

| Bodies | scalar | eigen | highway | xsimd |
|---|---:|---:|---:|---:|
| 2 | 12.8 ns | 64.2 ns (0.20×) | 16.5 ns (0.77×) | 16.2 ns (0.79×) |
| 3 | 33.9 ns | 118.8 ns (0.29×) | 34.5 ns (0.98×) | 34.3 ns (0.99×) |
| 4 | 65.2 ns | 158.1 ns (0.41×) | 66.2 ns (0.99×) | 60.8 ns (1.07×) |
| 8 | 289.0 ns | 443.5 ns (0.65×) | 202.2 ns (1.43×) | 194.0 ns (1.49×) |
| 11 | 569.3 ns | 799.4 ns (0.71×) | 380.1 ns (1.50×) | 364.5 ns (1.56×) |
| 32 | 5.07 µs | 5.09 µs (1.00×) | 2.76 µs (1.84×) | 2.75 µs (1.84×) |
| 128 | 82.97 µs | 74.22 µs (1.12×) | 43.52 µs (1.91×) | 42.93 µs (1.93×) |
| 1024 | 5.39 ms | 5.40 ms (1.00×) | 2.76 ms (1.95×) | 2.75 ms (1.96×) |

Largest difference from the scalar results: 7.9 rounding errors of the largest value (the sums are taken in another order; the tests allow 64).

### The field at points

#### Potential of 11 bodies, per point

| Points | scalar | eigen | highway | xsimd |
|---|---:|---:|---:|---:|
| 1000 | 7.7 ns | 11.5 ns (0.67×) | 6.9 ns (1.11×) | 6.9 ns (1.11×) |
| 100000 | 7.7 ns | 11.5 ns (0.67×) | 7.0 ns (1.11×) | 6.9 ns (1.12×) |

#### Gradient of 11 bodies, per point

| Points | scalar | eigen | highway | xsimd |
|---|---:|---:|---:|---:|
| 1000 | 9.5 ns | 17.6 ns (0.54×) | 10.4 ns (0.92×) | 10.4 ns (0.92×) |
| 100000 | 9.7 ns | 17.7 ns (0.55×) | 10.5 ns (0.92×) | 10.5 ns (0.93×) |

#### Tidal tensor of 11 bodies, per point

| Points | scalar | eigen | highway | xsimd |
|---|---:|---:|---:|---:|
| 1000 | 18.1 ns | 30.8 ns (0.59×) | 18.2 ns (0.99×) | 18.2 ns (0.99×) |
| 100000 | 20.4 ns | 33.0 ns (0.62×) | 19.7 ns (1.04×) | 19.4 ns (1.05×) |

Every kernel set gave the scalar results bit for bit.

### A whole step

#### One step of a scenario (Gauss-Legendre of order 8, post-Newtonian gravity)

| Scenario | scalar | eigen | highway | xsimd |
|---|---:|---:|---:|---:|
| earth-moon (2 bodies) | 2.21 µs | 4.32 µs (0.51×) | 2.34 µs (0.94×) | 2.33 µs (0.95×) |
| sun-earth-moon (3 bodies) | 3.27 µs | 6.76 µs (0.48×) | 3.37 µs (0.97×) | 3.35 µs (0.98×) |
| solar-system (11 bodies) | 26.83 µs | 37.81 µs (0.71×) | 19.13 µs (1.40×) | 18.82 µs (1.43×) |
<!-- stf_bench output ends -->

## Reading the numbers

**Many bodies.** A pair of bodies costs one square root and one division, and those set the
pace: the plain loop takes about 1.5 ns a pair, and the vector code 0.75 ns, two pairs in the
time of one. The plain loop cannot be vectorised by the compiler,
because the sum over the other bodies would have to be taken in another order, which changes
the result in the last bits, and a compiler may not do that unasked. A hand-written kernel may,
within the tolerance the tests set.

**Few bodies.** With two bodies each sum has one term, and a vector of two would hold the
body itself and the other. Below two vectors' worth of bodies (4 here) the Highway and xsimd
sets therefore hand the work to the plain loops; what is left of their disadvantage (1 to
4 ns a call) is the cost of getting there. From 8 bodies on the vectors win.

**Eigen.** Written as array expressions, every intermediate quantity (the differences, the
distances, the scale factors) is a pass over an array in memory, about ten passes for each
body where the hand-written vector code keeps everything in registers. For many bodies that
costs what the vectors gain; for few, setting up the arrays costs several times the
arithmetic. The Eigen kernels could be rewritten in blocks to avoid this, at which point they
would be `simd_kernels.inc` with Eigen's names for the same instructions.

**The field at points.** Each point is independent of the others, so no sum is reordered and
the compiler vectorises the plain loop itself: the object code of `scalar.cpp` has the same
vector square roots and divisions as the Highway code. The differences of a few per cent
either way between `scalar`, `highway` and `xsimd` are the compiler's choices, not the
libraries'. The application does not depend on these kernels for its speed: the fabric is
evaluated on the GPU, and the few points that the legends need are computed one at a time.
They serve whatever wants the field at many points on the CPU (`stf.spacetime` offers it).

**In the application.** Each frame the physics may take 2000 steps or 10 ms, whichever comes
first; a time warp that needs more runs slower than asked. With the Earth and Moon, or the
Sun, Earth and Moon, the 2000 steps come first with every kernel set but one (they take 4 to
7 ms; Eigen needs 9 ms for the first and runs out of time at 1500 steps with the second), so
the choice of kernels changes how much of a processor core is used and nothing that can be
seen. With the solar system the 10 ms run out first:

| Solar system, 10 ms of steps of 1 h | `scalar` | `eigen` (default) | `highway` |
|---|---:|---:|---:|
| steps in a frame | 373 | 264 | 523 |
| simulated time per second, at 60 frames a second | 2.6 years | 1.8 years | 3.6 years |

These follow from the table of whole steps. The application itself agrees with them: run
with a time warp far beyond its reach for 300 frames of 2000 steps each (`--scenario
solar-system --time-warp 1e11 --frames 300`, which sets the time limit aside), a frame took
57 ms with `scalar`, 79 ms with `eigen`, 43 ms with `highway` and 42 ms with `xsimd`: 2000
bare steps and the drawing of the frame. At ordinary time warps, with a dozen steps a frame,
the Performance panel reports several times the bare step (14 µs instead of 2 µs for the Earth
and Moon): the steps then come in short bursts on a processor that has been doing something
else. They are a few per cent of the frame either way.

## What each integration costs

| | Source fetched | Compiling its kernels (optimised), about | Machine code of its kernels | Besides |
|---|---:|---:|---:|---|
| `scalar` | none | 0.3 s | 4 kB | |
| `eigen` | none more (Eigen is the mathematics library anyway) | 2.0 s | 23 kB | |
| `highway` | 13 MB | 0.8 s | 12 kB | its library: 9 files, 6 s of processor time, 64 kB |
| `xsimd` | 4 MB (headers only) | 0.4 s | 5 kB | |

With both libraries the benchmark program grows from 381 kB to 426 kB.

Highway's kernels are compiled once for every instruction set the processor might have: two
here (`NEON`, `NEON_BF16`), more on x86 (from SSE2 to several kinds of AVX-512), so its
compile time and code size there will be a multiple of the above. That is the price of one
program that uses whatever the processor has.

## Debug builds

The same program in the `headless` preset (Debug, AddressSanitizer and UBSan), one step:

| | `scalar` | `eigen` (default) |
|---|---:|---:|
| earth-moon, unoptimised (`-O0`) | 97 µs | 1410 µs |
| earth-moon, `STF_OPTIMIZE_DEBUG` (`-O1`) | 10 µs | 31 µs |
| earth-moon, release, for comparison | 2.2 µs | 4.3 µs |
| solar-system, unoptimised (`-O0`) | 1.1 ms | 13.8 ms |
| solar-system, `STF_OPTIMIZE_DEBUG` (`-O1`) | 0.09 ms | 0.34 ms |
| solar-system, release, for comparison | 0.027 ms | 0.038 ms |

Unoptimised, each of Eigen's expressions is a chain of function calls instead of a few
instructions, which is why the application in a Debug build was a few hundred times slower in
physics than in release. `STF_OPTIMIZE_DEBUG` compiles the project's own code (not the
libraries) with `-O1` in Debug builds; the checks, the assertions and the stack traces stay.
The headless test suite then takes 16 s instead of 57 s. The `dev` and `headless` presets
turn it on; a debugger shows a little less at `-O1` (some variables are optimised away), and
`-DSTF_OPTIMIZE_DEBUG=OFF` gives the unoptimised build back.

## Not measured

- **x86-64.** There Highway chooses among SSE4, AVX2 (4 doubles) and AVX-512 (8 doubles) when
  the program runs, while xsimd and Eigen use SSE2 (2 doubles) unless the whole build is
  targeted at a newer processor, which makes the program refuse to run on older ones. This is
  where Highway and xsimd should differ, and where vectors could give more than twice. None
  of it has been run; the CI workflow runs this benchmark on its x86 machines, but the
  workflow itself has not run yet.
- **Other Arm processors**, and SVE.
- **More than one thread.** The kernels are single-threaded; nothing in the program runs the
  physics on several cores.
- **Fused multiply-add and fast-math**, which the project's rules exclude.
- **The efficiency cores**: the operating system chose where the benchmark ran.
