# Changelog

All notable changes to this project are documented here, in the style of
[Keep a Changelog](https://keepachangelog.com/). Versions follow the scheme in
[docs/contract.md](docs/contract.md).

## [Unreleased]

## [0.1.0] - 2026-12-14

First implementation (milestone M0). Experimental: nothing is stable before v1.0.0.

### Added

- Public header `shiori/shiori.h`: `SHIORI_VERSION_*`, limit constants, `shiori_status`,
  `shiori_element`, `ShioriTheme`, `ShioriOptions`, `shiori_theme_default`,
  `shiori_theme_plain`, `shiori_options_default` and `shiori_render` (size query,
  all-or-nothing, caller-owned buffer).
- Markdown subset: paragraphs, ATX and setext headings, emphasis and strong (`*` and `_` with
  the CommonMark flanking rules), code spans, hard and soft breaks, backslash escapes. Other
  constructs are shown as literal text.
- Word wrap to `width` with `irodori_width`: CJK, combining marks and emoji sequences are never
  split; words wider than the line are split losslessly; every output line is self-contained
  (styles closed at the line end and reopened on the next).
- Default and plain themes; color degrade to none / 16 / 256 / truecolor through Irodori.
- Sanitizer: invalid UTF-8, ESC, C0, DEL and C1 controls become U+FFFD; bidi controls and a
  leading BOM are removed; CR / CRLF are normalized; tabs expand to multiples of 4 columns.
  Input text can never produce an escape sequence in the output.
- Limits with defined errors: input 1 MiB, 100000 lines, output 16 MiB, width 2..4096,
  emphasis nesting depth 32 (degrades to literal delimiters), backtick runs up to 64.
- CMake build: static library `shiori` / `Shiori::shiori`, Irodori v0.3.0 fetched by tag
  (`IRODORI_TAG`), options `SHIORI_WARNINGS_AS_ERRORS`, `SHIORI_BUILD_TESTS`,
  `SHIORI_BUILD_EXAMPLES`, `SHIORI_BUILD_FUZZ`; install and export when top-level.
- `examples/render_file.c`: render a file or stdin at a given width and color level.
- 130 unit tests in 10 CTest executables (label `unit`), including goldens at every color
  level, a table-driven hostile-input corpus and allocation-failure injection; an opt-in
  deterministic mutation fuzzer (`SHIORI_BUILD_FUZZ`, label `fuzz`).
- GitHub Actions workflow: Linux gcc 15 (`-Werror`), Linux ASan + UBSan with the fuzzer, and
  Windows MSVC.
- Decisions recorded in `docs/contract.md` (memory model, widths, limits, Unicode classes,
  splitting of long words, line terminator, tabs, breaks, raw HTML, format characters).

### Verified

- Linux gcc 15 in Podman: Debug and Release with `-Werror`, ASan + UBSan, 600000 fuzz
  iterations; native Windows MinGW-w64 gcc with `-Werror`. The MSVC build and the workflow have
  not been run yet.
- Conformance with the CommonMark spec examples is not measured yet (planned for M2).
