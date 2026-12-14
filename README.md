# Shiori

**栞** — *bookmark*  
Markdown-to-terminal rendering library for the Chakai Stack. C17 static library.

Requires: Irodori >= v0.3.0 (M0 and M1 alone: >= v0.2.0).

Provides (planned, nothing is implemented yet): `shiori_render` turns a Markdown subset
into styled, width-correct, wrapped terminal text (an ANSI string written to a caller
buffer), and a document-structure API (heading outline, link table, rendered line
offsets) lets a reader application scroll and jump. Untrusted Markdown never injects
terminal escapes (see [docs/security.md](docs/security.md); API sketch:
[docs/contract.md](docs/contract.md)).

## Documentation

All project documentation lives in [`docs/`](docs/).

| Doc | What it covers |
|-----|----------------|
| [docs/overview.md](docs/overview.md) | What the project is, in/out of scope, summary |
| [docs/architecture.md](docs/architecture.md) | Suggested layout, pipeline, API sketch, best approaches, tradeoffs |
| [docs/contract.md](docs/contract.md) | Public headers, versioning, API stability (sketch, not implemented) |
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

There is no `CMakeLists.txt` and no code yet: this repo currently holds the documentation baseline only.

## How to reference these docs

- **Inside this repo:** use relative links, e.g. `[architecture](docs/architecture.md)` from the root, or `[relations](relations.md)` between docs.
- **To a section:** append the heading anchor, e.g. `docs/milestones.md#milestones`.
- **From another project:** use plain text `Shiori/docs/<doc>.md` or the GitHub URL `https://github.com/Skpow1234/Shiori/blob/main/docs/<doc>.md`. The repos are independent; the sibling-folder layout (`Foundation/`) is only a local convenience.
- **In chat or commits:** use the short form `Shiori/docs/<doc>.md` (for example `Shiori/docs/tech-stack.md`).

## Tech stack at a glance

C17. See [docs/tech-stack.md](docs/tech-stack.md) for details.

Build and run (once code exists): [docs/development.md](docs/development.md) (Podman `Containerfile` included).
