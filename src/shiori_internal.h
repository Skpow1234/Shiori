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

/* Flag bits accepted in ShioriOptions.flags. */
#define SHIORI_FLAGS_KNOWN (SHIORI_OSC8 | SHIORI_LINK_LIST)

/* Deepest run of '(' inside an unbracketed link destination. */
#define SHIORI_MAX_PAREN_DEPTH 32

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

/* A style id packs the block base (SHIORI_EL_TEXT .. SHIORI_EL_H6, or
   SHIORI_BASE_CODE_BLOCK) and the inline flags of the text. */
#define SHIORI_ST_EM 1u
#define SHIORI_ST_STRONG 2u
#define SHIORI_ST_CODE 4u
#define SHIORI_ST_LINK 8u
#define SHIORI_ST_URL 16u
#define SHIORI_ST_FLAG_MASK 31u
#define SHIORI_BASE_CODE_BLOCK 7u
#define SHIORI_BASE_RULE 8u
#define SHIORI_ST_MAKE(base_el, flags) (((unsigned)(base_el) * 32u) + (unsigned)(flags))

IrodoriStyle shiori_theme_compose(const ShioriTheme *theme, unsigned style_id);

/* ------------------------------------------------------------------ */
/* Document collector (shiori_doc.c): outline and link table records   */
/* ------------------------------------------------------------------ */

typedef struct {
    ShioriHeading pub;
    size_t text_off; /* in the pool until the document is finalized */
} ShioriHeadRec;

typedef struct {
    ShioriLink pub;
    size_t text_off;
    size_t url_off;
} ShioriLinkRec;

typedef struct {
    ShioriBuf pool;  /* heading texts, link texts, link targets (NUL-terminated each) */
    ShioriHeadRec *heads;
    size_t nheads;
    size_t cheads;
    ShioriLinkRec *links;
    size_t nlinks;
    size_t clinks;
    ShioriBuf htext;  /* plain text of the heading being laid out */
    int cap_heading;  /* the inline pass appends to htext */
} ShioriCollect;

void shiori_collect_init(ShioriCollect *c);
void shiori_collect_free(ShioriCollect *c);
/* Append a record; *idx gets its index. SHIORI_ERR_TOO_LONG past the caps. */
int shiori_collect_add_link(ShioriCollect *c, size_t *idx);
int shiori_collect_add_heading(ShioriCollect *c, int level, size_t line, size_t src_line,
                               const char *text, size_t text_len);
/* Store a string in the pool (NUL-terminated); *off gets its offset. */
int shiori_collect_store(ShioriCollect *c, const char *s, size_t n, size_t *off);

/* ------------------------------------------------------------------ */
/* Links and URLs (shiori_link.c)                                      */
/* ------------------------------------------------------------------ */

/* Parse the tail "(destination [title])" of an inline link; s[i] must be '('.
   Returns the index just after ')' and the destination range (angle brackets
   not included, escapes not resolved) or 0 when it is not a valid tail. The
   scan is bounded: a destination or title longer than SHIORI_MAX_URL_LEN, or
   more than SHIORI_MAX_PAREN_DEPTH nested parentheses, fail. */
size_t shiori_link_tail(const char *s, size_t n, size_t i, size_t *d_off, size_t *d_len);

/* Autolink "<scheme:...>" or "<user@host>" at s[i] == '<'. Returns the index
   after '>' and the content range, or 0. */
size_t shiori_autolink(const char *s, size_t n, size_t i, size_t *c_off, size_t *c_len,
                       int *is_email);

/* Append the destination d[0..n) with backslash escapes resolved. */
int shiori_link_unescape(ShioriBuf *b, const char *d, size_t n);

/* Length of the percent-encoded OSC 8 form of url, or 0 when the scheme is not
   allowlisted (http://, https://, mailto: followed by something) or the encoded
   form is longer than SHIORI_MAX_URL_LEN. Never 0 for an acceptable URL. */
size_t shiori_url_encoded_len(const char *url, size_t n);
/* Append the percent-encoded form (url must have passed shiori_url_encoded_len). */
int shiori_url_encode(ShioriBuf *b, const char *url, size_t n);

/* ------------------------------------------------------------------ */
/* Layout: word wrap and line assembly (shiori_wrap.c)                 */
/* ------------------------------------------------------------------ */

