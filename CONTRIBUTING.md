# Contributing to Shiori

These rules apply to every change, from humans and AI agents alike. Read this file before contributing.

## Rule 1 - Always compile and test before pushing

Never push code that has not been built and tested locally. CI is a second check,
not a substitute.

Before every `git push` that touches code, build and test on Linux in Podman with
warnings as errors (run from the root of this repo, in PowerShell):

```powershell
podman build -t shiori-dev -f Containerfile .
podman run --rm -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash -c "cmake -S . -B /tmp/build-linux -G Ninja -DSHIORI_WARNINGS_AS_ERRORS=ON && cmake --build /tmp/build-linux && ctest --test-dir /tmp/build-linux --output-on-failure"
```

- All tests must pass and the build must have **zero warnings**. If either fails, do not push.
- If you test against a local checkout of the upstream repo (Irodori), add the
  `-DFETCHCONTENT_SOURCE_DIR_IRODORI=...` flag from [docs/development.md](docs/development.md).
- If you changed platform-specific code or CMake logic, also build that platform.
  Native is best; if the toolchain is missing, at least cross-compile. State in the
  commit message which platforms were **not** run.
- If you changed anything that needs a real terminal, run the `integration` tests too
  (`ctest -L integration`).
- If you touched the parser, the sanitizer, the wrapper or any limit, also run the
  sanitizer build and the fuzz smoke test described in
  [docs/development.md](docs/development.md#standalone-mode).
- Docs-only changes do not need a build, but tables, links and code fences must stay valid.
- Until `CMakeLists.txt` exists in this repo, there is nothing to build; the rule starts
  applying with the first code.

## Rule 2 - At least 5 unit tests per feature

Every feature ships with **at least 5 unit tests in the same commit**.

- **Feature** = a public API function or group of functions, a Markdown construct the
  renderer starts to support, an option or flag, a milestone deliverable, or any
  user-visible behavior change.
- **Test** = a separate, named test case that checks something different. Five asserts
  inside one test case count as one test.
- Unit tests carry the CTest label `unit`: fast, deterministic, no real terminal and no
  network. Shiori has no fakes (its only upstream, Irodori, is pure, so unit tests link
  the real one; see [docs/development.md](docs/development.md#standalone-mode)).
  `integration` tests are welcome but do **not** count toward the 5.
- Cover a sensible mix, not five copies of the happy path:
  1. normal use,
  2. a boundary or edge case (empty, zero, maximum, exact size, width 1, nesting at the limit),
  3. invalid input or an error path (`NULL`, bad arguments, malformed Markdown, control characters),
  4. repeated calls or lifecycle/state (call twice, size query then render, reset),
  5. at least one more case specific to the feature (for example a different color level,
     a CJK / combining-mark case, or an ordering case).
- Rendering features also need **golden tests at each color level** (none / 16 / 256 /
  truecolor), as described in [docs/milestones.md](docs/milestones.md).
- **Bug fixes** add at least one regression test that fails without the fix. A regression
  test does not replace the 5 tests required for a new feature.
- A milestone checkbox in `docs/milestones.md` may only be ticked once its feature has its 5
  tests and they pass.

## Rule 3 - Keep the repo free of editor / agent folders

Do not commit a `.cursor` folder (or any other editor or agent configuration folder). The
rules for contributors live in this file and in `docs/`.

## Before you open a PR or push

- [ ] Build is warning-free and `ctest` passes locally (Rule 1)
- [ ] New feature has at least 5 unit tests (Rule 2)
- [ ] `CHANGELOG.md` updated under `## [Unreleased]`
- [ ] Docs changed if the public API or behavior changed (`docs/contract.md`, `docs/development.md`)
- [ ] No `.cursor` folder (or other editor / agent folder) is part of the change (Rule 3)
- [ ] Commit message lists any platform or test tier that was **not** run
