# Shiori - Milestones

## Milestones

| Milestone | Release tag | Requires (upstream) |
|-----------|-------------|---------------------|
| M0 — Paragraphs, emphasis, headings, wrap | v0.1.0 | Irodori >= v0.2.0 |
| M1 — Blocks, links, structure API | v0.2.0 | Irodori >= v0.2.0 |
| M2 — GFM, themes, highlight hook | v0.3.0 | Irodori >= v0.3.0 |
| M3 — Hardening | v0.4.0 | Irodori >= v0.3.0 |

v1.0.0 = success metrics met and contract declared stable (see [contract.md](contract.md)).

M0 and M1 are implemented and ticked below; M2 and later are unchecked: nothing of them is implemented. A box may only be ticked once its
feature has its 5 unit tests and they pass (see `CONTRIBUTING.md`).

### M0 — Paragraphs, emphasis, headings, wrap (release: v0.1.0)
**Goal:** Render paragraphs with emphasis, strong, code spans and headings into wrapped, styled, sanitized terminal text.

**Deliverables:**
- [x] Public header `shiori/shiori.h`: version macros, error codes, `ShioriOptions`, `shiori_render` (size query, all-or-nothing, caller buffer)
- [x] Sanitizer: invalid UTF-8, control characters, ESC / C1 / bidi controls neutralized before parsing
- [x] Block pass: paragraphs, ATX and setext headings, blank-line handling
- [x] Inline pass: emphasis, strong, code spans, hard and soft breaks, backslash escapes
- [x] Word wrap to `width` using `irodori_width` (CJK, combining marks, words wider than the line)
- [x] Default theme (one `IrodoriStyle` per element) and per-line self-contained styles
- [x] Golden tests at each color level (none / 16 / 256 / truecolor)
- [x] CMake static library `shiori` / `Shiori::shiori`, `cmake/Dependencies.cmake` (Irodori), `SHIORI_VERSION_*` macros, `examples/render_file.c`

**Verify:** `ctest -L unit` passes (sanitize, paragraph, inline, heading, wrap cases, goldens at every color level); every rendered line has `irodori_width` <= `width`; `examples/render_file.c` prints a wrapped, styled paragraph.

**Requires:** Irodori >= v0.2.0 (width, render, truncate / pad / fit, degrade); pinned to v0.3.0 by default.

**Verified (2026-12-14):** 130 unit cases in 10 CTest executables (`api_cases` 17, `sanitize_cases` 17, `paragraph_cases` 16, `heading_cases` 14, `inline_cases` 17, `wrap_cases` 16, `theme_cases` 8, `golden_render` 10, `hostile_cases` 8, `mem_cases` 7) pass with the real Irodori v0.3.0 on Linux gcc 15 in Podman (Debug `-Werror`, Release `-Werror`, and ASan + UBSan with the opt-in fuzzer, 600000 extra fuzz iterations) and with MinGW-w64 gcc on native Windows (`-Werror`). `examples/render_file` prints a wrapped, styled paragraph. Not run yet: the MSVC build (the CI job is its first run) and the GitHub Actions workflow.



### M1 — Blocks, links, structure API (release: v0.2.0)
**Goal:** Cover the common README blocks and links, and expose the structure a reader application needs.

**Deliverables:**
- [x] Lists: unordered, ordered, nested, with hanging indents
- [x] Block quotes (nested) with a quote bar and hanging indent
- [x] Fenced and indented code blocks (no wrapping, clipped or continued per policy), info string kept
- [x] Horizontal rules (sized to `width`)
- [x] Links: inline links and autolinks as text, optional OSC 8 hyperlinks (`SHIORI_OSC8`, scheme allowlist), link list mode (`SHIORI_LINK_LIST`); images as alt text
- [x] Structure API: heading outline / TOC with rendered line offsets, link table, render-to-lines (array of line offsets for viewport scrolling)
- [x] Goldens for every new element at each color level; line offsets verified against the rendered text

**Verify:** `ctest -L unit` passes (list, quote, code, rule, link, doc cases, goldens); the outline's line offsets point at the heading lines in the rendered output; OSC 8 output contains only validated URLs.

**Requires:** Irodori >= v0.2.0; pinned to v0.3.0 by default.

