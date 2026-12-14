# Changelog

All notable changes to this project are documented here, in the style of
[Keep a Changelog](https://keepachangelog.com/). Versions follow the scheme in
[docs/contract.md](docs/contract.md).

## [Unreleased]

## [0.2.0] - 2026-12-14

Milestone M1: blocks, links and the structure API. Experimental: nothing is stable before v1.0.0.

### Added

- Lists: unordered (bullets cycle by nesting level), ordered (numbers right-aligned), nested,
  tight and loose, with hanging indents.
- Block quotes (nested) with a quote bar and hanging indent; lazy continuation lines.
- Fenced (backtick and tilde) and indented code blocks; the info string is kept in the block record
  (not displayed; it is for the M2 highlight hook); code lines are never re-wrapped (long lines are folded at the width, losslessly).
- Horizontal rules, sized to the available width.
- Links: inline links, autolinks, images shown as alt text. Optional OSC 8 hyperlinks
  (`SHIORI_OSC8`) with a scheme allowlist (`http`, `https`, `mailto`) and percent-encoding of the
  target; optional link list mode (`SHIORI_LINK_LIST`) appending ` (target)` after the link text.
  Link targets and text never carry raw escape or control sequences into the output.
- Structure API (`ShioriDoc`): `shiori_doc_open`, `shiori_doc_close`, `shiori_doc_text`,
  `shiori_doc_line_count`, `shiori_doc_line`, `shiori_doc_heading_count`, `shiori_doc_heading`,
  `shiori_doc_link_count`, `shiori_doc_link`. Rendered lines as an array, heading outline with
  line index and level, link table with text, target and line index. The document owns all its
  data; no global state.
- Six new theme elements (code block, quote, list marker, rule, link, link URL) in the default
  and plain themes.
- Limits with defined errors: block nesting depth 16 (deeper is literal text), link destination
  2048 bytes (longer is literal text), 1000000 block records, 20000 headings and 20000 links per
  document (`SHIORI_ERR_TOO_LONG`).
- Hostile-input and fuzz coverage extended to every M1 construct, including pathological nesting
  (linear time) and both flags.
- 99 new unit tests (229 in 16 CTest executables in total), goldens for every new element at
  each color level, outline line offsets checked against the rendered text.
- Decisions recorded in `docs/contract.md`: document memory model, link and URL limits, OSC 8
  policy, reference-style links (not in M1), block depth cap.

### Changed

- Lists, block quotes, fenced and indented code, horizontal rules, links and images are no longer
  shown as literal text: they are parsed and rendered. A line indented by four or more spaces
  after a blank line is now a code block.
- `ShioriOptions.flags` accepts `SHIORI_OSC8` and `SHIORI_LINK_LIST`; any other bit is still
  `SHIORI_ERR_INVALID`.
- Version macros and the CMake project version are 0.2.0.

### Verified

- Linux gcc 15 in Podman with the real Irodori v0.3.0: Debug and Release (`-D_FORTIFY_SOURCE=2
  -O2`) with `-Werror`, ASan + UBSan with the fuzzer (400000 extra iterations); native Windows
  MinGW-w64 gcc with `-Werror`. The MSVC build and the workflow have not
  been run yet.
- Conformance with the CommonMark spec examples is not measured yet (planned for M2).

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
