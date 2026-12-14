/*
 * Flow: walk the block records and lay every block out.
 *
 * A stack mirrors the open containers. For every leaf block the flow builds
 * its margin (quote bars, list markers on the first line of an item, hanging
 * indentation everywhere else), gives the layout the content width that is
 * left, and decides the empty line before the block: one empty line between
 * blocks, except between the blocks of a tight list item and between the
 * items of a tight list. A margin that would leave fewer than SHIORI_MIN_WIDTH
 * columns for the content is dropped for that block (the content is laid out
 * at the full width).
 *
 * One forward loop over the records; the stack depth is bounded by the
 * parser's SHIORI_MAX_BLOCK_DEPTH (plus one list entry per container level).
 */
#include "shiori_internal.h"

#include <string.h>

enum { F_QUOTE = 1, F_LIST, F_ITEM };

#define FLOW_STACK ((size_t)(2u * (unsigned)SHIORI_MAX_BLOCK_DEPTH + 4u))

typedef struct {
    uint8_t kind;
    /* list */
    uint8_t loose;
    uint8_t ordered;
    uint32_t first_number;
    uint32_t items_seen;
    int digits;
    int level;           /* number of lists open below this one */
    /* item */
    uint8_t pending;     /* the marker has not been written yet */
    uint32_t children;   /* blocks started inside the item */
    char marker[16];
    uint8_t marker_len;
    uint8_t marker_cols;
} Entry;

typedef struct {
    Entry st[FLOW_STACK];
    size_t sp;
    int want_blank;
    size_t min_sp;       /* shallowest stack size since the last leaf */
    ShioriPrefix pre;
    ShioriPrefix sep;
} Flow;

static int count_digits(uint64_t v)
{
    int d = 1;

    while (v >= 10u) {
        v /= 10u;
        d++;
    }
    return d;
}

static void set_piece(ShioriPiece *p, const char *text, size_t len, int cols, uint8_t el)
{
    memcpy(p->text, text, len);
    p->text[len] = '\0';
    p->len = (uint8_t)len;
    p->cols = (uint8_t)cols;
    p->el = el;
}

static void set_spaces(ShioriPiece *p, int cols)
{
    char sp[16];
    int i;

    for (i = 0; i < cols && i < 15; i++) {
        sp[i] = ' ';
    }
    set_piece(p, sp, (size_t)i, i, SHIORI_PIECE_RAW);
}

/* Margin of a block inside the first `upto` stack entries. `code` adds the
   two-column indentation of code blocks. */
static void build_prefix(const Flow *f, ShioriPrefix *pre, size_t upto, int code)
{
    size_t i;
    unsigned n = 0;
    int cols = 0;

    for (i = 0; i < upto; i++) {
        const Entry *e = &f->st[i];

        if (e->kind == F_QUOTE) {
            set_piece(&pre->first[n], "\xE2\x94\x82", 3u, 1, (uint8_t)SHIORI_EL_QUOTE);
            pre->rest[n] = pre->first[n];
            n++;
            set_piece(&pre->first[n], " ", 1u, 1, SHIORI_PIECE_RAW);
            pre->rest[n] = pre->first[n];
            n++;
            cols += 2;
        } else if (e->kind == F_ITEM) {
            if (e->pending) {
                set_piece(&pre->first[n], e->marker, e->marker_len, e->marker_cols,
                          (uint8_t)SHIORI_EL_LIST_MARKER);
            } else {
                set_spaces(&pre->first[n], e->marker_cols);
            }
            set_spaces(&pre->rest[n], e->marker_cols);
            n++;
            set_spaces(&pre->first[n], 1);
            set_spaces(&pre->rest[n], 1);
            n++;
            cols += (int)e->marker_cols + 1;
        }
    }
    if (code) {
        set_spaces(&pre->first[n], 2);
        set_spaces(&pre->rest[n], 2);
        n++;
        cols += 2;
    }
    pre->n = n;
    pre->cols = cols;
}

/* A block starts inside the innermost container: inside a tight list item the
   second and later blocks follow the previous one without an empty line. */
static void block_start(Flow *f)
{
    if (f->sp >= 2u && f->st[f->sp - 1u].kind == F_ITEM) {
        Entry *item = &f->st[f->sp - 1u];

        if (!f->st[f->sp - 2u].loose && item->children > 0u) {
            f->want_blank = 0;
        }
        item->children++;
    }
}