/* Left margin of a block line: quote bars, list markers, indentation. */
#define SHIORI_PIECE_RAW 0xFFu
#define SHIORI_MAX_PIECES (2u * (unsigned)SHIORI_MAX_BLOCK_DEPTH + 2u)

typedef struct {
    char text[16];
    uint8_t len;
    uint8_t cols;
    uint8_t el; /* theme element of the piece, or SHIORI_PIECE_RAW (unstyled) */
} ShioriPiece;

typedef struct {
    ShioriPiece first[SHIORI_MAX_PIECES]; /* first line of the block */
    ShioriPiece rest[SHIORI_MAX_PIECES];  /* every other line */
    unsigned n;
    int cols;
} ShioriPrefix;

typedef struct {
    size_t end;     /* end offset of the fragment inside the current word */
    unsigned style; /* style id */
    uint32_t link;  /* hyperlink id (0 = none) */
} ShioriFrag;

typedef struct {
    size_t off;     /* offset in the current word where a link text begins */
    size_t rec;     /* link record in the collector */
} ShioriMark;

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
    uint32_t flags;
    int total_width;   /* ShioriOptions.width */
    int width;         /* columns available for the current block's content */
    unsigned run_style;
    uint32_t run_link;
    int line_open;     /* a line has been started in `out` */
    int line_has;      /* the current line has content */
    int line_cols;     /* content columns used on the current line */
    int pending_space; /* a space waits for the next word on this line */
    unsigned pending_style;
    uint32_t pending_link;
    int any_line;      /* at least one line was written */
    int sep_blank;     /* an empty line precedes the next line */
    /* block prefix */
    const ShioriPrefix *pre;  /* NULL = no margin */
    const ShioriPrefix *sep;  /* margin of the separator empty line, NULL = none */
    int line_in_block;
    long nl_count;          /* newlines written so far = index of the open line */
    long block_first_line;  /* index of the first line of the current block, -1 if none */
    /* hyperlinks and the outline / link table */
    uint32_t cur_link;      /* hyperlink id of text being added (0 = none) */
    ShioriBuf osc_urls;     /* percent-encoded targets of this block, NUL-terminated each */
    size_t *osc_off;
    size_t n_osc;
    size_t c_osc;
    ShioriCollect *col;     /* NULL when only rendering */
    size_t mark_rec;        /* link record waiting for its first word, or SIZE_MAX */
    ShioriMark *marks;
    size_t nmarks;
    size_t cmarks;
    size_t mcur;            /* first mark of the current word not yet placed */
} ShioriLayout;

void shiori_lay_init(ShioriLayout *lay, int width, irodori_color_level level,
                     const ShioriTheme *theme, uint32_t flags, ShioriCollect *col);
void shiori_lay_free(ShioriLayout *lay);
/* Start a block: `blank` = an empty line goes before it (if anything came
   before); `pre` is its margin (content width = total width - pre->cols; a
   margin that leaves less than SHIORI_MIN_WIDTH columns must not be passed),
   `sep` the margin of that empty line. Both must outlive the block. */
void shiori_lay_begin_block(ShioriLayout *lay, int blank, const ShioriPrefix *pre,
                            const ShioriPrefix *sep);
int shiori_lay_text(ShioriLayout *lay, unsigned style, const char *s, size_t n);
int shiori_lay_space(ShioriLayout *lay, unsigned style);
int shiori_lay_hard_break(ShioriLayout *lay);
int shiori_lay_end_block(ShioriLayout *lay);
/* One verbatim line (code blocks): spaces kept, folded at the content width. */
int shiori_lay_verbatim(ShioriLayout *lay, unsigned style, const char *s, size_t n);
/* A line of `n` copies of the 3-byte character `ch` (the rule). */
int shiori_lay_repeat(ShioriLayout *lay, unsigned style, const char *ch, int n);
/* A line holding only the margin (an empty list item): trailing raw padding is
   dropped. */
int shiori_lay_margin_line(ShioriLayout *lay);
/* Start / end a hyperlink on following text; `rec` is the link record to
   resolve the line of (or SIZE_MAX). url is used only when `osc` != 0. */
int shiori_lay_link_begin(ShioriLayout *lay, size_t rec, const char *url, size_t n, int osc);
void shiori_lay_link_end(ShioriLayout *lay);
/* Number of output lines started so far. */
size_t shiori_lay_line_count(const ShioriLayout *lay);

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
    uint32_t aux;  /* link tokens: index into the link array */
    uint8_t kind;
    uint8_t ch;
    uint8_t can_open;
    uint8_t can_close;
} ShioriTok;

