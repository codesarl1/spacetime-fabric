## What this changes

<!-- What the change does for someone using the program or the engine, and why. Link the issue it settles, if any. -->

## How it was tested

<!-- The presets built and tested, and the tests added. Say what could not be tested here (another OS, another GPU API). -->

- [ ] `ctest --preset dev` passes
- [ ] `ctest --preset dev-gpu` passes (if anything that draws changed)
- [ ] `ctest --preset headless-release` passes (if the physics changed)
- [ ] New behaviour has tests that fail without the change

## Checklist

- [ ] `cmake --build --preset dev --target format-check` passes
- [ ] New files start with the licence notice
- [ ] The README, `docs/` and `CHANGELOG.md` say what changed
