/*
 * Shiori - Markdown subset to wrapped, styled, sanitized terminal text
 * (C17, static library).
 *
 * Pure functions over caller-owned buffers: no terminal I/O, no file or
 * network access, no hidden global state. See docs/contract.md for the API
 * contract and docs/architecture.md for the design.
 *
 * Status: v0.2.0 (M1: paragraphs, ATX / setext headings, emphasis, strong, code
 * spans, breaks, escapes, word wrap, lists, block quotes, code blocks, thematic
 * breaks, links, images as alt text, optional OSC 8 hyperlinks, link list mode,
 * and the document-structure API shiori_doc_*).
 * Experimental until v1.0.0.
 */
#ifndef SHIORI_SHIORI_H
#define SHIORI_SHIORI_H

#include "irodori/irodori.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Keep in sync with project(Shiori VERSION ...) in CMakeLists.txt
   (checked by the api_cases test). */
#define SHIORI_VERSION_MAJOR 0
#define SHIORI_VERSION_MINOR 2
#define SHIORI_VERSION_PATCH 0

/* ------------------------------------------------------------------ */
/* Limits and status codes                                             */
/* ------------------------------------------------------------------ */

/* Longest Markdown input (bytes) shiori_render accepts. Longer input is
   rejected with SHIORI_ERR_TOO_LONG before anything is scanned. */
#define SHIORI_MAX_INPUT_LEN ((size_t)1048576)

/* Most source lines (after CR / CRLF are normalized to LF) in one input;
   more is SHIORI_ERR_TOO_LONG. */
#define SHIORI_MAX_LINES 100000

/* Longest rendered output (bytes, excluding the NUL). If rendering would
   produce more, shiori_render returns SHIORI_ERR_TOO_LONG. */
#define SHIORI_MAX_OUTPUT_LEN ((size_t)16777216)

/* Accepted range of ShioriOptions.width, and the width used by default. A
   width below SHIORI_MIN_WIDTH could not hold a wide (2-column) character. */
#define SHIORI_MIN_WIDTH 2
#define SHIORI_MAX_WIDTH 4096
#define SHIORI_DEFAULT_WIDTH 80

/* Deepest nesting of emphasis / strong spans that is styled. Matched pairs
   nested deeper are shown as literal delimiter characters. */
#define SHIORI_MAX_DEPTH 32

/* Longest backtick run that can open or close a code span. Longer runs are
   literal text. */
#define SHIORI_MAX_CODE_TICKS 64

/* Deepest nesting of block containers (block quotes and list items together).
   A quote marker or list marker that would open a deeper container is shown
   as literal text. */
#define SHIORI_MAX_BLOCK_DEPTH 16

/* Longest link destination (bytes, as written between the parentheses or the
   angle brackets, and also the longest percent-encoded OSC 8 target). A link
   with a longer destination is not a link: its source text is shown literally. */
#define SHIORI_MAX_URL_LEN 2048

/* Most block records (leaf blocks, container opens and closes) in one input;
   more is SHIORI_ERR_TOO_LONG. */
#define SHIORI_MAX_BLOCKS ((size_t)1000000)

/* shiori_doc_open only: most headings and most links one document may record;
   more is SHIORI_ERR_TOO_LONG (shiori_render has no such cap). */
#define SHIORI_MAX_HEADINGS 20000
#define SHIORI_MAX_LINKS 20000

/* Functions returning int return a value >= 0 on success (bytes written or
   required) and one of these negative values on failure. The values match
   irodori_status for the same conditions. */
typedef enum {
    SHIORI_OK = 0,
    SHIORI_ERR_ARG = -1,      /* NULL / invalid argument or option */
    SHIORI_ERR_BUFFER = -2,   /* output does not fit in dst */
    SHIORI_ERR_TOO_LONG = -3, /* input or output over a documented limit */
    SHIORI_ERR_NOMEM = -4     /* internal working memory could not be allocated */
} shiori_status;

/* ------------------------------------------------------------------ */
/* Theme                                                               */
/* ------------------------------------------------------------------ */

/* Elements that carry a style. Later milestones append elements before
   SHIORI_EL_COUNT. */
