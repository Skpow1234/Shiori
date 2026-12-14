# Shiori - Contract

What Shiori exposes to anyone who consumes it by tag. **Implemented in v0.2.0 (M1):** the
rendering, theme, option-flag and document-structure APIs below, exactly as declared in
`include/shiori/shiori.h`. **Still a sketch (experimental, not implemented):** the code highlight
hook (M2) and the `SHIORI_PLAIN` flag (M2). Decisions are recorded in [Decisions](#decisions);
undecided points stay in [Open items](#open-items).

## Public headers

| Header | Purpose | Stability |
|--------|---------|-----------|
| `shiori/shiori.h` | Single public header. Implemented (v0.2.0, M1): version macros (`SHIORI_VERSION_MAJOR/MINOR/PATCH`), limit constants, `shiori_status`, `shiori_element`, `ShioriTheme`, `ShioriOptions`, the flags `SHIORI_OSC8` and `SHIORI_LINK_LIST`, `shiori_theme_default`, `shiori_theme_plain`, `shiori_options_default`, `shiori_render`, and the document-structure API (`ShioriDoc`, `ShioriHeading`, `ShioriLink`, `shiori_doc_open`, `shiori_doc_close`, `shiori_doc_text`, `shiori_doc_line_count`, `shiori_doc_line`, `shiori_doc_heading_count`, `shiori_doc_heading`, `shiori_doc_link_count`, `shiori_doc_link`). Planned: table, strikethrough and task-list support through the same entry points, public themes and the highlight hook types (M2, v0.3.0) | experimental |

The header includes `irodori/irodori.h` (it uses `IrodoriStyle` and `irodori_color_level`);
consumers get it through the `Shiori::shiori` target, which links `Irodori::irodori` publicly.
Everything under `src/` is internal. The structure API lives in the same header (see
[Decisions](#decisions)).

### Rendering (implemented)

```c
#define SHIORI_VERSION_MAJOR 0
#define SHIORI_VERSION_MINOR 2
#define SHIORI_VERSION_PATCH 0

#define SHIORI_MAX_INPUT_LEN    ((size_t)1048576)   /* bytes of Markdown */
#define SHIORI_MAX_LINES        100000              /* source lines */
#define SHIORI_MAX_OUTPUT_LEN   ((size_t)16777216)  /* bytes of output, excluding the NUL */
#define SHIORI_MIN_WIDTH        2
#define SHIORI_MAX_WIDTH        4096
#define SHIORI_DEFAULT_WIDTH    80
#define SHIORI_MAX_DEPTH        32        /* styled emphasis / strong nesting */
#define SHIORI_MAX_CODE_TICKS   64        /* longest backtick run that can open or close a code span */
#define SHIORI_MAX_BLOCK_DEPTH  16        /* nested quotes and list items together */
#define SHIORI_MAX_URL_LEN      2048      /* link destination / OSC 8 target, bytes */
#define SHIORI_MAX_BLOCKS       ((size_t)1000000)  /* block records in one input */
#define SHIORI_MAX_HEADINGS     20000     /* shiori_doc_open only */
#define SHIORI_MAX_LINKS        20000     /* shiori_doc_open only */

typedef enum {
    SHIORI_OK           =  0,
    SHIORI_ERR_ARG      = -1,  /* NULL / invalid argument or option */
    SHIORI_ERR_BUFFER   = -2,  /* output does not fit in dst */
    SHIORI_ERR_TOO_LONG = -3,  /* input or output over a documented limit */
    SHIORI_ERR_NOMEM    = -4   /* internal working memory could not be allocated */
} shiori_status;

#define SHIORI_OSC8      0x01u  /* OSC 8 hyperlinks for validated targets; default off */
#define SHIORI_LINK_LIST 0x02u  /* " (target)" after each link text; default off */

typedef struct {
    int                 width;        /* SHIORI_MIN_WIDTH..SHIORI_MAX_WIDTH */
    const ShioriTheme  *theme;        /* NULL = shiori_theme_default() */
    irodori_color_level color_level;  /* Irodori's enum; the caller maps its terminal's level */
    uint32_t            flags;        /* SHIORI_OSC8 | SHIORI_LINK_LIST; any other bit is an error */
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
| `dst == NULL` with `dst_sz != 0`; `md == NULL` with `len != 0`; `width` outside `[SHIORI_MIN_WIDTH, SHIORI_MAX_WIDTH]`; `color_level` outside the enum; a `flags` bit other than `SHIORI_OSC8` / `SHIORI_LINK_LIST` | `SHIORI_ERR_ARG` |
| `dst != NULL` with `dst_sz == 0`; output (plus NUL) larger than `dst_sz` | `SHIORI_ERR_BUFFER` |
| `len > SHIORI_MAX_INPUT_LEN`; more than `SHIORI_MAX_LINES` lines; more than `SHIORI_MAX_BLOCKS` block records; output longer than `SHIORI_MAX_OUTPUT_LEN` | `SHIORI_ERR_TOO_LONG` |
| internal allocation fails | `SHIORI_ERR_NOMEM` |

Output convention: lines are separated by `'\n'` with no trailing newline, so the result is an
Irodori block and nests with `irodori_join_h` / `irodori_stack_v`; blocks are separated by one
empty line (see the list rules below). Every line is at most `width` columns (`irodori_width`)
and self-contained (styles and hyperlinks are closed at the line end and reopened on the next
line). The only escape sequences in the output are SGR sequences produced by `irodori_render`
and, with `SHIORI_OSC8`, validated OSC 8 hyperlinks. Same buffer rules as Irodori's
`irodori_fit`: dst first, NUL-terminated, all-or-nothing, size query, no overlap with inputs.

What v0.2.0 renders:

- **Paragraphs, headings, inline:** as in v0.1.0 (ATX and setext headings, emphasis, strong, code
  spans, hard and soft breaks, backslash escapes, word wrap).
- **Lists:** bullet lists (`-`, `*`, `+`) and ordered lists (`1.` / `1)`), nested, with hanging
  indents. Bullets are `•`, `◦`, `▪` by nesting depth (cycling); ordered items are numbered from
  the first number (later written numbers are ignored) and right-aligned to the widest number.
  A marker needs a following space; a number has at most 9 digits. Tight lists have no empty
  line between items or between the blocks of an item; a list is loose (empty lines between
  items and blocks) when a blank line separates two of its items or two blocks of one item. An
  item can hold paragraphs, headings, quotes, lists, code blocks and rules. An empty item shows
  only its marker. A different bullet character or number delimiter starts a new list. An
  ordered list that does not start with 1, or an empty item, cannot interrupt a paragraph.
- **Block quotes:** `>` (optionally followed by a space); each level adds a `│ ` bar (the
  `QUOTE` element). Quotes nest and hold any block; a line without `>` continues the quote's
  paragraph lazily (CommonMark rule), and a blank line ends it.
- **Code blocks:** fenced (backticks or tildes, at least three, indentation of the fence removed
  from the content lines, closed by a fence at least as long, or by the end of the container or
  document) and indented (four spaces or a tab; cannot interrupt a paragraph). The text is never
  parsed and never re-flowed: every source line is one output line, indented by two columns
  and styled with `CODE_BLOCK`; a line wider than the content area is **folded** at the width
  (continuation lines have the same indent). The info string is kept in the block record (it is
  not shown). Empty lines inside the block are kept.
- **Thematic breaks:** `---`, `***`, `___` (three or more, spaces allowed) draw a line of `─`
  as wide as the content area, styled with `RULE`. `Setext` underlines win over a break.
- **Links:** `[text](dest "title")` shows the text in the `LINK` style. `<scheme:...>` and
  `<user@host>` autolinks show the address. `![alt](src)` shows the alt text (plain, no
  styling of its own). Links do not nest. With `SHIORI_LINK_LIST` the target follows as
  ` (target)` in the `LINK_URL` style (not for autolinks, for a text that already is the target,
  or for an empty target). With `SHIORI_OSC8` a link whose target passed validation is wrapped
  in an OSC 8 hyperlink. Reference-style links and link reference definitions are not
  supported (shown as literal text).
- **Not rendered (shown as literal text):** raw HTML, tables, footnotes, entities.

When the margin of a block (quote bars, list markers and indent) would leave fewer than
`SHIORI_MIN_WIDTH` columns for the content, the margin is dropped for that block and its content
is laid out at the full width, so no line is ever wider than `width`.

### Themes

```c
typedef enum {
    SHIORI_EL_TEXT = 0, SHIORI_EL_H1, SHIORI_EL_H2, SHIORI_EL_H3, SHIORI_EL_H4,
    SHIORI_EL_H5, SHIORI_EL_H6, SHIORI_EL_EMPHASIS, SHIORI_EL_STRONG,
    SHIORI_EL_CODE_SPAN,
    SHIORI_EL_CODE_BLOCK,    /* the text of every code block line */
    SHIORI_EL_QUOTE,         /* the quote bar */
    SHIORI_EL_LIST_MARKER,   /* bullets and item numbers */
    SHIORI_EL_RULE,          /* thematic break line */
    SHIORI_EL_LINK,          /* link text and autolinks */
    SHIORI_EL_LINK_URL,      /* the " (target)" of SHIORI_LINK_LIST */
    SHIORI_EL_COUNT          /* later milestones append elements before this */
} shiori_element;

typedef struct { IrodoriStyle style[SHIORI_EL_COUNT]; } ShioriTheme;

ShioriTheme shiori_theme_default(void);
ShioriTheme shiori_theme_plain(void);   /* all styles zero */
```

A theme is a plain value: one Irodori style per element; color-level degrade is Irodori's
(`irodori_render` degrades to `color_level`). The theme is copied at the start of the call. The
style of text is the style of its block (`TEXT`, a heading level or `CODE_BLOCK`) overlaid with
`EMPHASIS`, `STRONG`, `CODE_SPAN`, `LINK` and `LINK_URL` where they apply: attributes are OR-ed,
a non-default fg / bg replaces the one below. The margin pieces (quote bar, list marker) have
their own element; the blanks of a margin are unstyled. Planned elements (strikethrough, table
header / border, task done) arrive with M2. Markup characters (list markers, rules, quote bars,
table borders) may become theme-configurable strings later (open item).

### Sketch: code highlight hook (M2)

```c
typedef struct { size_t offset; size_t len; shiori_element element; } ShioriSpan;

/* Return the number of spans written (>= 0, at most cap) or a negative value to decline.
   The hook produces SPANS over `code`, never escape strings. Offsets are range-checked. */
typedef int (*ShioriHighlightFn)(const char *lang, size_t lang_len,
                                 const char *code, size_t code_len,
                                 ShioriSpan *spans, size_t cap, void *user);
```

How the hook is passed (a field in `ShioriOptions` or a setter) is an open item. The `lang`
argument will come from the info string that M1 already keeps in the block record.

### Option flags

`ShioriOptions.flags` accepts `SHIORI_OSC8` (0x01) and `SHIORI_LINK_LIST` (0x02); any other bit
is `SHIORI_ERR_ARG`. Bit `0x04` is reserved for `SHIORI_PLAIN` (no styling; structure carried by
plain text, M2).

OSC 8 policy (`SHIORI_OSC8`, off by default, independent of `color_level`): a link is wrapped as
`ESC ] 8 ; ; URL ESC \` ... `ESC ] 8 ; ; ESC \` only when its target starts with `http://`,
`https://` or `mailto:` (case-insensitive, something must follow) and is at most
`SHIORI_MAX_URL_LEN` bytes after percent-encoding. The URL put in the sequence is the target
with every byte that is not printable ASCII (and `"`, `<`, `>`, `\`, `^`, `` ` ``, `{`, `|`,
`}`, and a `%` not followed by two hex digits) written as `%XX`, so it can never contain a
control character, ESC, BEL or ST. A link that fails validation shows its text only. The
sequence is closed and reopened on every output line, so a line printed alone leaves no
hyperlink open. The allowlist is fixed in 0.x (not caller-extensible).

### Document structure for readers

```c
typedef struct ShioriDoc ShioriDoc;

typedef struct {
    int level;            /* 1..6 */
    size_t line;          /* 0-based index of the heading's first rendered line */
    size_t src_line;      /* 0-based line in the input */
    const char *text;     /* plain text, NUL-terminated */
    size_t text_len;
} ShioriHeading;

typedef struct {
    size_t line;          /* 0-based rendered line where the link text starts */
    const char *text;     /* display text, plain, whitespace collapsed */
    size_t text_len;
    const char *url;      /* target as written, escapes resolved */
    size_t url_len;
    int allowed;          /* 1: http / https / mailto (OSC 8 eligible), 0: anything else */
} ShioriLink;

int          shiori_doc_open(ShioriDoc **out, const char *md, size_t len, const ShioriOptions *opts);
void         shiori_doc_close(ShioriDoc *doc);
const char  *shiori_doc_text(const ShioriDoc *doc, size_t *len);          /* whole render */
size_t       shiori_doc_line_count(const ShioriDoc *doc);
const char  *shiori_doc_line(const ShioriDoc *doc, size_t i, size_t *len); /* line i, no NUL */
size_t               shiori_doc_heading_count(const ShioriDoc *doc);
const ShioriHeading *shiori_doc_heading(const ShioriDoc *doc, size_t i);   /* outline / TOC */
size_t               shiori_doc_link_count(const ShioriDoc *doc);
const ShioriLink    *shiori_doc_link(const ShioriDoc *doc, size_t i);      /* link table */
```

`shiori_doc_open` takes the same arguments and gives the same errors as `shiori_render`, plus
`SHIORI_ERR_TOO_LONG` for more than `SHIORI_MAX_HEADINGS` headings or `SHIORI_MAX_LINKS` links;
`*out` is NULL on failure and the call leaves nothing allocated. The document holds the text
`shiori_render` would produce for the same input and options.

**Ownership and lifetime:**

- `shiori_doc_open` allocates the document (through Shiori's internal allocator) and copies
  everything it needs: after it returns, `md`, `opts` and the theme may be freed or changed.
- The caller calls `shiori_doc_close` exactly once per successful open (`NULL` is a no-op).
- Every pointer the `shiori_doc_*` functions return (the text, a line, a `ShioriHeading` or
  `ShioriLink` and the strings inside them) belongs to the document and stays valid, unchanged
  and at the same address until `shiori_doc_close`. The caller never frees them.
- The document is immutable after `shiori_doc_open`; concurrent reads are safe. There is no
  global state: distinct documents are independent.
- A document is laid out for one width (and one set of flags, theme and color level). To change
  the width, open a new document from the same Markdown.
- `shiori_doc_line` returns a pointer **into the text** and the line length; the line is not
  NUL-terminated at that length. Use `shiori_doc_text` for the NUL-terminated whole.
- Lines carry the same SGR (and OSC 8) sequences as `shiori_render` output; `ShioriHeading.text`
  and `ShioriLink.text` are plain text without escapes; `ShioriLink.url` holds no control bytes
  (they were replaced by U+FFFD when the input was sanitized) and is **not** percent-encoded.
- `line` of a heading is the first output line of that heading (headings in quotes and lists
  included: the line also shows the margin). `line` of a link is the output line on which the
  first word of its text is placed (the line of the position where an empty text would be).
  Both are exact for the width the document was laid out with.
- Out of range index or `NULL` document: counts are 0, getters return `NULL` (`*len` = 0).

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
| `shiori_render` / `ShioriOptions` / `shiori_options_default` / `shiori_status` | experimental, implemented (v0.1.0; flags in v0.2.0) | Core of the library |
| Limit constants (`SHIORI_MAX_*`, `SHIORI_MIN_WIDTH`, `SHIORI_DEFAULT_WIDTH`) | experimental, implemented (v0.1.0; block / URL / doc caps in v0.2.0) | Values may change in 0.x |
| `ShioriTheme` / `shiori_element` / `shiori_theme_default` / `shiori_theme_plain` | experimental, implemented (v0.1.0; six elements added in v0.2.0) | Element list will grow with M2; enumerator values may change in 0.x |
| `shiori_doc_*` (`ShioriDoc`, outline, link table, lines) | experimental, implemented (v0.2.0) | Needed by reader applications; struct layouts may gain fields in 0.x |
| `SHIORI_OSC8`, `SHIORI_LINK_LIST` | experimental, implemented (v0.2.0) | Bit values may change in 0.x |
| `SHIORI_PLAIN` | experimental, not implemented | Reserved bit 0x04 (M2) |
| Highlight hook (`ShioriHighlightFn`, `ShioriSpan`) | experimental, not implemented | Spans, never escape strings (M2) |
| Version macros | experimental, implemented (v0.1.0) | Names fixed by the shared scheme; checked against CMake by `api_cases` |
| Everything in `src/` | internal | Not part of the contract |

Nothing is `stable` before v1.0.0. `shiori_render` with its options is the obvious core and the
first candidate to be declared stable (M3 API freeze review).

---

## Conventions

- **Prefix:** public symbols use `shiori_` (types `Shiori*`, macros / enumerators `SHIORI_`).
- **Ownership / lifetime:** value options and themes (the theme is copied at the start of the
  call); render writes into caller-owned buffers. `shiori_render` keeps no pointer after it
  returns and frees all working memory before returning. `ShioriDoc` owns a copy of everything
  it exposes (rules above); it never refers to the Markdown or the options it was opened with.
- **Error handling:** functions return `int`: a value >= 0 on success, a negative
  `shiori_status` on failure. Output is bounded by the passed buffer size (never written past
  `dst_sz`). No aborts. Hostile input is never an abort condition: it yields output, a documented
  degradation or an error code.
- **Untrusted input:** the Markdown is treated as untrusted; control characters and escape
  sequences are neutralized (see [security.md](security.md)). Link targets and link text never
  carry raw control or escape sequences into the output. The caller's theme, options and
  highlight spans are trusted values but are range-checked.
- **Limits:** named constants in `shiori/shiori.h` (values in [Decisions](#decisions)). Table
  caps arrive with the feature that needs them (M2); the final values are reviewed in M3.
- **Thread safety:** pure functions over caller data; safe to call concurrently on distinct
  buffers and documents (and on the same document for reads).
- **No hidden global state, no I/O:** Shiori never opens, writes to or restores a terminal, never
  reads files and never touches the network. The caller picks the `irodori_color_level`.
- **Static library only:** source compatibility between tags is the goal (and even that is not
  promised in 0.x); there is no ABI promise.

---

## Compatibility

| Upstream | Works with |
|----------|------------|
| Irodori | >= v0.3.0 (hard); Shiori M0 and M1 alone: >= v0.2.0. Same as the Requires table in [relations.md](relations.md#requires) |

Consumers of the structure API (for example a reader application) need Shiori >= v0.2.0.

Release notes: see CHANGELOG.md in the repo root.

---

## Decisions

Fixed in M0 (v0.1.0) and M1 (v0.2.0). Each was the safest, simplest option that the milestone
needs; later milestones may extend them, and a change in 0.x is allowed but must be recorded
here and in the changelog.

| Decision | Chosen | Why / consequence |
|----------|--------|-------------------|
| **Memory model** | Bounded internal allocation. `shiori_render` allocates working memory (cleaned input, block records, tokens, layout) through three internal functions (`shiori_mem_alloc/realloc/free`), frees all of it before returning, and reports a failed allocation as `SHIORI_ERR_NOMEM` with `dst[0] = '\0'`. Working memory is proportional to the input size, which is capped | Simplest for callers (no scratch sizing). The single allocation seam lets `mem_cases` inject a failure at every allocation |
| **`ShioriDoc` memory model (M1)** | The same internal allocation: `shiori_doc_open` allocates one document that owns copies of the rendered text, a line-offset table, the heading and link records and one string pool; `shiori_doc_close` frees it. The document never refers to the input or the options. Everything is immutable after open | No scratch sizing for the caller and no lifetime coupling to the Markdown, which a viewer usually drops after laying out. Memory is bounded: output <= 16 MiB, string pool <= 16 MiB, records capped by `SHIORI_MAX_HEADINGS` / `SHIORI_MAX_LINKS` |
| **Document API shape (M1)** | One header (`shiori/shiori.h`). A document is laid out for one width and set of options; a different width means a new `shiori_doc_open` (no relayout call). The link table is in document order; heading and link line indexes are exact for that layout. Lines are returned as pointer + length into the document's text | The simplest model a viewer can use: scroll by line index over an immutable array. A relayout call can be added later without breaking this |
| **Default and minimum width** | `SHIORI_DEFAULT_WIDTH` 80 (used when `opts == NULL` and by `shiori_options_default`); accepted range `SHIORI_MIN_WIDTH` 2 .. `SHIORI_MAX_WIDTH` 4096. Anything outside is `SHIORI_ERR_ARG`: no clamping, no "unlimited" value | A 2-column minimum can always hold one wide (2-column) character, so wrapping can always make progress |
| **Default color level** | `IRODORI_COLOR_TRUE` in `shiori_options_default()`; a `color_level` outside the enum is `SHIORI_ERR_ARG` | The theme is truecolor; Irodori degrades it. The caller normally sets the level from its terminal |
| **Flags** | `ShioriOptions.flags` accepts `SHIORI_OSC8` and `SHIORI_LINK_LIST`; any other bit (including the reserved `SHIORI_PLAIN` 0x04) is `SHIORI_ERR_ARG` | Lets M2 add bits without silently ignoring them in older callers |
| **OSC 8 policy (M1)** | Off by default and independent of the color level. Strict allowlist `http://`, `https://`, `mailto:` (case-insensitive, content required; `file:`, `javascript:`, `data:`, `ftp:`, relative and every other scheme are never hyperlinks), fixed in 0.x. The target is percent-encoded (every non-printable-ASCII byte and `"<>\^`{|}`) and the encoded form is capped at `SHIORI_MAX_URL_LEN`; a link that fails shows its text only. Every hyperlink is closed and reopened on each output line | A hyperlink is a capability the caller must ask for; the sequence can never be extended or terminated early by input bytes, and a line printed alone is safe. The output validator in the tests accepts only this exact form |
| **Link and URL limits (M1)** | `SHIORI_MAX_URL_LEN` 2048 bytes for a link destination (and for the encoded OSC 8 target); a destination or title longer than that, or more than 32 nested parentheses in an unbracketed destination, makes the construct not a link: its source text is shown literally, never an error. Link text is bounded only by the input. `SHIORI_MAX_LINKS` / `SHIORI_MAX_HEADINGS` (20000 each) apply to `shiori_doc_open` only and give `SHIORI_ERR_TOO_LONG` | Degrade for syntax, error for sizes (same rule as M0). Bounded scans keep every link attempt linear |
| **Block nesting limits (M1)** | `SHIORI_MAX_BLOCK_DEPTH` 16 for quotes and list items together. A `>` or list marker that would open a deeper container is ordinary paragraph text (degrade, not an error). `SHIORI_MAX_BLOCKS` (1000000 block records) gives `SHIORI_ERR_TOO_LONG` | Bounds the parser stack, the layout margin and the recursion-free flow; the deep text still renders |
| **Reference-style links (M1)** | Not supported in M1: `[text][label]`, `[label]: url` and shortcut references are shown as literal text. They stay on the [roadmap](roadmap.md) | Needs a bounded definition table; not required by the M1 deliverables |
| **Lists and quotes (M1)** | CommonMark container rules (indent, lazy continuation, interrupts, tight and loose lists) over a flat block-record list; markers `•` `◦` `▪` by depth, ordered numbers right-aligned, quote bar `│ `. Margins are dropped, not truncated, when the content would get fewer than `SHIORI_MIN_WIDTH` columns | Familiar behavior; a line never exceeds the width |
| **Code blocks (M1)** | Not re-flowed and not clipped: every source line is one output line indented by two columns and folded at the width. The info string is kept (and not displayed) for the M2 highlight hook. Fenced blocks follow CommonMark (3+ backticks or tildes, closing fence at least as long, unclosed fences end with their container) | Copy-safe content and no data loss; clipping or per-theme policy stays an open item |
| **Images (M1)** | The alt text (plain, built from the inline content of the description) is shown without any style of its own; the target is not shown (no link-list entry, not in the link table) | Simplest safe behavior; options are on the roadmap |
| **Line terminator** | Lines joined by `'\n'`, no trailing newline; blocks separated by one empty line (tight list items by none); empty input gives an empty string. Input `\r\n` and `\r` are normalized to `\n` | An Irodori block; consumers append their own newline |
| **Limit values** | Input 1 MiB (`SHIORI_MAX_INPUT_LEN`, same as Irodori's cap), 100000 lines (`SHIORI_MAX_LINES`), output 16 MiB (`SHIORI_MAX_OUTPUT_LEN`), block records 1000000; all give `SHIORI_ERR_TOO_LONG` and are checked before the work they bound. Emphasis / strong nesting deeper than `SHIORI_MAX_DEPTH` (32) degrades: the deeper delimiters are shown as literal characters, never an error. A backtick run longer than `SHIORI_MAX_CODE_TICKS` (64) is literal text | Errors for sizes (so a caller can tell), degradation for syntax (so hostile nesting cannot fail a render). Table caps arrive with that feature |
| **Unicode classes for emphasis** | Shiori carries compact range tables (`src/shiori_sanitize.c`): Unicode whitespace and an approximation of the punctuation and symbol categories that matter in prose (ASCII punctuation, general punctuation, currency, arrows and math, CJK punctuation, common symbol blocks). CommonMark flanking rules use them | Irodori's tables are width tables only. The approximation is conservative: a rare symbol outside the ranges is treated as a letter (documented in the code) |
| **Splitting long words** | Built from Irodori: the longest prefix that fits is found with `irodori_truncate` on a bounded window, so a clustered unit (combining marks, emoji, flags, joined sequences) is never cut in the middle. If one unit is wider than the line (a long joined emoji sequence on a 2-column line), it is split after a code point, keeping any following zero-width code points with it, so progress is guaranteed and no character is lost or duplicated | No Irodori change and no new minimum tag. Linear time: each step consumes at least one code point and scans a bounded window |
| **Soft breaks, hard breaks** | A soft break (single newline) is a space. A hard break is two or more trailing spaces or a backslash at the end of a line; styles are closed and reopened across it. Trailing spaces at the end of a paragraph are dropped | CommonMark behavior for paragraphs |
| **Tabs** | A tab expands to the next multiple of 4 columns of the source line during sanitizing; four columns of leading indentation start an indented code block (or continue a paragraph); other leading whitespace is stripped and runs of spaces collapse between words | One rule, applied once, before parsing |
| **Raw HTML and unsupported constructs** | Never interpreted. Raw HTML, entities, reference-style links and tables are shown as literal text | Safe default; M2 adds tables |
| **Format characters** | Bidi controls (U+061C, U+200E / U+200F, U+202A..U+202E, U+2066..U+2069) and a BOM at the start are removed; U+2028 / U+2029 become spaces; every other code point that is valid, not a control and not C1 is kept (zero-width joiners and variation selectors are needed for emoji and many scripts) | Removes the code points that can reorder displayed text. Hiding of other invisible characters is a smaller risk and stays an open item |
| **Control characters** | ESC, every C0 control except LF, CR and TAB, DEL and C1 controls (U+0080..U+009F, also as raw bytes) become U+FFFD; so does every byte of invalid UTF-8; NUL is data, not a terminator | Nothing from the input can start a control sequence, in text, link text or link targets |
| **Irodori pin** | `cmake/Dependencies.cmake` pins `IRODORI_TAG` to `v0.3.0` (a real tag), overridable by the cache variable | The repo-wide minimum; one pin for M0..M3 avoids a bump mid-way |
| **Standards** | C17 (C11 on CMake 3.20, which has no C17 flag), no compiler extensions, no POSIX in the library or unit tests; gcc 15 and MSVC | The Chakai Stack conventions |

---

## Open items

Contract-level things not yet decided (flagged, not decided here). The decisions M0 and M1 needed
are in [Decisions](#decisions) above.

- **Trailing-newline option:** `'\n'` separators with no trailing newline is the decision; a
  flag for file-like consumers that want a trailing newline may be wanted.
- **Table caps (M2):** row / column / cell limits and the narrow-width fallback.
- **Code block layout options:** folding is the M1 behavior; clip with ellipsis or a per-theme /
  per-option policy is open (see the roadmap item "Per-element wrap policy").
- **Raw HTML policy beyond literal text:** whether a later option drops it.
- **Conformance metric method:** the Shiori output is terminal text, not HTML, so the spec
  examples need a test-only normalized dump (or a test-only HTML emitter over the parse events)
  to compare against; which subset counts, the v1.0.0 target percentage and how the spec example
  data is vendored (license) are undecided.
- **Relayout call:** whether a later release adds `shiori_doc_relayout(doc, width)` (M1 requires
  a new open) and whether the structure API moves to its own header (`shiori/doc.h`).
- **Hook registration:** passing the highlight callback in `ShioriOptions` versus a setter on the
  doc; what happens when the hook returns overlapping or out-of-range spans.
- **OSC 8 allowlist extension:** whether a caller may extend the scheme allowlist (M1 fixes it).
- **Theme-configurable markup strings** (bullets, quote bar, rule character, table borders) and an
  ASCII-only mode for terminals without box-drawing characters.
- **Other invisible format characters:** zero-width space, word joiner and similar are kept in
  v0.1.0; whether to strip them or show a visible placeholder is decided by M3.
