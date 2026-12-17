# Code style

How code in this repository is written. Layout (indentation, line length, braces, the order
of includes) is `.clang-format`'s business and is checked by CI; this file is about what a
formatter cannot check. When the code and this file disagree, say so in an issue: one of them
is wrong.

## Language

- **C++23**, with C++20 named modules for the project's own code. A C++23 library or language
  feature may be used only once it is exercised in `tests/portability/cxx23_subset.cpp`,
  which is built on every platform.
- **C11** for `include/stf/stf.h` and the C examples and tests: the C interface is usable
  from C, and from anything that loads a C library.
- No compiler extensions (`CMAKE_CXX_EXTENSIONS OFF`), no fast-math, and no implicit
  fused multiply-add (`-ffp-contract=off`): floating-point results must not depend on what the
  optimiser chose to do.

## Modules and files

| File | What it is |
|---|---|
| `<module>.cppm` | The module's primary interface unit, `export module stf.<module>;`: what other modules may use |
| `<part>.cppm` | A partition (`export module stf.<module>:<part>;`), exported through the primary unit, or internal (`module stf.<module>:<part>;`) and shared only by the module's own files |
| `<topic>.cpp` | An implementation unit, `module stf.<module>;` |
| `*.hpp` | Only where a header is needed: macros, code compiled per CPU target (Highway), the C interface's internals, test helpers |

- Third-party headers are included in the global module fragment (`module;` … before the
  module declaration), never after it. `import std;` is not used yet.
- A file holds one subject and is named after it. When a file passes about 500 lines, look for
  the subjects in it and give each its own file; a class whose members fill several files
  is declared in an internal partition (see `src/gfx_dawn/renderer.cppm`).
- Every file starts with the licence notice, then a comment of one to a few sentences that
  says what the file is for.
- Modules low in the [architecture](ARCHITECTURE.md) never import modules above them. The
  engine (`core` to `sim`, and `spacetime`) knows nothing of drawing, `view` and `control`
  nothing of any rendering library.

## Names

| What | How | Example |
|---|---|---|
| Types, concepts, enumerations | `PascalCase` | `SceneFrame`, `ShaderMath` |
| Functions, variables, enumerators, namespaces | `snake_case` | `render_scene`, `exact_geometry`, `stf::view` |
| Private data members | `snake_case_` | `adapter_info_` |
| Constants | `snake_case` | `max_picture_size` |
| Macros | `STF_UPPER_CASE`, and only where nothing else will do | `STF_HAS_AUTOMATION` |
| C interface | `stf_` and `snake_case`, `STF_` for its constants | `stf_simulation_step` |

Names say what a thing is in the words of the subject, spelled out: `semi_major_axis`, not
`sma`; `inverse_c2`, not `ic`. Short names are for what physics writes short (`gm`, `r`,
`v`, `c2`) and for loop indices.

## Numbers and units

- **SI units** throughout the engine: metres, seconds, kilograms (as GM, in m³/s²). Each
  quantity's unit is in its name or in the comment beside it (`[m]`, `[m/s]`, `[rad]`).
- `double` for everything physical. `float` only where the GPU is handed data, and the
  conversion is made in one visible place.
- Constants come from `stf.core`'s `constants`, each with its source. Never `G * M` when GM is
  known (GM is known to ten digits; G to five).
- Literal suffixes in upper case: `1.0F`, `10U`.

## Errors

- What can fail for reasons outside the program (a file, a GPU, user input, a message from
  another program) returns `std::expected<T, std::string>` or `std::optional<T>`, and the
  message says what went wrong in words a user understands.
- What can only fail because of a bug is checked with `assert` or, where a wrong value would
  pass silently, by throwing `std::logic_error` at start-up (as the command table checks its
  own schemas).
- Exceptions do not cross a module's interface, nor the C interface, where every function
  catches and reports through `stf_last_error()`.

## Memory and ownership

- No owning raw pointers and no `new`/`delete`: values, containers, `std::unique_ptr`. The one
  exception is the C interface, whose opaque handles are created with `new` and destroyed by
  the matching `stf_..._destroy` function.
- Views (`std::span`, `std::string_view`) for parameters that are only read.
- Data that the kernels go through is kept as structures of arrays (`Vec3Array`: x, y and z
  each contiguous).

## Interfaces

- `[[nodiscard]]` on functions whose result must be used.
- Structures are initialised with designated initialisers (`{.gm = gm, .radius = r}`), with
  every member named, so that a member added later cannot be left out silently (the build
  warns about missing ones).
- `const` wherever a value does not change, including locals.
- Default arguments only in declarations.

## Comments

- Comments are sentences and say **why**, or what something is in terms of the subject; the
  code already says what it does. A comment that would repeat the code is left out.
- Equations name their source (`Park et al. 2021, eq. 27`), and [PHYSICS.md](PHYSICS.md)
  lists every source in full.
- Documentation comments of an interface start with `///`. A member's comment goes on the line
  before it, or at the end of its line if it fits within 120 columns.
- English as in the rest of the project: British spelling (*colour*, *initialise*) in prose
  and names alike.
- No commented-out code, and no `TODO` without an issue number.

## Tests

- [Catch2](https://github.com/catchorg/Catch2) v3, one `test_<subject>.cpp` per subject under
  `tests/<module>/`, with helpers shared by several files in a `*_support.hpp` beside them.
- A test case's name is a sentence that states what is true: *steps through the C interface
  are the engine's steps*. Tags say what it needs: `[gpu]` draws, `[window]` opens a window,
  `[long]` takes minutes without optimisation.
- Expected values come from outside the code under test (see [CONTRIBUTING.md](../CONTRIBUTING.md)).
  Tolerances are stated and explained: *within 4 ulp, because the sum is reordered*.
- Floating-point comparisons that must be exact use `==` and say so; the others use
  `WithinRel`/`WithinAbs` with the reason for the bound.

## Tools

| What | How |
|---|---|
| Layout | `cmake --build --preset dev --target format` (`format-check` to check only) |
| Memory and undefined behaviour | the `dev` and `headless` presets build with AddressSanitizer and UBSan |
| Warnings | errors in the project's own code; dependencies are compiled with their own settings |
| Editor settings | `.editorconfig` (indentation, line endings, final newline) |
