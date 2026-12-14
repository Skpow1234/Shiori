# Shiori - Tech stack

## Tech stack

| Choice | Recommendation |
|--------|----------------|
| Language | **C17** |
| Build | CMake target `shiori` (static), exported as `Shiori::shiori`; no `CMakeLists.txt` yet |
| Containers | Podman (Linux gcc image via `Containerfile`); see [development.md](development.md) |
| Platforms | Linux (gcc) in the container; native Windows with gcc (MinGW-w64) and MSVC; no OS APIs are needed (pure text in, text out) |
| Test | Golden strings at each color level, per-construct cases, property tests (every output line fits the width), spec-example conformance metric, fixed-seed fuzz smoke test (all `unit`, no tty) |
| Fuzzing | Own deterministic mutation fuzzer in `tests/` (fixed seed, runs in CTest, longer runs by environment variable), plus an ASan / UBSan build; works with the gcc image (no clang requirement) |
| Deps | **Irodori** only, fetched by git tag via CMake `FetchContent` (see [relations.md](relations.md#requires) and [development.md](development.md)); no Markdown, HTML or Unicode library |
| Data | Small tables you own: Unicode whitespace / punctuation classes needed by emphasis flanking rules (width tables stay in Irodori); watch binary size |
| Sanitizers | `-fsanitize=address,undefined` build passed through `CMAKE_C_FLAGS` (see [development.md](development.md)) |
