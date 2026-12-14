# Shiori - Contract

What Shiori will expose to anyone who consumes it by tag. **Everything here is an API
sketch: experimental, not implemented.** There is no header, no library and no tag yet. Names
and signatures below are proposals that the first milestones will confirm or change; a
"Decisions made in M0 / M1 / ..." section will be added as they are fixed.

## Public headers

| Header | Purpose | Stability |
|--------|---------|-----------|
| `shiori/shiori.h` | Single public header (planned): version macros (`SHIORI_VERSION_MAJOR/MINOR/PATCH`), error codes, `ShioriOptions`, `ShioriTheme`, `shiori_render` (M0, v0.1.0); `ShioriDoc` and the `shiori_doc_*` structure / line-offset API (M1, v0.2.0); table, strikethrough and task-list support through the same entry points, public themes and the highlight hook types (M2, v0.3.0) | experimental, not implemented |

Everything under `src/` is internal. A split of the structure API into its own header
(`shiori/doc.h`) is an open item.

### Sketch: rendering (M0)

```c
#define SHIORI_VERSION_MAJOR 0
#define SHIORI_VERSION_MINOR 1
#define SHIORI_VERSION_PATCH 0

typedef enum {
    SHIORI_OK         = 0,
    SHIORI_ERR_ARG    = -1,   /* NULL / invalid argument */
    SHIORI_ERR_BUFFER = -2,   /* output does not fit in dst */
    SHIORI_ERR_TOO_LONG = -3, /* input or output over a documented cap */
    SHIORI_ERR_NOMEM  = -4    /* only if the memory model needs it (open item) */
} shiori_status;

/* flags */
#define SHIORI_OSC8      0x01u  /* emit OSC 8 hyperlinks (validated URLs only), off by default */
#define SHIORI_LINK_LIST 0x02u  /* list link targets after the text */
#define SHIORI_PLAIN     0x04u  /* no styling; structure carried by plain text (M2) */

typedef struct {
    int                 width;        /* target columns, > 0 (minimum is an open item) */
    const ShioriTheme  *theme;        /* NULL = default theme */
    irodori_color_level color_level;  /* Irodori's enum; the caller maps Kuchi's level */
    uint32_t            flags;
} ShioriOptions;

/* Render Markdown (md, len; NUL not required) into dst.
   Returns bytes written excluding the NUL (>= 0) or a negative shiori_status.
   dst == NULL && dst_sz == 0 is a size query that returns the required length.
   All-or-nothing: on failure dst[0] = '\0' (when dst_sz > 0) and nothing partial is left.
   opts == NULL means defaults (width 80, default theme, truecolor, no flags: open item). */
int shiori_render(char *dst, size_t dst_sz,
                  const char *md, size_t len, const ShioriOptions *opts);
```

Output convention (proposed): lines are separated by `'\n'` with no trailing newline, so the
result is an Irodori block and nests with `irodori_join_h` / `irodori_stack_v`. Every line is
self-contained (styles and hyperlinks closed at the line end). Same buffer rules as Irodori's
`irodori_fit`: dst first, NUL-terminated, all-or-nothing, size query, no overlap with inputs.

### Sketch: themes (M0 default, M2 public)

```c
typedef enum {
    SHIORI_EL_TEXT = 0, SHIORI_EL_H1, SHIORI_EL_H2, SHIORI_EL_H3, SHIORI_EL_H4,
    SHIORI_EL_H5, SHIORI_EL_H6, SHIORI_EL_EMPHASIS, SHIORI_EL_STRONG,
    SHIORI_EL_CODE_SPAN, SHIORI_EL_CODE_BLOCK, SHIORI_EL_QUOTE, SHIORI_EL_LIST_MARKER,
    SHIORI_EL_RULE, SHIORI_EL_LINK, SHIORI_EL_LINK_URL, SHIORI_EL_STRIKE,
    SHIORI_EL_TABLE_HEADER, SHIORI_EL_TABLE_BORDER, SHIORI_EL_TASK_DONE,
    SHIORI_EL_COUNT
} shiori_element;

typedef struct { IrodoriStyle style[SHIORI_EL_COUNT]; } ShioriTheme;

ShioriTheme shiori_theme_default(void);
ShioriTheme shiori_theme_plain(void);   /* all styles zero */
```

A theme is a plain value: one Irodori style per element; color-level degrade is Irodori's
(`irodori_render` degrades to `color_level`). Markup characters (list markers, rules, quote
bars, table borders) may also be theme-configurable strings later (open item).

