/*
 * Shiori - Markdown subset to wrapped, styled, sanitized terminal text
 * (C17, static library).
 *
 * Pure functions over caller-owned buffers: no terminal I/O, no file or
 * network access, no hidden global state. See docs/contract.md for the API
 * contract and docs/architecture.md for the design.
 *
 * Status: v0.1.0 (M0: paragraphs, ATX / setext headings, emphasis, strong, code
 * spans, breaks, backslash escapes, word wrap, default theme, sanitizer).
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
#define SHIORI_VERSION_MINOR 1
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
    SHIORI_EL_COUNT
} shiori_element;

/* One Irodori style per element. The style of text is the style of its block
   (TEXT or a heading level) overlaid with EMPHASIS, STRONG and CODE_SPAN when
   those apply: attrs are OR-ed, a non-default fg / bg replaces the one below. */
typedef struct {
    IrodoriStyle style[SHIORI_EL_COUNT];
} ShioriTheme;

/* The built-in theme (truecolor values; degraded to the requested level by
   Irodori) and a theme with every style plain (all zero). */
ShioriTheme shiori_theme_default(void);
ShioriTheme shiori_theme_plain(void);

/* ------------------------------------------------------------------ */
/* Render                                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    int width;                  /* target columns, SHIORI_MIN_WIDTH..SHIORI_MAX_WIDTH */
    const ShioriTheme *theme;   /* NULL = shiori_theme_default() */
    irodori_color_level color_level; /* Irodori's enum; the caller maps its terminal's level */
    uint32_t flags;             /* reserved: must be 0 in v0.1.0 (other bits: SHIORI_ERR_ARG) */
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
 *   columns (irodori_width) and self-contained: styles are closed at the end
 *   of the line and reopened on the next. The only escape sequences in the
 *   output are SGR sequences generated through irodori_render; nothing from
 *   `md` can become a control sequence (see docs/security.md).
 * - Buffer rules as irodori_fit: all-or-nothing (on failure dst[0] = '\0'
 *   when dst_sz > 0 and nothing partial is left), size query with
 *   dst == NULL && dst_sz == 0 (returns the length needed, excluding the NUL).
 *   `dst` must not overlap `md`.
 * - opts == NULL means shiori_options_default().
 *
 * Returns the bytes written (excluding the NUL) or a negative shiori_status:
 *   SHIORI_ERR_ARG       dst == NULL with dst_sz != 0, md == NULL with len != 0,
 *                        width outside the accepted range, color_level outside
 *                        the enum, non-zero flags
 *   SHIORI_ERR_BUFFER    dst != NULL with dst_sz == 0, or output too big for dst
 *   SHIORI_ERR_TOO_LONG  len > SHIORI_MAX_INPUT_LEN, more than SHIORI_MAX_LINES
 *                        lines, or output longer than SHIORI_MAX_OUTPUT_LEN
 *   SHIORI_ERR_NOMEM     working memory could not be allocated (it is bounded
 *                        and always freed before returning)
 */
int shiori_render(char *dst, size_t dst_sz, const char *md, size_t len,
                  const ShioriOptions *opts);

#ifdef __cplusplus
}
#endif

#endif /* SHIORI_SHIORI_H */
