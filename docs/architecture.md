# Shiori - Architecture

The M0 parts (v0.1.0) are implemented. Items marked M1 / M2 / M3 below are the plan the later
milestones build towards.

## Suggested layout

```text
shiori/
  include/shiori/shiori.h
  src/
    shiori_internal.h        (M0: internal types and helpers)
    shiori_mem.c             (M0: the single allocation seam; tests replace it to inject failures)
    shiori_buf.c             (M0: growable buffer with a hard limit)
    shiori_sanitize.c        (M0: UTF-8 validation, control / escape / bidi neutralization, Unicode classes)
    shiori_block.c           (M0: block structure: paragraphs, headings; M1: lists, quotes, code, rules)
    shiori_inline.c          (M0: emphasis, strong, code spans, breaks, escapes; M1: links, images as alt text)
    shiori_wrap.c            (M0: layout: word wrap, styled runs, per-line self-contained styles; uses irodori_width / irodori_truncate / irodori_render)
    shiori_render.c          (M0: shiori_render and the default options)
    shiori_theme.c           (M0: default and plain themes, style composition; M2: public themes)
    shiori_doc.c             (M1: document structure: outline, link table, line offsets)
    shiori_table.c           (M2: GFM tables via irodori_join_h / irodori_fit)
    shiori_highlight.c       (M2: highlight callback hook plumbing)
  cmake/Dependencies.cmake   (Irodori fetched by tag, IRODORI_TAG)
  tests/
    test_util.h              (tiny assert helper)
    check_output.h           (M0: output validator: only SGR, valid UTF-8, lines self-contained and within the width)
    api_cases.c, sanitize_cases.c, paragraph_cases.c, heading_cases.c,
    inline_cases.c, wrap_cases.c, theme_cases.c   (M0)
    golden_render.c          (M0 onward: goldens at every color level)
    hostile_cases.c          (M0: table-driven hostile corpus, limits, pathological inputs)
    mem_cases.c              (M0: allocation-failure injection)
    shiori_fuzz.c            (M0: opt-in mutation fuzzer, -DSHIORI_BUILD_FUZZ=ON)
    list_cases.c, quote_cases.c, code_cases.c, rule_cases.c, link_cases.c   (M1)
    doc_cases.c              (M1: outline, link table, line offsets)
    table_cases.c, strike_cases.c, task_cases.c, theme_cases.c, highlight_cases.c   (M2)
    conformance.c            (M2: spec-example metric, see milestones)
    limits_cases.c, linear_time.c   (M3: fuller limits and scaling tests; fuzz smoke in CTest by default)
    data/                    (spec examples and golden files, plain data)
  examples/render_file.c     (manual demo: read a file, write the rendering to stdout)
  docs/
  .github/workflows/ci.yml
  CMakeLists.txt
  CHANGELOG.md
  Containerfile
  .gitignore
  README.md
```

Files marked M1 or later do not exist until that milestone. In v0.1.0 the block and inline
passes are the two source files named above, and layout and emission are one pass in
`shiori_wrap.c` (see the pipeline below).

