# Shiori - Local development

How to build, test and run Shiori locally. The library through M1 (v0.2.0) is implemented: the commands
below build it, run its tests and try the example. See [architecture.md](architecture.md) for
the layout.

CMake options (all `OFF`/`ON` as shown by default when Shiori is the top-level project):

| Option | Default | Effect |
|--------|---------|--------|
| `SHIORI_WARNINGS_AS_ERRORS` | OFF | Treat warnings as errors (`-Werror` / `/WX`); CI turns it on |
| `SHIORI_BUILD_TESTS` | ON (top level) | Build the unit tests (CTest label `unit`) |
| `SHIORI_BUILD_EXAMPLES` | ON (top level) | Build `examples/render_file` |
| `SHIORI_BUILD_FUZZ` | OFF | Build the opt-in mutation fuzzer (CTest label `fuzz`) |

## Quick start (this repo only)

Clone only this repo. Dependencies are fetched automatically (see
[Dependencies](#dependencies)); no sibling checkout is needed.

```powershell
git clone https://github.com/Skpow1234/Shiori.git
cd Shiori
```

Native Windows with gcc (MinGW-w64) - see [Native Windows](#native-windows-gcc--msvc):

```powershell
cmake -S . -B build-win -G "MinGW Makefiles"
cmake --build build-win
ctest --test-dir build-win -L unit --output-on-failure
```

Native Windows with MSVC (from "Developer PowerShell for VS"):

```powershell
cmake -S . -B build-msvc
cmake --build build-msvc --config Debug
ctest --test-dir build-msvc -C Debug -L unit --output-on-failure
```

Podman (Linux, gcc):

```powershell
podman build -t shiori-dev -f Containerfile .
podman run --rm -it -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash

# inside the container
cmake -S . -B /tmp/build-linux -G Ninja -DSHIORI_WARNINGS_AS_ERRORS=ON
cmake --build /tmp/build-linux
ctest --test-dir /tmp/build-linux -L unit --output-on-failure
```

Use a separate build folder per environment (`build-win`, `build-linux`, `build-msvc`) so
CMake caches do not clash. Inside the container the build directory lives in `/tmp`, which
keeps root-owned build files out of the mounted repo.

---

## Dependencies

The authoritative list (kind, minimum version, what it is used for) is in
[relations.md](relations.md#requires). Shiori requires Irodori, `hard` and linked in `core`.

It is resolved with CMake `FetchContent` by git **tag**, declared in `cmake/Dependencies.cmake`
with one CACHE variable per dependency (`IRODORI_TAG`):

```cmake
# cmake/Dependencies.cmake
include(FetchContent)
set(IRODORI_TAG "v0.3.0" CACHE STRING "Irodori git tag to fetch (use a vX.Y.Z tag once released)")
FetchContent_Declare(irodori
  GIT_REPOSITORY https://github.com/Skpow1234/Irodori.git
  GIT_TAG        ${IRODORI_TAG})
FetchContent_MakeAvailable(irodori)   # provides Irodori::irodori
```

- **Which tag:** the default pin is Irodori v0.3.0, the repo-wide minimum (join / stack, needed
  by tables in M2). M0 itself would also work with v0.2.0; see the decision in
  [contract.md](contract.md#decisions).
- **Pin rule:** the default is always an exact `vX.Y.Z` tag, never a branch.
- **Optional dependencies:** there are none. If added, each would be a separate optional target
  behind `SHIORI_WITH_<DEP>` (default OFF) and fetched only when ON; the core never requires them.
- Kuchi, Chakai and every other Foundation package are **not** dependencies; there is no Markdown
  or Unicode library either.

---

## Working on several repos at once

Use this only when you change Irodori and Shiori together. Override the fetched dependency with
a local checkout using CMake's built-in flag, no custom code:

```powershell
# native (repos checked out in a folder you choose)
cmake -S . -B build-win -G "MinGW Makefiles" `
  -DFETCHCONTENT_SOURCE_DIR_IRODORI=/path/to/Irodori
```

Inside Podman, mount the folder that contains the checkouts and point at `/work/<Name>`:

```powershell
podman run --rm -it -v "$((Resolve-Path ..).Path):/work" -w /work/Shiori shiori-dev bash

# inside the container
cmake -S . -B /tmp/build-linux -G Ninja -DFETCHCONTENT_SOURCE_DIR_IRODORI=/work/Irodori
```

Offline: add `-DFETCHCONTENT_FULLY_DISCONNECTED=ON` together with the override.

Keep personal overrides in `CMakeUserPresets.json` (gitignored):

```json
{
  "version": 3,
  "configurePresets": [
    {
      "name": "local-dev",
      "inherits": "default",
      "cacheVariables": {
        "FETCHCONTENT_SOURCE_DIR_IRODORI": "/path/to/Irodori"
      }
    }
  ]
}
```

(`inherits` assumes a preset named `default` in a future `CMakePresets.json`; drop that line if
none exists.)

**Release flow:** tag Irodori first -> bump `IRODORI_TAG` here -> run `ctest -L unit` (and
`-L integration` if any exist) -> in the release change bump `project(VERSION)` and
`SHIORI_VERSION_*` together and turn `## [Unreleased]` in the changelog into the version section
-> tag Shiori. Consumers then bump their own `SHIORI_TAG`.

The `Foundation/` folder is only a local convenience for working on several repos at once.
Nothing in this repo requires it.

---

## Standalone mode

After cloning only this repo and running cmake, `ctest -L unit` passes. Upstream **headers** come
from the pinned Irodori tag; Irodori is pure (no I/O, no runtime), so the unit tests link the
**real** Irodori and no fake is needed.

| CTest label | What it covers | Needs |
|-------------|----------------|-------|
| `unit` | M0 and M1 (implemented, 16 executables): `api_cases`, `sanitize_cases`, `paragraph_cases`, `heading_cases`, `inline_cases`, `wrap_cases`, `theme_cases`, `list_cases`, `quote_cases`, `code_cases`, `rule_cases`, `link_cases` (inline links, autolinks, images, OSC 8, link list, limits, hostile targets), `doc_cases` (structure API: lines, outline, link table, ownership, limits), `golden_render` (none / 16 / 256 / truecolor, every element, line offsets checked against the rendered text), `hostile_cases` (table-driven hostile corpus, limits, pathological inputs, with and without `SHIORI_OSC8` / `SHIORI_LINK_LIST`) and `mem_cases` (allocation-failure injection, including `shiori_doc_open`). Planned: table, strikethrough, task-list, theme and highlight-hook cases and the conformance run (M2); the rest of M3 | No terminal, no network at run time; real Irodori (fetched) |
| `fuzz` | Opt-in (`-DSHIORI_BUILD_FUZZ=ON`): deterministic mutation fuzzer over the render path with the output validator (`tests/check_output.h`: only SGR escapes, valid UTF-8, no control / bidi characters, lines self-contained and within the width) | Same as `unit` |
| `integration` | None planned. There is no upstream behavior to integrate with. A manual check of `examples/render_file.c` in a real terminal is not a CTest test | - |

```powershell
ctest --test-dir /tmp/build-linux -L unit --output-on-failure
```

**Sanitizers (recommended after touching the parser, sanitizer or wrapper):** there is no CMake
option; pass the flags through `CMAKE_C_FLAGS` in the container. The exact-size-buffer and fuzz
tests are written to make ASan report any over-read or overflow.

```powershell
podman run --rm -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash -c "cmake -S . -B /tmp/b-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSHIORI_WARNINGS_AS_ERRORS=ON -DSHIORI_BUILD_FUZZ=ON -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer' && cmake --build /tmp/b-asan && ctest --test-dir /tmp/b-asan --output-on-failure"
```

The hostile-input set is slow under sanitizers (about two minutes); that is expected.

**Fuzz runs:** `shiori_fuzz` (label `fuzz`, built only with `-DSHIORI_BUILD_FUZZ=ON`) is
deterministic: a fixed seed and a small iteration count by default. Longer runs use environment
variables on the sanitizer build, then run the binary directly:

```powershell
podman run --rm -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash -c "cmake -S . -B /tmp/b-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSHIORI_BUILD_FUZZ=ON -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-sanitize-recover=all' >/dev/null && cmake --build /tmp/b-asan && SHIORI_FUZZ_ITERATIONS=200000 SHIORI_FUZZ_SEED=7 /tmp/b-asan/shiori_fuzz"
```

A failing run prints the iteration number and the validator's reason; running again with the
same `SHIORI_FUZZ_SEED` and `SHIORI_FUZZ_ITERATIONS` reproduces it exactly.

**Try the example:** `render_file FILE|- [WIDTH] [none|16|256|true] [osc8,list]` reads a Markdown
file (or stdin) and prints the rendering (the last argument turns on `SHIORI_OSC8` and / or
`SHIORI_LINK_LIST`):

```powershell
podman run --rm -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash -c "cmake -S . -B /tmp/b -G Ninja >/dev/null && cmake --build /tmp/b --target render_file >/dev/null && printf '# Title\n\nSome *emphasis*, **strong**, a [link](http://x.y) and words that wrap.\n\n- one\n  - two\n\n> quote\n' | /tmp/b/render_file - 24 16 list"
```

**Fakes:** none. There is no upstream behavior to replace, so `tests/fakes/` does not exist.
(`mem_cases` replaces Shiori's own allocation functions at link time to inject failures; that
is a test seam, not a fake of upstream behavior.)

| Fake | Replaces upstream behavior | Minimal subset | Path |
|------|----------------------------|----------------|------|
| none | - | - | - |

**What cannot run in a container:** nothing required. Only the visual check of the manual demo
(`examples/render_file.c`) benefits from a real terminal, and native Windows / MSVC builds are
checked on Windows (the CI job is the first MSVC build).

What Shiori offers downstream (informational): golden outputs and the output validator ("only
these escape sequences appear") are plain data / small test helpers that a consumer could reuse in
its own tests.

---

## Podman

Run from the root of this repo in PowerShell. Mount the parent folder only if you want the
local-override flags above; otherwise mounting just this repo is enough (Irodori is then fetched
by tag, which needs network access in the container).

```powershell
# one-time: build the image
podman build -t shiori-dev -f Containerfile .

# start a shell in the container (repo mounted)
podman run --rm -it -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash

# inside the container
cmake -S . -B /tmp/build-linux -G Ninja -DSHIORI_WARNINGS_AS_ERRORS=ON
cmake --build /tmp/build-linux
ctest --test-dir /tmp/build-linux -L unit --output-on-failure
```

If the mount is empty, run `podman machine start` first and make sure the repo is under a
folder shared with the Podman machine (`C:\Users\...` by default).

The image has gcc, cmake, ninja and gdb. `-it` is only needed for an interactive shell; the
one-shot `podman run ... bash -c "..."` form in `CONTRIBUTING.md` needs no tty.

---

## Native Windows (gcc / MSVC)

Install a gcc toolchain (WinLibs build of MinGW-w64):

- Download: <https://winlibs.com/> (pick a UCRT, POSIX threads build)
- Or with winget: `winget install BrechtSanders.WinLibs.POSIX.UCRT`
- Alternative: MSYS2, <https://www.msys2.org/>

Open a new terminal so `gcc` is on `PATH`, then:

```powershell
gcc --version
cmake -S . -B build-win -G "MinGW Makefiles"
cmake --build build-win
ctest --test-dir build-win -L unit --output-on-failure
```

MSVC is also supported (see [tech-stack.md](tech-stack.md)); use the "Developer PowerShell for VS"
and `cmake -S . -B build-msvc`. Shiori uses no OS APIs, so the code paths are the same on every
platform; the Windows-specific points are the C runtime (no POSIX-only functions in the library
or tests) and the console used to look at the demo: for ANSI output in an older console, the
caller (not Shiori) must enable virtual terminal processing.