static void clear_pending(Flow *f)
{
    size_t i;

    for (i = 0; i < f->sp; i++) {
        f->st[i].pending = 0;
    }
}

/* Start a block in the layout: margins, content width, empty line before. */
static void begin(Flow *f, ShioriLayout *lay, int code)
{
    int flat;

    build_prefix(f, &f->pre, f->sp, code);
    flat = f->pre.cols + SHIORI_MIN_WIDTH > lay->total_width;
    if (flat) {
        f->pre.n = 0;
        f->pre.cols = 0;
    }
    if (f->want_blank && !flat) {
        build_prefix(f, &f->sep, f->min_sp < f->sp ? f->min_sp : f->sp, 0);
    } else {
        f->sep.n = 0;
        f->sep.cols = 0;
    }
    shiori_lay_begin_block(lay, f->want_blank, f->pre.n > 0u ? &f->pre : NULL,
                           f->sep.n > 0u ? &f->sep : NULL);
}

static void after_leaf(Flow *f, ShioriLayout *lay)
{
    if (lay->block_first_line >= 0) {
        clear_pending(f);
    }
    f->want_blank = 1;
    f->min_sp = f->sp;
}

static int push(Flow *f, uint8_t kind)
{
    Entry *e;

    if (f->sp >= FLOW_STACK) {
        return SHIORI_ERR_TOO_LONG; /* cannot happen: the parser bounds the depth */
    }
    e = &f->st[f->sp++];
    memset(e, 0, sizeof *e);
    e->kind = kind;
    return 0;
}

static void pop(Flow *f)
{
    if (f->sp > 0u) {
        f->sp--;
    }
    if (f->sp < f->min_sp) {
        f->min_sp = f->sp;
    }
}

static int open_list(Flow *f, const ShioriEvent *ev)
{
    Entry *e;
    int rc;
    int lists = 0;
    size_t i;

    block_start(f);
    for (i = 0; i < f->sp; i++) {
        if (f->st[i].kind == F_LIST) {
            lists++;
        }
    }
    rc = push(f, F_LIST);
    if (rc < 0) {
        return rc;
    }
    e = &f->st[f->sp - 1u];
    e->ordered = ev->level;
    e->loose = (uint8_t)((ev->flags & SHIORI_LIST_LOOSE) != 0u);
    e->first_number = ev->off;
    e->level = lists;
    e->digits = count_digits((uint64_t)ev->off + (uint64_t)(ev->len > 0u ? ev->len - 1u : 0u));
    return 0;
}

static int open_item(Flow *f)
{
    Entry *list;
    Entry *e;
    int rc;

    if (f->sp == 0u || f->st[f->sp - 1u].kind != F_LIST) {
        return SHIORI_ERR_ARG; /* cannot happen: items live in lists */
    }
    list = &f->st[f->sp - 1u];
    if (!list->loose && list->items_seen > 0u) {
        f->want_blank = 0;
    }
    rc = push(f, F_ITEM);
    if (rc < 0) {
        return rc;
    }
    list = &f->st[f->sp - 2u];
    e = &f->st[f->sp - 1u];
    e->pending = 1;
    if (list->ordered) {
        uint64_t num = (uint64_t)list->first_number + (uint64_t)list->items_seen;
        char digits[24];
        int nd = 0;
        int pad;
        size_t k = 0;

        do {
            digits[nd++] = (char)('0' + (int)(num % 10u));
            num /= 10u;
        } while (num > 0u && nd < 20);
        for (pad = list->digits - nd; pad > 0 && k < 11u; pad--) {
            e->marker[k++] = ' ';
        }
        while (nd > 0 && k < 14u) {
            e->marker[k++] = digits[--nd];
        }
        e->marker[k++] = '.';
        e->marker_len = (uint8_t)k;
        e->marker_cols = (uint8_t)k;
    } else {
        static const char *const bullets[3] = {"\xE2\x80\xA2", "\xE2\x97\xA6", "\xE2\x96\xAA"};
        const char *bch = bullets[list->level % 3];

        memcpy(e->marker, bch, 3u);
        e->marker[3] = '\0';
        e->marker_len = 3u;
        e->marker_cols = 1u;
    }
    list->items_seen++;
    return 0;
}