No `tests/fakes/`: Irodori is pure (no I/O, no runtime), so unit tests link the real one.
`cmake/Dependencies.cmake` declares Irodori only (see [relations.md](relations.md#requires)).
All tests are `unit`; see [development.md](development.md#standalone-mode).

---

## Pipeline

```text
 Markdown bytes (untrusted)
        |
   1. sanitize        validate UTF-8, neutralize control chars / escapes / bidi controls
        |
   2. block pass      line-oriented container + leaf blocks, bounded depth
        |
   3. inline pass     emphasis / code / links per leaf block, linear time
        |
   4. layout          word wrap with hanging indents, widths from irodori_width
        |
   5. emit            per-line self-contained styles via irodori_render, OSC 8 closed per line
        |
 ANSI text in the caller's buffer  (+ optional line offsets / document structure)
```

Design points:

- **Sanitize first.** Irodori copies text verbatim and `irodori_width` treats escape
  sequences as zero-width, so a raw escape from the input would both execute and break the
  width math. Shiori removes them before any measuring (see [security.md](security.md)). The only
  escape sequences in the output are the ones Shiori itself generates (SGR and, optionally, OSC 8).
- **Every output line is self-contained.** Irodori's join / stack helpers never parse SGR
  state. So a style (or hyperlink) that spans a wrapped line break is closed at the end of
  the line and reopened at the start of the next. Lines can then be cut, scrolled, joined
  side by side or placed in a viewport without bleeding.
- **No AST kept for plain rendering.** Rendering walks bounded parser state in one pass;
  the document-structure API (M1) additionally records a compact array of outline entries
  and links. `shiori_render` uses bounded internal allocation, freed before it returns
  (see [contract.md](contract.md#decisions)); the memory model of a retained document is an open item.
- **Linear time.** Inline parsing uses delimiter-run stacks with bounded lookback (no
  re-scanning per opener) and bracket handling with explicit caps, so no input has
  quadratic or exponential behavior; this is a tested property (M3).
- **Width is Irodori's job.** Shiori never counts bytes or code points for layout; wrapping
  breaks at spaces and, for words wider than the line, at width-correct unit boundaries.

---

## API sketch

Experimental. `shiori_render` and the options / theme types are implemented in v0.1.0; the
structure API, flags and the highlight hook are still sketches. The detailed contract is in
[contract.md](contract.md).

```c
typedef struct {
    int                 width;        /* SHIORI_MIN_WIDTH..SHIORI_MAX_WIDTH */
    const ShioriTheme  *theme;        /* NULL = default theme */
    irodori_color_level color_level;  /* Irodori's enum; the caller maps its terminal's level */
    uint32_t            flags;        /* reserved (0) in v0.1.0; SHIORI_OSC8, ... later */
} ShioriOptions;

/* Returns bytes written (excluding the NUL), or a negative error.
   dst == NULL && dst_sz == 0 is a size query; all-or-nothing, like Irodori. */
int shiori_render(char *dst, size_t dst_sz,
                  const char *md, size_t len, const ShioriOptions *opts);
```

Structure for readers (heading outline with line offsets, link table, render to lines):
`ShioriDoc`, `shiori_doc_*`, see [contract.md](contract.md#public-headers).

Code blocks: an optional caller-provided highlight callback returns **style spans** over the
code text (offset, length, element class), never raw escape strings, so a callback cannot
inject escapes either.

---

## Best approaches

1. **Sanitize before measure** - never let untrusted bytes reach Irodori unfiltered.
2. **Self-contained lines** - close and reopen styles / hyperlinks at every line break.
3. **Display width, not bytes** - wrap and pad with `irodori_width` / `irodori_fit`.
4. **Bounded everything** - input size, nesting depth, output size, table columns; fail or degrade predictably, never loop or recurse unboundedly.
5. **Caller-owned buffers** - render into `dst`, size query with `dst == NULL`, no hidden global state.
6. **Golden tests at each color level** - style regressions are otherwise invisible.
7. **Measure conformance, do not claim it** - track the percentage of spec examples that pass; list the known deviations.
8. **C idioms** - `shiori_*` snake_case, plain structs and enums, no macros that hide control flow.

---

## Tradeoffs

| Topic | Tradeoff |
|-------|----------|
| Own parser vs a library | No dependency and full control of limits and sanitization, but conformance has to be earned (and measured) |
| Subset vs full CommonMark | A bounded, testable subset first; unsupported constructs degrade to readable text |
| Single-pass render vs full AST | Less memory and simpler code vs. needing a second structure for the document API |
| Closing styles per line | Safe to scroll / join / cut vs. slightly larger output (a few bytes per styled line) |
| OSC 8 hyperlinks | Clickable links on capable terminals vs. a new escape sequence that needs strict URL filtering; off by default, link list mode as the fallback |
| Highlight callback returns spans | Cannot inject escapes vs. the callback must produce offsets instead of ready-made strings |
| Tables | Aligned columns need widths computed first (two passes over the table) and a fallback when the width is too small |