typedef enum {
    SHIORI_EL_TEXT = 0,
    SHIORI_EL_H1,
    SHIORI_EL_H2,
    SHIORI_EL_H3,
    SHIORI_EL_H4,
    SHIORI_EL_H5,
    SHIORI_EL_H6,
    SHIORI_EL_EMPHASIS,
    SHIORI_EL_STRONG,
    SHIORI_EL_CODE_SPAN,
    SHIORI_EL_CODE_BLOCK, /* every line of a fenced or indented code block */
    SHIORI_EL_QUOTE,      /* the quote bar */
    SHIORI_EL_LIST_MARKER, /* bullets and item numbers */
    SHIORI_EL_RULE,       /* thematic break line */
    SHIORI_EL_LINK,       /* link text (also autolinks) */
    SHIORI_EL_LINK_URL,   /* the "(target)" added by SHIORI_LINK_LIST */
    SHIORI_EL_COUNT
} shiori_element;

/* One Irodori style per element. The style of text is the style of its block
   (TEXT, a heading level or CODE_BLOCK) overlaid with EMPHASIS, STRONG,
   CODE_SPAN, LINK and LINK_URL when those apply: attrs are OR-ed, a
   non-default fg / bg replaces the one below. */
typedef struct {
    IrodoriStyle style[SHIORI_EL_COUNT];
} ShioriTheme;

/* The built-in theme (truecolor values; degraded to the requested level by
   Irodori) and a theme with every style plain (all zero). */
ShioriTheme shiori_theme_default(void);
ShioriTheme shiori_theme_plain(void);

/* ------------------------------------------------------------------ */
/* Options and render                                                  */
/* ------------------------------------------------------------------ */

/* ShioriOptions.flags bits. Any other bit is SHIORI_ERR_ARG (bit 0x04 is
   reserved for SHIORI_PLAIN in a later milestone). */

/* Emit OSC 8 hyperlinks for links whose target passed validation: scheme
   http, https or mailto (case-insensitive), at most SHIORI_MAX_URL_LEN bytes
   after percent-encoding every byte that is not printable ASCII. A link that
   fails validation shows its text only. Off by default. Independent of
   color_level. Every hyperlink is opened and closed on the same output line. */
#define SHIORI_OSC8 0x01u

/* Show the real target after each link text as " (target)" (styled with
   SHIORI_EL_LINK_URL), unless the text already is the target. Off by default. */
#define SHIORI_LINK_LIST 0x02u

typedef struct {
    int width;                  /* target columns, SHIORI_MIN_WIDTH..SHIORI_MAX_WIDTH */
    const ShioriTheme *theme;   /* NULL = shiori_theme_default() */
    irodori_color_level color_level; /* Irodori's enum; the caller maps its terminal's level */
    uint32_t flags;             /* SHIORI_OSC8 | SHIORI_LINK_LIST; other bits: SHIORI_ERR_ARG */
} ShioriOptions;

/* The options used when opts == NULL: width SHIORI_DEFAULT_WIDTH, default
   theme, IRODORI_COLOR_TRUE, flags 0. */
ShioriOptions shiori_options_default(void);

/*
 * Render Markdown (`md`, `len` bytes; NUL not required; md == NULL only with
 * len == 0) into `dst`, NUL-terminated.
 *
 * - Output: lines separated by '\n' with no trailing '\n' (an Irodori block);
 *   blocks are separated by one empty line. Every line is at most `width`
 *   columns (irodori_width) and self-contained: styles (and hyperlinks) are
 *   closed at the end of the line and reopened on the next. The only escape
 *   sequences in the output are SGR sequences generated through
 *   irodori_render and, with SHIORI_OSC8, validated OSC 8 hyperlinks; nothing
 *   from `md` can become a control sequence (see docs/security.md).
 * - Buffer rules as irodori_fit: all-or-nothing (on failure dst[0] = '\0'
 *   when dst_sz > 0 and nothing partial is left), size query with
 *   dst == NULL && dst_sz == 0 (returns the length needed, excluding the NUL).
 *   `dst` must not overlap `md`.
 * - opts == NULL means shiori_options_default().
 *
 * Returns the bytes written (excluding the NUL) or a negative shiori_status:
 *   SHIORI_ERR_ARG       dst == NULL with dst_sz != 0, md == NULL with len != 0,
 *                        width outside the accepted range, color_level outside
 *                        the enum, unknown flag bits
 *   SHIORI_ERR_BUFFER    dst != NULL with dst_sz == 0, or output too big for dst
 *   SHIORI_ERR_TOO_LONG  len > SHIORI_MAX_INPUT_LEN, more than SHIORI_MAX_LINES
 *                        lines, more than SHIORI_MAX_BLOCKS block records, or
 *                        output longer than SHIORI_MAX_OUTPUT_LEN
 *   SHIORI_ERR_NOMEM     working memory could not be allocated (it is bounded
 *                        and always freed before returning)
 */