static int emit_code(Flow *f, ShioriLayout *lay, const ShioriBlocks *b, const ShioriEvent *ev)
{
    const char *s = b->arena.data + ev->off;
    size_t n = ev->len;
    size_t pos = 0;
    int rc;

    if (n == 0u) {
        return 0;
    }
    block_start(f);
    begin(f, lay, 1);
    while (pos <= n) {
        const char *nl = (const char *)memchr(s + pos, '\n', n - pos);
        size_t ll = nl != NULL ? (size_t)(nl - (s + pos)) : n - pos;

        rc = shiori_lay_verbatim(lay, SHIORI_ST_MAKE(SHIORI_BASE_CODE_BLOCK, 0u), s + pos, ll);
        if (rc < 0) {
            return rc;
        }
        pos += ll + 1u;
    }
    after_leaf(f, lay);
    return 0;
}

static int emit_text_block(Flow *f, ShioriLayout *lay, ShioriInline *ic, const ShioriBlocks *b,
                           const ShioriEvent *ev)
{
    unsigned base = ev->kind == SHIORI_EV_HEADING ? (unsigned)ev->level : (unsigned)SHIORI_EL_TEXT;
    ShioriCollect *col = lay->col;
    int heading = ev->kind == SHIORI_EV_HEADING && col != NULL;
    int rc;

    if (ev->len == 0u) {
        return 0;
    }
    block_start(f);
    begin(f, lay, 0);
    if (heading) {
        col->htext.len = 0;
        if (col->htext.data != NULL) {
            col->htext.data[0] = '\0';
        }
        col->cap_heading = 1;
    }
    rc = shiori_inline_render(ic, lay, b->arena.data + ev->off, ev->len, base);
    if (heading) {
        col->cap_heading = 0;
    }
    if (rc < 0) {
        return rc;
    }
    rc = shiori_lay_end_block(lay);
    if (rc < 0) {
        return rc;
    }
    if (heading && lay->block_first_line >= 0) {
        while (col->htext.len > 0u && col->htext.data[col->htext.len - 1u] == ' ') {
            col->htext.len--;
        }
        rc = shiori_collect_add_heading(col, (int)ev->level, (size_t)lay->block_first_line,
                                        (size_t)ev->line,
                                        col->htext.data == NULL ? "" : col->htext.data,
                                        col->htext.len);
        if (rc < 0) {
            return rc;
        }
    }
    after_leaf(f, lay);
    return 0;
}

int shiori_flow_render(const ShioriBlocks *b, ShioriLayout *lay, ShioriInline *ic)
{
    Flow *f = (Flow *)shiori_mem_alloc(sizeof *f);
    size_t i;
    int rc = 0;

    if (f == NULL) {
        return SHIORI_ERR_NOMEM;
    }
    memset(f, 0, sizeof *f);

    for (i = 0; i < b->n && rc >= 0; i++) {
        const ShioriEvent *ev = &b->ev[i];

        switch (ev->kind) {
        case SHIORI_EV_PARA:
        case SHIORI_EV_HEADING:
            rc = emit_text_block(f, lay, ic, b, ev);
            break;
        case SHIORI_EV_CODE:
            rc = emit_code(f, lay, b, ev);
            break;
        case SHIORI_EV_RULE:
            block_start(f);
            begin(f, lay, 0);
            rc = shiori_lay_repeat(lay, SHIORI_ST_MAKE(SHIORI_BASE_RULE, 0u), "\xE2\x94\x80",
                                   lay->width);
            if (rc >= 0) {
                after_leaf(f, lay);
            }
            break;
        case SHIORI_EV_QUOTE_OPEN:
            block_start(f);
            rc = push(f, F_QUOTE);
            break;
        case SHIORI_EV_LIST_OPEN:
            rc = open_list(f, ev);
            break;
        case SHIORI_EV_ITEM_OPEN:
            rc = open_item(f);
            break;
        case SHIORI_EV_ITEM_CLOSE:
            if (f->sp > 0u && f->st[f->sp - 1u].pending) {
                /* an item without content: its marker on a line of its own */
                begin(f, lay, 0);
                rc = shiori_lay_margin_line(lay);
                if (rc >= 0) {
                    after_leaf(f, lay);
                }
            }
            pop(f);
            break;
        case SHIORI_EV_QUOTE_CLOSE:
        case SHIORI_EV_LIST_CLOSE:
            pop(f);
            break;
        default:
            break;
        }
    }
    shiori_mem_free(f);
    return rc < 0 ? rc : 0;
}