### Sketch: code highlight hook (M2)

```c
typedef struct { size_t offset; size_t len; shiori_element element; } ShioriSpan;

/* Return the number of spans written (>= 0, at most cap) or a negative value to decline.
   The hook produces SPANS over `code`, never escape strings. Offsets are range-checked. */
typedef int (*ShioriHighlightFn)(const char *lang, size_t lang_len,
                                 const char *code, size_t code_len,
                                 ShioriSpan *spans, size_t cap, void *user);
```

How the hook is passed (a field in `ShioriOptions` or a setter) is an open item.

### Sketch: document structure for readers (M1)

```c
typedef struct { int level; size_t md_offset; int line; const char *text; size_t text_len; } ShioriHeading;
typedef struct { size_t md_offset; int line; int col; const char *text; size_t text_len;
                 const char *url; size_t url_len; } ShioriLink;

/* Parse and lay out md for `opts`; the doc owns nothing the caller did not give it
   (arena / scratch passed in; memory model is an open item). */
int shiori_doc_open(ShioriDoc *doc, void *scratch, size_t scratch_sz,
                    const char *md, size_t len, const ShioriOptions *opts);

size_t               shiori_doc_heading_count(const ShioriDoc *doc);
const ShioriHeading *shiori_doc_heading(const ShioriDoc *doc, size_t i);   /* outline / TOC */
size_t               shiori_doc_link_count(const ShioriDoc *doc);
const ShioriLink    *shiori_doc_link(const ShioriDoc *doc, size_t i);      /* link table */

/* Render the opened doc; line_offsets[k] = byte offset of rendered line k in dst, so a
   viewport can scroll by line. *n_lines gets the total line count (also on size query). */
int shiori_doc_render(const ShioriDoc *doc, char *dst, size_t dst_sz,
                      size_t *line_offsets, size_t max_lines, size_t *n_lines);
```

`line` values are rendered line indexes (0-based) valid for the width the doc was laid out
with; a different width needs a new layout (open item: relayout call vs reopen).

---

## Versioning

- Tags follow one scheme: M0 -> `v0.1.0`, M1 -> `v0.2.0`, M2 -> `v0.3.0`, M3 -> `v0.4.0`
  (see [milestones.md](milestones.md)).
- `v1.0.0` = success metrics met **and** the contract declared stable.
- All 0.x: a minor bump MAY break the API. Consumers pin an exact tag.
- Version macros in `shiori/shiori.h`: `SHIORI_VERSION_MAJOR`, `SHIORI_VERSION_MINOR`,
  `SHIORI_VERSION_PATCH`.
- Exported CMake target: `Shiori::shiori` (the plain target `shiori` is also created).
- Pinning rule: a consumer sets its own `SHIORI_TAG` to an exact `vX.Y.Z` tag
  (temporarily `main` until the first tag exists).
- Upgrade flow: Shiori's upstream is Irodori, so Irodori is tagged first; Shiori then bumps
  its `IRODORI_TAG`, re-runs its tests and is tagged; consumers then bump their `SHIORI_TAG`.

---

## API stability

| API group | Status | Notes |
|-----------|--------|-------|
| `shiori_render` / `ShioriOptions` / error codes | experimental | Core of the library; not implemented |
| `ShioriTheme` / `shiori_element` / default and plain themes | experimental | Element list will grow with GFM (M2) |
| `shiori_doc_*` (outline, link table, line offsets) | experimental | Needed by reader applications; memory model open |
| Highlight hook (`ShioriHighlightFn`, `ShioriSpan`) | experimental | Spans, never escape strings |
| Option flags (`SHIORI_OSC8`, `SHIORI_LINK_LIST`, `SHIORI_PLAIN`) | experimental | Bit values may change in 0.x |
| Version macros | experimental | Names fixed by the shared scheme |
| Everything in `src/` | internal | Not part of the contract |

Nothing is `stable` before v1.0.0. `shiori_render` with its options is the obvious core and the
first candidate to be declared stable (M3 API freeze review).

---

## Conventions

- **Prefix:** public symbols use `shiori_` (types `Shiori*`, macros / enumerators `SHIORI_`).
- **Ownership / lifetime:** value options and themes; render writes into caller-owned buffers.
  Shiori never keeps pointers to caller strings after a call returns, except that a `ShioriDoc`
  refers to the Markdown it was opened with and must not outlive it (to be confirmed).