int shiori_render(char *dst, size_t dst_sz, const char *md, size_t len,
                  const ShioriOptions *opts);

/* ------------------------------------------------------------------ */
/* Document structure (for reader applications)                        */
/* ------------------------------------------------------------------ */

/* A rendered document: the lines shiori_render would produce for the same
   input and options, plus the heading outline and the link table.

   Ownership and lifetime: shiori_doc_open allocates the document and copies
   everything it needs, so `md` and `opts` (and its theme) may be freed or
   changed as soon as it returns. The caller must call shiori_doc_close
   exactly once. Every pointer a shiori_doc_* function returns (lines, the
   text, ShioriHeading / ShioriLink records and the strings inside them) is
   owned by the document and valid until shiori_doc_close; nothing is
   modified after shiori_doc_open, so concurrent reads are safe. There is no
   global state; distinct documents are independent. A document is laid out
   for one width: to change width (or flags / theme / color level) open a new
   document. */
typedef struct ShioriDoc ShioriDoc;

typedef struct {
    int level;            /* 1..6 */
    size_t line;          /* index (0-based) of the heading's first rendered line */
    size_t src_line;      /* 0-based line in the input (CR / CRLF counted as one break) */
    const char *text;     /* plain text of the heading, NUL-terminated, never NULL */
    size_t text_len;      /* strlen(text) */
} ShioriHeading;

typedef struct {
    size_t line;          /* index (0-based) of the rendered line where the link text starts */
    const char *text;     /* display text (plain, whitespace collapsed), NUL-terminated */
    size_t text_len;
    const char *url;      /* target as written (escapes resolved), NUL-terminated */
    size_t url_len;
    int allowed;          /* 1: scheme http / https / mailto and OSC 8 eligible; 0: anything else */
} ShioriLink;

/* Parse and lay out `md` for `opts` (same arguments, limits and errors as
   shiori_render, plus SHIORI_ERR_TOO_LONG for more than SHIORI_MAX_HEADINGS
   headings or SHIORI_MAX_LINKS links). `out` must not be NULL: *out is set
   to the new document, or to NULL on failure. Returns 0 or a negative
   shiori_status. */
int shiori_doc_open(ShioriDoc **out, const char *md, size_t len, const ShioriOptions *opts);

/* Free a document and everything it owns. doc == NULL is a no-op. */
void shiori_doc_close(ShioriDoc *doc);

/* Rendered lines. The whole text is the shiori_render output (NUL-terminated,
   '\n' between lines, no trailing newline); *len (if not NULL) gets its
   length. A NULL doc gives NULL / 0. An empty document has 0 lines. */
const char *shiori_doc_text(const ShioriDoc *doc, size_t *len);
size_t shiori_doc_line_count(const ShioriDoc *doc);
/* Line i (0-based): a pointer into the text and its length (*len, if not NULL).
   The line is NOT NUL-terminated at *len (a '\n' or the final NUL follows).
   Out of range or NULL doc: NULL and *len = 0. */
const char *shiori_doc_line(const ShioriDoc *doc, size_t i, size_t *len);

/* Outline (headings in document order) and link table (links in document
   order). Out of range or NULL doc: count 0 / NULL. */
size_t shiori_doc_heading_count(const ShioriDoc *doc);
const ShioriHeading *shiori_doc_heading(const ShioriDoc *doc, size_t i);
size_t shiori_doc_link_count(const ShioriDoc *doc);
const ShioriLink *shiori_doc_link(const ShioriDoc *doc, size_t i);

#ifdef __cplusplus
}
#endif

#endif /* SHIORI_SHIORI_H */
