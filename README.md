# Shiori

**栞** — *bookmark*  
Markdown-to-terminal rendering library for the Chakai Stack. C17 static library.

Requires: Irodori >= v0.3.0 (M0 and M1 alone: >= v0.2.0).

**Status: v0.2.0 (M1), experimental.** `shiori_render` turns a Markdown subset (paragraphs, ATX and
setext headings, emphasis, strong, code spans, breaks, escapes, lists, block quotes, fenced and
indented code blocks, thematic breaks, links, autolinks and images as alt text) into styled,
width-correct, wrapped terminal text (an ANSI string written to a caller buffer). Optional
OSC 8 hyperlinks (`SHIORI_OSC8`, strict scheme allowlist) and a link list mode
(`SHIORI_LINK_LIST`). The document-structure API (`shiori_doc_open` and friends) returns the
rendered lines, the heading outline with line indexes and the link table, so a reader
application can scroll and jump. Tables, strikethrough, task lists, themes and the highlight
hook come in M2 and are shown as literal text for now. Untrusted Markdown never injects
terminal escapes (see [docs/security.md](docs/security.md); API contract:
[docs/contract.md](docs/contract.md)).

## Documentation

All project documentation lives in [`docs/`](docs/).

| Doc | What it covers |
|-----|----------------|
| [docs/overview.md](docs/overview.md) | What the project is, in/out of scope, summary |
| [docs/architecture.md](docs/architecture.md) | Suggested layout, pipeline, API sketch, best approaches, tradeoffs |
| [docs/contract.md](docs/contract.md) | Public headers, versioning, API stability, decisions and open items |
| [docs/relations.md](docs/relations.md) | Requires table, place in the stack and relation to other packages |
| [docs/tech-stack.md](docs/tech-stack.md) | Language (C17), build, platform and library choices |
| [docs/milestones.md](docs/milestones.md) | Milestones M0-M3 and success metrics |
| [docs/roadmap.md](docs/roadmap.md) | Backlog of features beyond M3 (not a commitment) |
| [docs/security.md](docs/security.md) | Threat model for untrusted Markdown, sanitization and limits |
| [docs/development.md](docs/development.md) | Build, test and run locally (Podman and native gcc), dependency override, standalone mode |

## Root files

- `CHANGELOG.md` - release notes
- `Containerfile` - Linux gcc build/test image (Podman or Docker)
- `CONTRIBUTING.md` - rules: compile and test before pushing; at least 5 unit tests per feature (read it before contributing)
- `.gitignore` - build directories and local CMake presets
- `CMakeLists.txt`, `cmake/`, `include/shiori/`, `src/`, `tests/`, `examples/` - the library, its tests and the demo
- `.github/workflows/ci.yml` - CI (Linux gcc, sanitizers, Windows MSVC)

## How to reference these docs

- **Inside this repo:** use relative links, e.g. `[architecture](docs/architecture.md)` from the root, or `[relations](relations.md)` between docs.
- **To a section:** append the heading anchor, e.g. `docs/milestones.md#milestones`.
- **From another project:** use plain text `Shiori/docs/<doc>.md` or the GitHub URL `https://github.com/Skpow1234/Shiori/blob/main/docs/<doc>.md`. The repos are independent; the sibling-folder layout (`Foundation/`) is only a local convenience.
- **In chat or commits:** use the short form `Shiori/docs/<doc>.md` (for example `Shiori/docs/tech-stack.md`).

## Tech stack at a glance

C17. See [docs/tech-stack.md](docs/tech-stack.md) for details.

## Quick start

Clone this repo only; Irodori v0.3.0 is fetched by CMake. Build and test in Podman (Linux, gcc 15):

```powershell
podman build -t shiori-dev -f Containerfile .
podman run --rm -v "${PWD}:/work/Shiori" -w /work/Shiori shiori-dev bash -c "cmake -S . -B /tmp/b -G Ninja -DSHIORI_WARNINGS_AS_ERRORS=ON && cmake --build /tmp/b && ctest --test-dir /tmp/b --output-on-failure"
```

Use it from CMake:

```cmake
include(FetchContent)
FetchContent_Declare(shiori GIT_REPOSITORY https://github.com/Skpow1234/Shiori.git GIT_TAG v0.2.0)
FetchContent_MakeAvailable(shiori)
target_link_libraries(app PRIVATE Shiori::shiori)
```

```c
#include "shiori/shiori.h"

#include <stdio.h>
#include <string.h>

const char *md = "# Title\n\nSome *emphasis* and **strong** text.";
ShioriOptions o = shiori_options_default();
char out[4096];

o.width = 60;
int n = shiori_render(out, sizeof out, md, strlen(md), &o);
if (n >= 0) { puts(out); } /* n < 0: a shiori_status error; out[0] is '\0' */
```

Structure for a viewer (outline, link table, lines; see [docs/contract.md](docs/contract.md#document-structure-for-readers)
for the ownership rules):

```c
ShioriDoc *doc = NULL;

if (shiori_doc_open(&doc, md, strlen(md), &o) == 0) {
    size_t i;

    for (i = 0; i < shiori_doc_heading_count(doc); i++) {
        const ShioriHeading *h = shiori_doc_heading(doc, i); /* level, line, text */
        printf("%*s%s (line %zu)\n", (h->level - 1) * 2, "", h->text, h->line);
    }
    for (i = 0; i < shiori_doc_line_count(doc); i++) {
        size_t len;
        const char *line = shiori_doc_line(doc, i, &len);     /* not NUL-terminated */
        fwrite(line, 1, len, stdout);
        fputc('\n', stdout);
    }
    shiori_doc_close(doc);                                    /* frees everything above */
}
```

Try the demo (`render_file FILE|- [WIDTH] [none|16|256|true] [osc8,list]`) and the other commands (native Windows,
sanitizers, fuzzing): [docs/development.md](docs/development.md).
