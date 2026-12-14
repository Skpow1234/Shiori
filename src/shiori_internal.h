/*
 * Internal declarations shared by the Shiori sources and its unit tests.
 * Not a public header: nothing here is part of the contract.
 *
 * Symbols are prefixed shiori_ (functions) / Shiori (types) so they cannot
 * clash with the public API of other libraries; they are still internal.
 */
#ifndef SHIORI_INTERNAL_H
#define SHIORI_INTERNAL_H

#include "shiori/shiori.h"

#include <stddef.h>
#include <stdint.h>

/* Longest word (bytes) laid out as one unit; a longer run of non-space text is
   split at a code point boundary and the pieces are glued (no space). */
#define SHIORI_MAX_WORD_BYTES ((size_t)65536)

/* A styled run is flushed to the output once it reaches this many bytes. */
#define SHIORI_RUN_FLUSH_BYTES ((size_t)131072)

/* ------------------------------------------------------------------ */
/* Memory (shiori_mem.c) - the only place that allocates               */
/* ------------------------------------------------------------------ */

void *shiori_mem_alloc(size_t n);
void *shiori_mem_realloc(void *p, size_t n);
void shiori_mem_free(void *p);

/* ------------------------------------------------------------------ */
/* Growable byte buffer with a hard length limit (shiori_buf.c)        */
/* ------------------------------------------------------------------ */

typedef struct {
    char *data;   /* NULL until the first reserve; data[len] == '\0' once allocated */
    size_t len;
    size_t cap;   /* allocated bytes (>= len + 1 once allocated) */
    size_t limit; /* len may never exceed this */
} ShioriBuf;

void shiori_buf_init(ShioriBuf *b, size_t limit);
void shiori_buf_free(ShioriBuf *b);
/* Make room for `extra` more bytes plus the NUL. SHIORI_ERR_TOO_LONG when
   len + extra would exceed the limit, SHIORI_ERR_NOMEM on allocation failure. */
int shiori_buf_reserve(ShioriBuf *b, size_t extra);
int shiori_buf_append(ShioriBuf *b, const char *s, size_t n);
int shiori_buf_putc(ShioriBuf *b, char c);

/* ------------------------------------------------------------------ */
/* Sanitizer and Unicode helpers (shiori_sanitize.c)                   */
/* ------------------------------------------------------------------ */

/* Strictly decode one UTF-8 sequence from s[0..n), n >= 1. Returns the bytes
   consumed (1..4) and sets *cp, or returns 0 when the bytes at s are not a
   valid, shortest-form, non-surrogate sequence (*cp is then U+FFFD). */
size_t shiori_utf8_decode(const unsigned char *s, size_t n, uint32_t *cp);

/* Unicode classes used by the emphasis flanking rules (small built-in tables). */
int shiori_cp_is_space(uint32_t cp);
int shiori_cp_is_punct(uint32_t cp);

/*
 * Sanitize Markdown input into a freshly allocated, NUL-terminated buffer
 * (*out, *out_len; free with shiori_mem_free). The result is valid UTF-8 and
 * contains only: '\n', printable ASCII, and non-control code points. Details
 * (replacements, dropped bidi controls, tab expansion) are in docs/contract.md.
 * Returns 0 or SHIORI_ERR_ARG / SHIORI_ERR_TOO_LONG / SHIORI_ERR_NOMEM; *out is
 * NULL on failure.
 */
int shiori_sanitize(const char *md, size_t len, char **out, size_t *out_len);

/* ------------------------------------------------------------------ */
/* Theme (shiori_theme.c)                                              */
/* ------------------------------------------------------------------ */

/* A style id packs the block element (SHIORI_EL_TEXT .. SHIORI_EL_H6) and the
   inline flags of the text. */
#define SHIORI_ST_EM 1u
#define SHIORI_ST_STRONG 2u
#define SHIORI_ST_CODE 4u
#define SHIORI_ST_MAKE(base_el, flags) (((unsigned)(base_el) * 8u) + (unsigned)(flags))

IrodoriStyle shiori_theme_compose(const ShioriTheme *theme, unsigned style_id);

/* ------------------------------------------------------------------ */
/* Layout: word wrap and line assembly (shiori_wrap.c)                 */
/* ------------------------------------------------------------------ */

typedef struct {
    size_t end;     /* end offset of the fragment inside the current word */
    unsigned style; /* style id */
} ShioriFrag;

typedef struct {
    ShioriBuf out;  /* the rendered document */
    ShioriBuf run;  /* text of the styled run being collected */
    ShioriBuf word; /* plain text of the word being collected */
    ShioriBuf tmp;  /* scratch for width-correct cuts */
    ShioriFrag *frags;
    size_t nfrag;
    size_t cfrag;
    size_t fcur;
    ShioriTheme theme;
    irodori_color_level level;
    int width;
    unsigned run_style;
    int line_open;     /* a line has been started in `out` */
    int line_has;      /* the current line has content */
    int line_cols;     /* columns used on the current line */
    int pending_space; /* a space waits for the next word on this line */
    unsigned pending_style;
    int any_line;      /* at least one line was written */
    int sep_nl;        /* newlines to write before the next line */
} ShioriLayout;

void shiori_lay_init(ShioriLayout *lay, int width, irodori_color_level level,
                     const ShioriTheme *theme);
void shiori_lay_free(ShioriLayout *lay);
/* Start a block; `tight` = no empty line before it. */
void shiori_lay_begin_block(ShioriLayout *lay, int tight);
int shiori_lay_text(ShioriLayout *lay, unsigned style, const char *s, size_t n);
int shiori_lay_space(ShioriLayout *lay, unsigned style);
int shiori_lay_hard_break(ShioriLayout *lay);
int shiori_lay_end_block(ShioriLayout *lay);

/* ------------------------------------------------------------------ */
/* Inline pass (shiori_inline.c)                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    uint32_t off;
    uint32_t len;  /* original length for a delimiter run */
    uint32_t lc;   /* delimiter chars consumed from the left (as closer) */
    uint32_t rc;   /* delimiter chars consumed from the right (as opener) */
    uint32_t prev; /* delimiter stack links (token indices) */
    uint32_t next;
    uint8_t kind;
    uint8_t ch;
    uint8_t can_open;
    uint8_t can_close;
} ShioriTok;

typedef struct {
    ShioriTok *toks;
    size_t ntok;
    size_t ctok;
    unsigned char *roles;
    size_t crole;
    uint32_t dhead;
    uint8_t no_closer[SHIORI_MAX_CODE_TICKS + 1];
} ShioriInline;

void shiori_inline_init(ShioriInline *ic);
void shiori_inline_free(ShioriInline *ic);
/* Parse the inline content s[0..n) (lines joined by '\n', no leading spaces
   per line) and feed it to the layout; `base_el` is the block element
   (SHIORI_EL_TEXT or a heading level). */
int shiori_inline_render(ShioriInline *ic, ShioriLayout *lay, const char *s, size_t n,
                         unsigned base_el);

/* ------------------------------------------------------------------ */
/* Block pass (shiori_block.c)                                         */
/* ------------------------------------------------------------------ */

/* Run the block pass over sanitized text s[0..n) and lay every block out. */
int shiori_blocks_render(const char *s, size_t n, ShioriLayout *lay);

#endif /* SHIORI_INTERNAL_H */