**Verified (2026-12-14):** 229 unit cases in 16 CTest executables (`api_cases` 17, `sanitize_cases` 17, `paragraph_cases` 16, `heading_cases` 14, `inline_cases` 17, `wrap_cases` 16, `theme_cases` 8, `list_cases` 15, `quote_cases` 10, `code_cases` 14, `rule_cases` 9, `link_cases` 17, `doc_cases` 19, `golden_render` 17, `hostile_cases` 12, `mem_cases` 11; 99 of them new in M1) pass with the real Irodori v0.3.0 on Linux gcc 15 in Podman (Debug `-Werror`, Release `-Werror` with `-D_FORTIFY_SOURCE=2 -O2`, and ASan + UBSan with the opt-in fuzzer, 400000 extra fuzz iterations) and with MinGW-w64 gcc on native Windows (Release, `-Werror`). The outline's line offsets are checked against the rendered text in `golden_render` and `doc_cases`. Not run yet: the MSVC build and the GitHub Actions workflow (the CI job is their first run).

### M2 — GFM, themes, highlight hook (release: v0.3.0)
**Goal:** Add the GFM extensions, make styling configurable and measure conformance.

**Deliverables:**
- [ ] GFM tables (aligned columns, wide-character correct, narrow-width fallback) using Irodori join / fit
- [ ] GFM strikethrough and task lists
- [ ] Themes: public theme struct (style per element), default / plain themes, `SHIORI_PLAIN` accessibility mode
- [ ] Code highlight hook: caller callback returning style spans for a code block
- [ ] Conformance metric: a test run over the CommonMark spec examples reporting the percentage that pass for the supported subset, recorded in the changelog per release
- [ ] Goldens for tables, strikethrough, task lists and themes at each color level

**Verify:** `ctest -L unit` passes (table, strike, task, theme, highlight cases, goldens); the conformance run prints the percentage and does not regress against the recorded value.

**Requires:** Irodori >= v0.3.0 (`irodori_join_h`, `irodori_stack_v`, `irodori_block_size` for tables).

### M3 — Hardening (release: v0.4.0)
**Goal:** Make hostile input safe and cheap to process, and prepare the API freeze.

**Deliverables:**
- [ ] Fuzzing: deterministic mutation fuzzer (fixed-seed smoke in CTest, long runs on demand) with an output validator that accepts only Shiori-generated SGR / OSC 8
- [ ] Input size cap, nesting depth cap, output size cap and table caps with documented values and tests at the limits
- [ ] Linear-time tests with generated pathological inputs (delimiter runs, unmatched brackets, deep nesting)
- [ ] ASan / UBSan soak over the whole corpus and fuzz inputs, zero findings
- [ ] API freeze review: contract.md open items resolved or deferred, stability table reviewed

**Verify:** `ctest -L unit` passes including the fuzz smoke test and limits / linear-time cases; the sanitizer build is clean; the freeze review is recorded in the contract.

**Requires:** Irodori >= v0.3.0.

---

## Success metrics

1. **Width correctness:** for every rendered output, each line's `irodori_width` is <= the requested width (property-tested, including CJK, combining marks and words wider than the line).
2. **No injection:** across the fuzz corpus and generated inputs, the output contains no escape sequence other than the ones Shiori generates (checked by an output validator), at every color level.
3. **Linear time:** processing time grows linearly with input size on the pathological input families (checked by a scaling test, not wall-clock thresholds).
4. **Bounded resources:** input size, depth, output size and table limits exist, are documented and are tested at the boundary.
5. **Conformance tracked:** the percentage of CommonMark spec examples (within the supported subset) that pass is measured every release, and a target is set for v1.0.0 (value to be agreed, see [contract.md](contract.md#open-items)).
6. **Style at every level:** every supported element has goldens at none / 16 / 256 / truecolor, and the output stays acceptable on 16 colors.
7. **Reader-ready:** the outline and link table are exact: a heading's line offset points at that heading in the rendered text, and the offsets stay correct for any width.
8. **Self-contained lines:** any single output line can be printed on its own without leaking style or hyperlink state.

---

## Suggested start

Guidance, not a requirement: start with the sanitizer and the wrap function over plain
paragraphs (the two parts everything else depends on), add emphasis and code spans, then
headings, and write the golden harness at all four color levels before adding more elements.
Keep the output validator from M3 in mind from day one: a tiny "only these escapes appear" check
is cheap to add early and pays off at every milestone.

Features beyond M3: see [roadmap.md](roadmap.md).
