# Shiori - Contract

What Shiori exposes to anyone who consumes it by tag. **Implemented in v0.1.0 (M0):** the
rendering and theme APIs below, exactly as declared in `include/shiori/shiori.h`. **Still a
sketch (experimental, not implemented):** the code highlight hook (M2), the document-structure
API (M1) and the flags other than "reserved". Decisions are recorded in
[Decisions](#decisions); undecided points stay in [Open items](#open-items).

## Public headers

| Header | Purpose | Stability |
|--------|---------|-----------|
| `shiori/shiori.h` | Single public header. Implemented (M0, v0.1.0): version macros (`SHIORI_VERSION_MAJOR/MINOR/PATCH`), limit constants, `shiori_status`, `shiori_element`, `ShioriTheme`, `ShioriOptions`, `shiori_theme_default`, `shiori_theme_plain`, `shiori_options_default`, `shiori_render`. Planned: `ShioriDoc` and the `shiori_doc_*` structure / line-offset API (M1, v0.2.0); table, strikethrough and task-list support through the same entry points, public themes and the highlight hook types (M2, v0.3.0) | experimental |

The header includes `irodori/irodori.h` (it uses `IrodoriStyle` and `irodori_color_level`);
consumers get it through the `Shiori::shiori` target, which links `Irodori::irodori` publicly.
Everything under `src/` is internal. A split of the structure API into its own header
(`shiori/doc.h`) is an open item.

### Rendering (implemented in M0)

```c
#define SHIORI_VERSION_MAJOR 0
#define SHIORI_VERSION_MINOR 1
#define SHIORI_VERSION_PATCH 0

#define SHIORI_MAX_INPUT_LEN   ((size_t)1048576)   /* bytes of Markdown */
#define SHIORI_MAX_LINES       100000              /* source lines */
#define SHIORI_MAX_OUTPUT_LEN  ((size_t)16777216)  /* bytes of output, excluding the NUL */
#define SHIORI_MIN_WIDTH       2
#define SHIORI_MAX_WIDTH       4096
#define SHIORI_DEFAULT_WIDTH   80
#define SHIORI_MAX_DEPTH       32   /* styled emphasis / strong nesting */
#define SHIORI_MAX_CODE_TICKS  64   /* longest backtick run that can open or close a code span */

typedef enum {
    SHIORI_OK           =  0,
    SHIORI_ERR_ARG      = -1,  /* NULL / invalid argument or option */
    SHIORI_ERR_BUFFER   = -2,  /* output does not fit in dst */
    SHIORI_ERR_TOO_LONG = -3,  /* input or output over a documented limit */
    SHIORI_ERR_NOMEM    = -4   /* internal working memory could not be allocated */
} shiori_status;

typedef struct {
    int                 width;        /* SHIORI_MIN_WIDTH..SHIORI_MAX_WIDTH */
    const ShioriTheme  *theme;        /* NULL = shiori_theme_default() */
    irodori_color_level color_level;  /* Irodori's enum; the caller maps its terminal's level */
    uint32_t            flags;        /* reserved: must be 0 in v0.1.0 */
} ShioriOptions;

ShioriOptions shiori_options_default(void);   /* width 80, default theme, truecolor, flags 0 */

int shiori_render(char *dst, size_t dst_sz,
                  const char *md, size_t len, const ShioriOptions *opts);
```

`shiori_render` returns the bytes written (excluding the NUL) or a negative `shiori_status`.
`dst == NULL && dst_sz == 0` is a size query. It is all-or-nothing: on failure `dst[0] = '\0'`
(when `dst_sz > 0`) and nothing partial is left. `opts == NULL` means
`shiori_options_default()`. `md == NULL` is accepted only with `len == 0`; `md` need not be
NUL-terminated and embedded NUL bytes are data. `dst` must not overlap `md`.

| Condition | Result |
|-----------|--------|
| `dst == NULL` with `dst_sz != 0`; `md == NULL` with `len != 0`; `width` outside `[SHIORI_MIN_WIDTH, SHIORI_MAX_WIDTH]`; `color_level` outside the enum; `flags != 0` | `SHIORI_ERR_ARG` |
| `dst != NULL` with `dst_sz == 0`; output (plus NUL) larger than `dst_sz` | `SHIORI_ERR_BUFFER` |
| `len > SHIORI_MAX_INPUT_LEN`; more than `SHIORI_MAX_LINES` lines; output longer than `SHIORI_MAX_OUTPUT_LEN` | `SHIORI_ERR_TOO_LONG` |
| internal allocation fails | `SHIORI_ERR_NOMEM` |

Output convention: lines are separated by `'\n'` with no trailing newline, so the result is an
Irodori block and nests with `irodori_join_h` / `irodori_stack_v`; blocks are separated by one
empty line. Every line is at most `width` columns (`irodori_width`) and self-contained (styles
are closed at the line end and reopened on the next line). The only escape sequences in the
output are SGR sequences produced by `irodori_render`. Same buffer rules as Irodori's
`irodori_fit`: dst first, NUL-terminated, all-or-nothing, size query, no overlap with inputs.

What M0 renders: paragraphs, ATX and setext headings, emphasis, strong, code spans, hard and
soft breaks, backslash escapes and word wrap. Everything else (lists, block quotes, fences, rules,
links, images, tables, raw HTML) is shown as literal text; M1 and M2 give those constructs
meaning (see [Decisions](#decisions)).

### Themes (default in M0, public customization in M2)

```c
typedef enum {
    SHIORI_EL_TEXT = 0, SHIORI_EL_H1, SHIORI_EL_H2, SHIORI_EL_H3, SHIORI_EL_H4,
    SHIORI_EL_H5, SHIORI_EL_H6, SHIORI_EL_EMPHASIS, SHIORI_EL_STRONG,
    SHIORI_EL_CODE_SPAN,
    SHIORI_EL_COUNT   /* later milestones append elements before this */
} shiori_element;

typedef struct { IrodoriStyle style[SHIORI_EL_COUNT]; } ShioriTheme;

ShioriTheme shiori_theme_default(void);
ShioriTheme shiori_theme_plain(void);   /* all styles zero */
```

A theme is a plain value: one Irodori style per element; color-level degrade is Irodori's
(`irodori_render` degrades to `color_level`). The theme is copied at the start of the call. The
style of text is the style of its block (`TEXT` or a heading level) overlaid with `EMPHASIS`,
`STRONG` and `CODE_SPAN` where they apply: attributes are OR-ed, a non-default fg / bg replaces
the one below. Planned elements (code block, quote, list marker, rule, link, link URL,
strikethrough, table header / border, task done) arrive with M1 / M2. Markup characters (list
markers, rules, quote bars, table borders) may become theme-configurable strings later (open
item).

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

### Sketch: option flags (M1 / M2)

`ShioriOptions.flags` is reserved in v0.1.0 (any non-zero bit is `SHIORI_ERR_ARG`). Proposed bits:

```c
#define SHIORI_OSC8      0x01u  /* emit OSC 8 hyperlinks (validated URLs only), off by default */
#define SHIORI_LINK_LIST 0x02u  /* list link targets after the text */
#define SHIORI_PLAIN     0x04u  /* no styling; structure carried by plain text (M2) */
```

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
- Pinning rule: a consumer sets its own `SHIORI_TAG` to an exact `vX.Y.Z` tag.
- Upgrade flow: Shiori's upstream is Irodori, so Irodori is tagged first; Shiori then bumps
  its `IRODORI_TAG`, re-runs its tests and is tagged; consumers then bump their `SHIORI_TAG`.

---

## API stability

| API group | Status | Notes |
|-----------|--------|-------|
| `shiori_render` / `ShioriOptions` / `shiori_options_default` / `shiori_status` | experimental, implemented (v0.1.0) | Core of the library |
| Limit constants (`SHIORI_MAX_*`, `SHIORI_MIN_WIDTH`, `SHIORI_DEFAULT_WIDTH`) | experimental, implemented (v0.1.0) | Values may change in 0.x |
| `ShioriTheme` / `shiori_element` / `shiori_theme_default` / `shiori_theme_plain` | experimental, implemented (v0.1.0) | Element list will grow with M1 / M2; enumerator values may change in 0.x |
| `shiori_doc_*` (outline, link table, line offsets) | experimental, not implemented | Needed by reader applications (M1); doc memory model open |
| Highlight hook (`ShioriHighlightFn`, `ShioriSpan`) | experimental, not implemented | Spans, never escape strings (M2) |
| Option flags (`SHIORI_OSC8`, `SHIORI_LINK_LIST`, `SHIORI_PLAIN`) | experimental, not implemented | `flags` is reserved (must be 0) in v0.1.0; bit values may change in 0.x |
| Version macros | experimental, implemented (v0.1.0) | Names fixed by the shared scheme; checked against CMake by `api_cases` |
| Everything in `src/` | internal | Not part of the contract |

Nothing is `stable` before v1.0.0. `shiori_render` with its options is the obvious core and the
first candidate to be declared stable (M3 API freeze review).

---

## Conventions

- **Prefix:** public symbols use `shiori_` (types `Shiori*`, macros / enumerators `SHIORI_`).
- **Ownership / lifetime:** value options and themes (the theme is copied at the start of the
  call); render writes into caller-owned buffers. `shiori_render` keeps no pointer after it
  returns and frees all working memory before returning. A future `ShioriDoc` would refer to
  the Markdown it was opened with and must not outlive it (to be confirmed).
- **Error handling:** functions return `int`: a value >= 0 on success, a negative
  `shiori_status` on failure. Output is bounded by the passed buffer size (never written past
  `dst_sz`). No aborts. Hostile input is never an abort condition: it yields output, a documented
  degradation or an error code.
- **Untrusted input:** the Markdown is treated as untrusted; control characters and escape
  sequences are neutralized (see [security.md](security.md)). The caller's theme, options and
  highlight spans are trusted values but are range-checked.
- **Limits:** named constants in `shiori/shiori.h` (values in [Decisions](#decisions)). The URL
  length cap and table caps arrive with the features that need them (M1 / M2); the final
  values are reviewed in M3.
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

## Decisions

Fixed in M0 (v0.1.0). Each was the safest, simplest option that M0 needs; later milestones may
extend them, and a change in 0.x is allowed but must be recorded here and in the changelog.

| Decision | Chosen | Why / consequence |
|----------|--------|-------------------|
| **Memory model** | Bounded internal allocation. `shiori_render` allocates working memory (cleaned input, tokens, layout) through three internal functions (`shiori_mem_alloc/realloc/free`), frees all of it before returning, and reports a failed allocation as `SHIORI_ERR_NOMEM` with `dst[0] = '\0'`. Working memory is proportional to the input size, which is capped | Simplest for callers (no scratch sizing). The single allocation seam lets `mem_cases` inject a failure at every allocation. The `ShioriDoc` memory model for M1 is still open (below) |
| **Default and minimum width** | `SHIORI_DEFAULT_WIDTH` 80 (used when `opts == NULL` and by `shiori_options_default`); accepted range `SHIORI_MIN_WIDTH` 2 .. `SHIORI_MAX_WIDTH` 4096. Anything outside is `SHIORI_ERR_ARG`: no clamping, no "unlimited" value | A 2-column minimum can always hold one wide (2-column) character, so wrapping can always make progress |
| **Default color level** | `IRODORI_COLOR_TRUE` in `shiori_options_default()`; a `color_level` outside the enum is `SHIORI_ERR_ARG` | The theme is truecolor; Irodori degrades it. The caller normally sets the level from its terminal |
| **Flags** | `ShioriOptions.flags` is reserved and must be 0; a non-zero bit is `SHIORI_ERR_ARG` | Lets M1 / M2 add bits without silently ignoring them in older callers |
| **Line terminator** | Lines joined by `'\n'`, no trailing newline; blocks separated by one empty line; empty input gives an empty string. Input `\r\n` and `\r` are normalized to `\n` | An Irodori block; consumers append their own newline |
| **Limit values** | Input 1 MiB (`SHIORI_MAX_INPUT_LEN`, same as Irodori's cap), 100000 lines (`SHIORI_MAX_LINES`), output 16 MiB (`SHIORI_MAX_OUTPUT_LEN`); all three give `SHIORI_ERR_TOO_LONG` and are checked before the work they bound. Emphasis / strong nesting deeper than `SHIORI_MAX_DEPTH` (32) degrades: the deeper delimiters are shown as literal characters, never an error. A backtick run longer than `SHIORI_MAX_CODE_TICKS` (64) is literal text | Errors for sizes (so a caller can tell), degradation for syntax (so hostile nesting cannot fail a render). URL length and table caps arrive with those features |
| **Unicode classes for emphasis** | Shiori carries compact range tables (`src/shiori_sanitize.c`): Unicode whitespace and an approximation of the punctuation and symbol categories that matter in prose (ASCII punctuation, general punctuation, currency, arrows and math, CJK punctuation, common symbol blocks). CommonMark flanking rules use them | Irodori's tables are width tables only. The approximation is conservative: a rare symbol outside the ranges is treated as a letter (documented in the code) |
| **Splitting long words** | Built from Irodori: the longest prefix that fits is found with `irodori_truncate` on a bounded window, so a clustered unit (combining marks, emoji, flags, joined sequences) is never cut in the middle. If one unit is wider than the line (a long joined emoji sequence on a 2-column line), it is split after a code point, keeping any following zero-width code points with it, so progress is guaranteed and no character is lost or duplicated | No Irodori change and no new minimum tag. Linear time: each step consumes at least one code point and scans a bounded window |
| **Soft breaks, hard breaks** | A soft break (single newline) is a space. A hard break is two or more trailing spaces or a backslash at the end of a line; styles are closed and reopened across it. Trailing spaces at the end of a paragraph are dropped | CommonMark behavior for paragraphs |
| **Tabs** | A tab expands to the next multiple of 4 columns of the source line during sanitizing; leading whitespace of a line is then stripped and runs of spaces collapse between words | One rule, applied once, before parsing. Indented code blocks do not exist before M1 (4 spaces start a plain paragraph in v0.1.0) |
| **Raw HTML and unsupported constructs** | Never interpreted. Raw HTML, link syntax, images, tables and, in M0, lists, block quotes, fences and thematic breaks are shown as literal text. Lines that begin a list item, quote, fence or thematic break start their own output line so the source stays readable | Safe default; M1 / M2 turn these constructs into real rendering |
| **Format characters** | Bidi controls (U+061C, U+200E / U+200F, U+202A..U+202E, U+2066..U+2069) and a BOM at the start are removed; U+2028 / U+2029 become spaces; every other code point that is valid, not a control and not C1 is kept (zero-width joiners and variation selectors are needed for emoji and many scripts) | Removes the code points that can reorder displayed text. Hiding of other invisible characters is a smaller risk and stays an open item |
| **Control characters** | ESC, every C0 control except LF, CR and TAB, DEL and C1 controls (U+0080..U+009F, also as raw bytes) become U+FFFD; so does every byte of invalid UTF-8; NUL is data, not a terminator | Nothing from the input can start a control sequence |
| **Irodori pin** | `cmake/Dependencies.cmake` pins `IRODORI_TAG` to `v0.3.0` (a real tag), overridable by the cache variable | The repo-wide minimum; M0 only needs v0.2.0 functions, but one pin for M0..M3 avoids a bump mid-way |
| **Standards** | C17 (C11 on CMake 3.20, which has no C17 flag), no compiler extensions, no POSIX in the library or unit tests; gcc 15 and MSVC | The Chakai Stack conventions |

---

## Open items

Contract-level things not yet decided (flagged, not decided here). The decisions M0 needed are
in [Decisions](#decisions) above.

- **`ShioriDoc` memory model (M1):** caller-provided scratch / arena (`scratch`, `scratch_sz`)
  versus the bounded internal allocation `shiori_render` uses. A document that outlives one
  call changes the trade-off.
- **Trailing-newline option:** `'\n'` separators with no trailing newline is the decision; a
  flag for file-like consumers that want a trailing newline may be wanted.
- **Block nesting limits (M1):** the depth cap for nested lists and quotes, and whether it
  degrades to plain text (as emphasis does) or errors; URL length cap; table caps (M2).
- **OSC 8 details:** default of the flag (off is proposed), scheme allowlist contents and whether
  the caller can extend it, and percent-encoding of non-ASCII URL bytes.
- **Reference-style links and link reference definitions:** M1 or M2 or roadmap (see
  [roadmap.md](roadmap.md)).
- **Code block layout:** wrap, clip with ellipsis or fold long lines, per theme or per option.
- **Raw HTML policy beyond literal text:** whether a later option drops it.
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
- **Other invisible format characters:** zero-width space, word joiner and similar are kept in
  v0.1.0; whether to strip them or show a visible placeholder is decided by M3.