- **Error handling:** functions return `int`: a value >= 0 on success, a negative
  `shiori_status` on failure. Output is bounded by the passed buffer size (never written past
  `dst_sz`). No aborts. Hostile input is never an abort condition: it yields output, a documented
  degradation or an error code.
- **Untrusted input:** the Markdown is treated as untrusted; control characters and escape
  sequences are neutralized (see [security.md](security.md)). The caller's theme, options and
  highlight spans are trusted values but are range-checked.
- **Limits:** named constants (planned): input size cap (`SHIORI_MAX_INPUT_LEN`), nesting depth
  cap, output size cap, URL length cap, table column cap. Values are an open item until M3.
- **Thread safety:** pure functions over caller data; safe to call concurrently on distinct
  buffers and documents.
- **No hidden global state, no I/O:** Shiori never opens, writes to or restores a terminal, never
  reads files and never touches the network. The caller picks the `irodori_color_level`.
- **Static library only:** source compatibility between tags is the goal (and even that is not
  promised in 0.x); there is no ABI promise.

---

## Compatibility

| Upstream | Works with |
|----------|------------|
| Irodori | >= v0.3.0 (hard); Shiori M0 and M1 alone: >= v0.2.0. Same as the Requires table in [relations.md](relations.md#requires) |

Release notes: see CHANGELOG.md in the repo root.

---

## Open items

Contract-level things not yet decided (flagged, not decided here):

- **Memory model:** caller-provided scratch / arena (`scratch`, `scratch_sz`) versus bounded
  internal allocation (`SHIORI_ERR_NOMEM`). Irodori allocates nothing; the parser needs working
  memory (delimiter stacks, outline, link table). Affects both `shiori_render` and `shiori_doc_open`.
- **Default and minimum `width`:** value used for `opts == NULL`, the smallest accepted width
  and what happens below it (error versus clamp), and a policy for `width <= 0` (no wrap?).
- **Line terminator convention:** `'\n'` separators with no trailing newline (Irodori block) is
  proposed; a trailing newline option may be wanted by file-like consumers.
- **Limit values:** input size cap (Irodori caps inputs at 1 MiB; Shiori's own cap may differ),
  nesting depth cap, output size cap, URL length cap, table caps; and whether exceeding the depth
  cap degrades to plain text (proposed) or returns an error.
- **Unicode classes for emphasis rules:** CommonMark flanking rules need Unicode whitespace and
  punctuation classes; ASCII-only first or a small table in Shiori (Irodori's width tables do not
  provide them).
- **Splitting long words:** wrapping a word wider than the line needs unit (cluster) boundaries;
  Irodori exposes cut functions (`irodori_truncate` / `irodori_fit`), not a unit iterator. Whether
  to build the split from those, to duplicate the scanning in Shiori, or to ask Irodori for an
  iterator is undecided (and would raise the minimum Irodori tag).
- **OSC 8 details:** default of the flag (off is proposed), scheme allowlist contents and whether
  the caller can extend it, and percent-encoding of non-ASCII URL bytes.
- **Reference-style links and link reference definitions:** M1 or M2 or roadmap (see
  [roadmap.md](roadmap.md)).
- **Code block layout:** wrap, clip with ellipsis or fold long lines, per theme or per option.
- **Tabs, soft breaks and raw HTML:** tab width, whether soft breaks join or stay, and whether raw
  HTML is shown as literal text or dropped.
- **Conformance metric method:** the Shiori output is terminal text, not HTML, so the spec
  examples need a test-only normalized dump (or a test-only HTML emitter over the parse events)
  to compare against; which subset counts, the v1.0.0 target percentage and how the spec example
  data is vendored (license) are undecided.
- **Document API shape:** a separate header, how relayout at a new width works, whether the doc
  keeps a reference to the Markdown, and a stable ordering for the link table.
- **Hook registration:** passing the highlight callback in `ShioriOptions` versus a setter on the
  doc; what happens when the hook returns overlapping or out-of-range spans.
- **Theme-configurable markup strings** (bullets, quote bar, rule character, table borders) and an
  ASCII-only mode for terminals without box-drawing characters.
- **Format characters:** policy for zero-width and other invisible code points beyond the bidi
  controls (strip, show as a visible placeholder or keep).
- **Irodori pin default:** whether the first `cmake/Dependencies.cmake` pins Irodori v0.2.0
  (the M0 minimum) or v0.3.0 (the repo minimum) for M0 / M1 builds.