typedef struct {
    uint32_t d_off;  /* destination range in the content (escapes unresolved) */
    uint32_t d_len;
    uint8_t image;
    uint8_t auto_kind; /* 0 inline, 1 autolink, 2 e-mail autolink */
} ShioriInlLink;

typedef struct {
    uint32_t tok;    /* token index of the opener */
    uint32_t dtail;  /* delimiter list tail when the opener was seen */
    uint8_t image;
} ShioriBracket;

typedef struct {
    ShioriTok *toks;
    size_t ntok;
    size_t ctok;
    unsigned char *roles;
    size_t crole;
    uint32_t dhead;
    uint32_t dtail;
    uint8_t no_closer[SHIORI_MAX_CODE_TICKS + 1];
    ShioriBracket *brk;
    size_t nbrk;
    size_t cbrk;
    size_t brk_floor; /* link openers below this index are inactive */
    ShioriInlLink *links;
    size_t nlinks;
    size_t clinks;
    ShioriBuf url;   /* resolved destination of the link being emitted */
    ShioriBuf ltext; /* plain text of the link being emitted */
} ShioriInline;

void shiori_inline_init(ShioriInline *ic);
void shiori_inline_free(ShioriInline *ic);
/* Parse the inline content s[0..n) (lines joined by '\n', no leading spaces
   per line) and feed it to the layout; `base_el` is the block base (SHIORI_EL_TEXT,
   a heading level or SHIORI_BASE_CODE_BLOCK). */
int shiori_inline_render(ShioriInline *ic, ShioriLayout *lay, const char *s, size_t n,
                         unsigned base_el);

/* ------------------------------------------------------------------ */
/* Block pass (shiori_block.c): the document as a list of block records */
/* ------------------------------------------------------------------ */

enum {
    SHIORI_EV_PARA = 1,    /* off / len: text in the arena, line: source line */
    SHIORI_EV_HEADING,     /* level 1..6, off / len, line */
    SHIORI_EV_CODE,        /* level 1 fenced / 0 indented, off / len = body, the info
                              string is the `flags` bytes before `off`, line */
    SHIORI_EV_RULE,        /* line */
    SHIORI_EV_QUOTE_OPEN,
    SHIORI_EV_QUOTE_CLOSE,
    SHIORI_EV_LIST_OPEN,   /* level 1 ordered; off = first number; len = item count;
                              flags bit 0 = loose list (both patched at close) */
    SHIORI_EV_LIST_CLOSE,
    SHIORI_EV_ITEM_OPEN,   /* level 1 ordered; off = the item's number */
    SHIORI_EV_ITEM_CLOSE
};

#define SHIORI_LIST_LOOSE 1u

typedef struct {
    uint8_t kind;
    uint8_t level;
    uint16_t flags;
    uint32_t off;
    uint32_t len;
    uint32_t line;
} ShioriEvent;

typedef struct {
    ShioriEvent *ev;
    size_t n;
    size_t cap;
    ShioriBuf arena; /* text of the leaf blocks */
} ShioriBlocks;

/* Parse sanitized text s[0..n) into block records. Returns 0 or a negative
   shiori_status. The records and the arena are freed by shiori_blocks_free
   (also after a failure). */
int shiori_blocks_parse(ShioriBlocks *b, const char *s, size_t n);
void shiori_blocks_free(ShioriBlocks *b);

/* ------------------------------------------------------------------ */
/* Flow (shiori_flow.c): block records -> laid out lines               */
/* ------------------------------------------------------------------ */

int shiori_flow_render(const ShioriBlocks *b, ShioriLayout *lay, ShioriInline *ic);

/* ------------------------------------------------------------------ */
/* Render core (shiori_render.c)                                       */
/* ------------------------------------------------------------------ */

/* Validate options (as shiori_render does) into *o and the theme into *theme. */
int shiori_check_options(const ShioriOptions *opts, ShioriOptions *o, ShioriTheme *theme);
/* Sanitize, parse and lay out. On success *lay holds the output (the caller
   frees it with shiori_lay_free); on failure everything is already freed. */
int shiori_render_core(ShioriLayout *lay, const char *md, size_t len, const ShioriOptions *o,
                       const ShioriTheme *theme, ShioriCollect *col);

#endif /* SHIORI_INTERNAL_H */
