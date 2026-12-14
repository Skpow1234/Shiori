# Shiori - Local development

How to build, test and run Shiori locally. **There is no `CMakeLists.txt` yet** (this repo is a
documentation baseline), so the commands below describe the planned workflow and will start
working with M0; see [architecture.md](architecture.md) for the planned layout.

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
(planned file), with one CACHE variable per dependency (`IRODORI_TAG`):

```cmake
# cmake/Dependencies.cmake
include(FetchContent)
set(IRODORI_TAG "v0.3.0" CACHE STRING "Irodori git tag to fetch (use a vX.Y.Z tag once released)")
FetchContent_Declare(irodori
  GIT_REPOSITORY https://github.com/Skpow1234/Irodori.git
  GIT_TAG        ${IRODORI_TAG})
FetchContent_MakeAvailable(irodori)   # provides Irodori::irodori
```

- **Which tag:** the repo-wide minimum is Irodori v0.3.0 (join / stack, needed by tables in M2).
  M0 and M1 only need v0.2.0; the default pin for those builds (v0.2.0 or v0.3.0) is an open
  item in [contract.md](contract.md#open-items).
- **Bootstrap rule:** until the pinned tag of a dependency exists, the default pin is `main`.
  This is temporary; switch the default to the tag as soon as it exists.
- **Optional dependencies:** there are none. If added, each would be a separate optional target
  behind `SHIORI_WITH_<DEP>` (default OFF) and fetched only when ON; the core never requires them.
- Kuchi, Chakai and every other Foundation package are **not** dependencies; there is no Markdown
  or Unicode library either.

---

## Working on several repos at once

Use this only when you change Irodori and Shiori together. Override the fetched dependency with
a local checkout using CMake's built-in flag, no custom code:

```powershell
# native (repos checked out side by side)
cmake -S . -B build-win -G "MinGW Makefiles" `
  -DFETCHCONTENT_SOURCE_DIR_IRODORI=../Irodori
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
        "FETCHCONTENT_SOURCE_DIR_IRODORI": "../Irodori"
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
| `unit` | Planned: sanitizer, paragraph, inline, heading and wrap cases and goldens at each color level (M0); list, quote, code, rule, link and document-structure cases (M1); table, strikethrough, task-list, theme and highlight-hook cases and the conformance run (M2); limits cases, linear-time scaling tests and the fixed-seed fuzz smoke test with the output validator (M3) | No terminal, no network at run time; real Irodori (fetched) |
| `integration` | None planned. There is no upstream behavior to integrate with. A manual check of `examples/render_file.c` in a real terminal is not a CTest test | - |

```powershell
ctest --test-dir /tmp/build-linux -L unit --output-on-failure
```

**Sanitizers (recommended after touching the parser, sanitizer or wrapper):** there is no CMake
option; pass the flags through `CMAKE_C_FLAGS` in the container. The exact-size-buffer and fuzz
tests are written to make ASan report any over-read or overflow.

```powershell
podman run --rm -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash -c "cmake -S . -B /tmp/b-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSHIORI_WARNINGS_AS_ERRORS=ON -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer' && cmake --build /tmp/b-asan && ctest --test-dir /tmp/b-asan --output-on-failure"
```

**Fuzz runs:** the CTest fuzz test uses a fixed seed and a small iteration count so it stays fast
and deterministic. Longer runs are planned through an environment variable (name to be fixed in
M3, for example `SHIORI_FUZZ_ITERATIONS`) on the sanitizer build.

**Fakes:** none. There is no upstream behavior to replace, so `tests/fakes/` does not exist.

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
