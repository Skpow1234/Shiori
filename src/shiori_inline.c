/*
 * Inline pass: emphasis, strong, code spans, links, images (as alt text),
 * autolinks, hard / soft breaks and backslash escapes over the content of one
 * leaf block.
 *
 * The content is tokenized in one forward scan (code spans and escapes are
 * resolved there; `*` / `_` runs become delimiter tokens with CommonMark
 * flanking flags; `[` and `![` go on a bracket stack and a `]` followed by a
 * valid "(destination)" tail turns the pair into link tokens). Emphasis is
 * resolved with the delimiter-stack algorithm and its per-class "openers
 * bottom" bound, which records for every delimiter character whether it
 * opens / closes a span (a `roles` byte per content byte); inside a link the
 * algorithm runs over the link text only, when the link closes, and then
 * drops the delimiters it leaves, so nothing pairs across a link boundary. A
 * final walk feeds styled text to the layout.
 *
 * Time and memory are linear in the content size: no recursion, no
 * backtracking, no per-opener rescans (a failed code span search is cached per
 * run length, link openers are deactivated with one index, every destination,
 * title and autolink scan is length-capped).
 */
#include "shiori_internal.h"

#include <string.h>

#define NONE ((uint32_t)0xFFFFFFFFu)
#define NO_REC ((size_t)-1)

enum {
    TK_TEXT = 0,
    TK_CODE,
    TK_SOFT,
    TK_HARD,
    TK_DELIM,
    TK_BRACKET,   /* "[" or "![" that did not become a link: literal */
    TK_LINK_OPEN,
    TK_LINK_CLOSE,
    TK_IMG_OPEN,
    TK_IMG_CLOSE,
    TK_AUTO       /* autolink: off / len = the content */
};
enum { R_LIT = 0, R_EM_OPEN, R_EM_CLOSE, R_ST_OPEN, R_ST_CLOSE };

void shiori_inline_init(ShioriInline *ic)
{
    memset(ic, 0, sizeof *ic);
    ic->dhead = NONE;
    ic->dtail = NONE;
    shiori_buf_init(&ic->url, SHIORI_MAX_INPUT_LEN * 4u);
    shiori_buf_init(&ic->ltext, SHIORI_MAX_INPUT_LEN * 4u);
}

void shiori_inline_free(ShioriInline *ic)
{
    shiori_mem_free(ic->toks);
    shiori_mem_free(ic->roles);
    shiori_mem_free(ic->brk);
    shiori_mem_free(ic->links);
    shiori_buf_free(&ic->url);
    shiori_buf_free(&ic->ltext);
    ic->toks = NULL;
    ic->roles = NULL;
    ic->brk = NULL;
    ic->links = NULL;
    ic->ntok = 0;
    ic->ctok = 0;
    ic->crole = 0;
    ic->nbrk = 0;
    ic->cbrk = 0;
    ic->nlinks = 0;
    ic->clinks = 0;
}

static int is_ascii_punct(unsigned char c)
{
    return (c >= 0x21u && c <= 0x2Fu) || (c >= 0x3Au && c <= 0x40u) ||
           (c >= 0x5Bu && c <= 0x60u) || (c >= 0x7Bu && c <= 0x7Eu);
}

static int tok_push(ShioriInline *ic, uint8_t kind, size_t off, size_t len)
{
    ShioriTok *t;

    if (ic->ntok == ic->ctok) {
        size_t new_cap = ic->ctok == 0u ? 64u : ic->ctok * 2u;
        ShioriTok *p;

        if (new_cap > ((size_t)-1) / sizeof *p) {
            return SHIORI_ERR_NOMEM;
        }
        p = (ShioriTok *)shiori_mem_realloc(ic->toks, new_cap * sizeof *p);
        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        ic->toks = p;
        ic->ctok = new_cap;
    }
    t = &ic->toks[ic->ntok++];
    memset(t, 0, sizeof *t);
    t->off = (uint32_t)off;
    t->len = (uint32_t)len;
    t->prev = NONE;
    t->next = NONE;
    t->kind = kind;
    return 0;
}

static int flush_text(ShioriInline *ic, size_t from, size_t to)
{
    if (from < to) {
        return tok_push(ic, TK_TEXT, from, to - from);
    }
    return 0;
}

static int brk_push(ShioriInline *ic, uint32_t tok, int image)
{
    ShioriBracket *b;

    if (ic->nbrk == ic->cbrk) {
        size_t new_cap = ic->cbrk == 0u ? 16u : ic->cbrk * 2u;
        ShioriBracket *p =
            (ShioriBracket *)shiori_mem_realloc(ic->brk, new_cap * sizeof *p);

        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        ic->brk = p;
        ic->cbrk = new_cap;
    }
    b = &ic->brk[ic->nbrk++];
    b->tok = tok;
    b->dtail = ic->dtail;
    b->image = (uint8_t)(image ? 1 : 0);
    return 0;
}

static int link_push(ShioriInline *ic, size_t d_off, size_t d_len, int image, int auto_kind,
                     uint32_t *idx)
{
    ShioriInlLink *l;

    if (ic->nlinks == ic->clinks) {
        size_t new_cap = ic->clinks == 0u ? 8u : ic->clinks * 2u;
        ShioriInlLink *p =
            (ShioriInlLink *)shiori_mem_realloc(ic->links, new_cap * sizeof *p);

        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        ic->links = p;
        ic->clinks = new_cap;
    }
    *idx = (uint32_t)ic->nlinks;
    l = &ic->links[ic->nlinks++];
    l->d_off = (uint32_t)d_off;
    l->d_len = (uint32_t)d_len;
    l->image = (uint8_t)(image ? 1 : 0);
    l->auto_kind = (uint8_t)auto_kind;
    return 0;
}

/* Code point before s[i] (i > 0) / at s[i] (i < n). */
static uint32_t cp_before(const char *s, size_t i)
{
    size_t j = i - 1u;
    uint32_t cp;
    int back = 0;

    while (j > 0u && ((unsigned char)s[j] & 0xC0u) == 0x80u && back < 3) {
        j--;
        back++;
    }
    (void)shiori_utf8_decode((const unsigned char *)s + j, i - j, &cp);
    return cp;
}

static uint32_t cp_at(const char *s, size_t i, size_t n)
{
    uint32_t cp;

    (void)shiori_utf8_decode((const unsigned char *)s + i, n - i, &cp);
    return cp;
}

static int is_ws(uint32_t cp)
{
    return cp == '\n' || cp == ' ' || shiori_cp_is_space(cp);
}

/* Flanking flags of the run s[i..j) of `ch`. */
static void flanking(const char *s, size_t n, size_t i, size_t j, char ch, int *can_open,
                     int *can_close)
{
    int before_ws = 1;
    int before_punct = 0;
    int after_ws = 1;
    int after_punct = 0;
    int left;
    int right;

    if (i > 0u) {
        uint32_t b = cp_before(s, i);

        before_ws = is_ws(b);
        before_punct = !before_ws && shiori_cp_is_punct(b);
    }
    if (j < n) {
        uint32_t a = cp_at(s, j, n);

        after_ws = is_ws(a);
        after_punct = !after_ws && shiori_cp_is_punct(a);
    }
    left = !after_ws && (!after_punct || before_ws || before_punct);
    right = !before_ws && (!before_punct || after_ws || after_punct);
    if (ch == '*') {
        *can_open = left;
        *can_close = right;
    } else {
        *can_open = left && (!right || before_punct);
        *can_close = right && (!left || after_punct);
    }
}

static void unlink_delim(ShioriInline *ic, uint32_t idx)
{
    uint32_t p = ic->toks[idx].prev;
    uint32_t nx = ic->toks[idx].next;

    if (p != NONE) {
        ic->toks[p].next = nx;
    } else {
        ic->dhead = nx;
    }
    if (nx != NONE) {
        ic->toks[nx].prev = p;
    }
}

/* CommonMark "process emphasis" over the delimiters after `lower` (NONE = all),
   recording the result as roles per byte. */
static void process_emphasis(ShioriInline *ic, uint32_t lower)
{
    uint32_t bottom[2][2][3];
    uint32_t closer = lower == NONE ? ic->dhead : ic->toks[lower].next;
    size_t a;
    size_t b;
    size_t c3;

    for (a = 0; a < 2u; a++) {
        for (b = 0; b < 2u; b++) {
            for (c3 = 0; c3 < 3u; c3++) {
                bottom[a][b][c3] = lower;
            }
        }
    }

    while (closer != NONE) {
        ShioriTok *c = &ic->toks[closer];
        uint32_t *bot;
        uint32_t opener;
        uint32_t found = NONE;

        if (!c->can_close) {
            closer = c->next;
            continue;
        }
        bot = &bottom[c->ch == '_' ? 1 : 0][c->can_open ? 1 : 0][c->len % 3u];
        opener = c->prev;
        while (opener != NONE && opener != *bot) {
            ShioriTok *o = &ic->toks[opener];

            if (o->ch == c->ch && o->can_open) {
                int odd = (c->can_open || o->can_close) && (c->len % 3u) != 0u &&
                          ((o->len + c->len) % 3u) == 0u;

                if (!odd) {
                    found = opener;
                    break;
                }
            }
            opener = o->prev;
        }

        if (found != NONE) {
            ShioriTok *o = &ic->toks[found];
            uint32_t orem = o->len - o->lc - o->rc;
            uint32_t crem = c->len - c->lc - c->rc;
            uint32_t use = (orem >= 2u && crem >= 2u) ? 2u : 1u;
            unsigned char open_role = use == 2u ? (unsigned char)R_ST_OPEN : (unsigned char)R_EM_OPEN;
            unsigned char close_role =
                use == 2u ? (unsigned char)R_ST_CLOSE : (unsigned char)R_EM_CLOSE;
            uint32_t k;

            for (k = 0; k < use; k++) {
                ic->roles[o->off + o->len - o->rc - use + k] = open_role;
                ic->roles[c->off + c->lc + k] = close_role;
            }
            o->rc += use;
            c->lc += use;
            /* everything between the pair stays literal */
            o->next = closer;
            c->prev = found;
            if (o->len - o->lc - o->rc == 0u) {
                unlink_delim(ic, found);
            }
            if (c->len - c->lc - c->rc == 0u) {
                uint32_t nx = c->next;

                unlink_delim(ic, closer);
                closer = nx;
            }
        } else {
            uint32_t old = closer;

            *bot = c->prev;
            closer = c->next;
            if (!c->can_open) {
                unlink_delim(ic, old);
            }
        }
    }
}

/* Drop every delimiter after `lower` from the list (they stay literal). */
static void cut_delims(ShioriInline *ic, uint32_t lower)
{
    if (lower == NONE) {
        ic->dhead = NONE;
    } else {
        ic->toks[lower].next = NONE;
    }
    ic->dtail = lower;
}

static int tokenize(ShioriInline *ic, const char *s, size_t n)
{
    size_t i = 0;
    size_t ts = 0;
    int rc;

    memset(ic->no_closer, 0, sizeof ic->no_closer);
    ic->ntok = 0;
    ic->nbrk = 0;
    ic->nlinks = 0;
    ic->brk_floor = 0;
    ic->dhead = NONE;
    ic->dtail = NONE;

    while (i < n) {
        char c = s[i];

        if (c == '\\') {
            if (i + 1u < n && s[i + 1u] == '\n') {
                rc = flush_text(ic, ts, i);
                if (rc < 0) {
                    return rc;
                }
                rc = tok_push(ic, TK_HARD, i, 2u);
                if (rc < 0) {
                    return rc;
                }
                i += 2u;
                ts = i;
            } else if (i + 1u < n && is_ascii_punct((unsigned char)s[i + 1u])) {
                rc = flush_text(ic, ts, i);
                if (rc < 0) {
                    return rc;
                }
                rc = tok_push(ic, TK_TEXT, i + 1u, 1u);
                if (rc < 0) {
                    return rc;
                }
                i += 2u;
                ts = i;
            } else {
                i++;
            }
        } else if (c == '`') {
            size_t j = i;
            size_t run;

            while (j < n && s[j] == '`') {
                j++;
            }
            run = j - i;
            if (run <= (size_t)SHIORI_MAX_CODE_TICKS && !ic->no_closer[run]) {
                size_t p = j;
                int found = 0;

                while (p < n) {
                    const char *q = (const char *)memchr(s + p, '`', n - p);
                    size_t qs;
                    size_t qe;

                    if (q == NULL) {
                        p = n;
                        break;
                    }
                    qs = (size_t)(q - s);
                    qe = qs;
                    while (qe < n && s[qe] == '`') {
                        qe++;
                    }
                    if (qe - qs == run) {
                        p = qs;
                        found = 1;
                        break;
                    }
                    p = qe;
                }
                if (found) {
                    rc = flush_text(ic, ts, i);
                    if (rc < 0) {
                        return rc;
                    }
                    rc = tok_push(ic, TK_CODE, j, p - j);
                    if (rc < 0) {
                        return rc;
                    }
                    i = p + run;
                    ts = i;
                    continue;
                }
                ic->no_closer[run] = 1;
            }
            i = j; /* unmatched or over-long run: literal text */
        } else if (c == '*' || c == '_') {
            size_t j = i;
            int can_open;
            int can_close;

            while (j < n && s[j] == c) {
                j++;
            }
            flanking(s, n, i, j, c, &can_open, &can_close);
            if (can_open || can_close) {
                ShioriTok *t;

                rc = flush_text(ic, ts, i);
                if (rc < 0) {
                    return rc;
                }
                rc = tok_push(ic, TK_DELIM, i, j - i);
                if (rc < 0) {
                    return rc;
                }
                t = &ic->toks[ic->ntok - 1u];
                t->ch = (uint8_t)c;
                t->can_open = (uint8_t)can_open;
                t->can_close = (uint8_t)can_close;
                t->prev = ic->dtail;
                if (ic->dtail != NONE) {
                    ic->toks[ic->dtail].next = (uint32_t)(ic->ntok - 1u);
                } else {
                    ic->dhead = (uint32_t)(ic->ntok - 1u);
                }
                ic->dtail = (uint32_t)(ic->ntok - 1u);
                ts = j;
            }
            i = j;
        } else if (c == '[' || (c == '!' && i + 1u < n && s[i + 1u] == '[')) {
            int image = (c == '!');
            size_t len = image ? 2u : 1u;

            rc = flush_text(ic, ts, i);
            if (rc < 0) {
                return rc;
            }
            rc = tok_push(ic, TK_BRACKET, i, len);
            if (rc < 0) {
                return rc;
            }
            rc = brk_push(ic, (uint32_t)(ic->ntok - 1u), image);
            if (rc < 0) {
                return rc;
            }
            i += len;
            ts = i;
        } else if (c == ']') {
            if (ic->nbrk > 0u) {
                size_t bidx = ic->nbrk - 1u;
                ShioriBracket br = ic->brk[bidx];
                int active = br.image || bidx >= ic->brk_floor;
                size_t d_off = 0;
                size_t d_len = 0;
                size_t end = 0;

                ic->nbrk--;
                if (ic->brk_floor > ic->nbrk) {
                    ic->brk_floor = ic->nbrk;
                }
                if (active && i + 1u < n && s[i + 1u] == '(') {
                    end = shiori_link_tail(s, n, i + 1u, &d_off, &d_len);
                }
                if (end != 0u) {
                    uint32_t li = 0;

                    rc = flush_text(ic, ts, i);
                    if (rc < 0) {
                        return rc;
                    }
                    rc = link_push(ic, d_off, d_len, br.image, 0, &li);
                    if (rc < 0) {
                        return rc;
                    }
                    process_emphasis(ic, br.dtail);
                    cut_delims(ic, br.dtail);
                    ic->toks[br.tok].kind = (uint8_t)(br.image ? TK_IMG_OPEN : TK_LINK_OPEN);
                    ic->toks[br.tok].aux = li;
                    rc = tok_push(ic, (uint8_t)(br.image ? TK_IMG_CLOSE : TK_LINK_CLOSE), i, 1u);
                    if (rc < 0) {
                        return rc;
                    }
                    ic->toks[ic->ntok - 1u].aux = li;
                    if (!br.image) {
                        ic->brk_floor = ic->nbrk; /* links do not nest */
                    }
                    i = end;
                    ts = i;
                    continue;
                }
            }
            i++;
        } else if (c == '<') {
            size_t c_off = 0;
            size_t c_len = 0;
            int is_email = 0;
            size_t end = shiori_autolink(s, n, i, &c_off, &c_len, &is_email);

            if (end != 0u) {
                uint32_t li = 0;

                rc = flush_text(ic, ts, i);
                if (rc < 0) {
                    return rc;
                }
                rc = link_push(ic, c_off, c_len, 0, is_email ? 2 : 1, &li);
                if (rc < 0) {
                    return rc;
                }
                rc = tok_push(ic, TK_AUTO, c_off, c_len);
                if (rc < 0) {
                    return rc;
                }
                ic->toks[ic->ntok - 1u].aux = li;
                i = end;
                ts = i;
            } else {
                i++;
            }
        } else if (c == '\n') {
            size_t e = i;
            size_t spaces;

            while (e > ts && s[e - 1u] == ' ') {
                e--;
            }
            spaces = i - e;
            rc = flush_text(ic, ts, e);
            if (rc < 0) {
                return rc;
            }
            rc = tok_push(ic, spaces >= 2u ? TK_HARD : TK_SOFT, e, i + 1u - e);
            if (rc < 0) {
                return rc;
            }
            i++;
            ts = i;
        } else {
            i++;
        }
    }
    return flush_text(ic, ts, n);
}

static unsigned style_flags(unsigned em, unsigned st, unsigned lk)
{
    return (em > 0u ? SHIORI_ST_EM : 0u) | (st > 0u ? SHIORI_ST_STRONG : 0u) |
           (lk > 0u ? SHIORI_ST_LINK : 0u);
}

/* Normalized code span content: line endings are spaces, and one space is
   removed from each end when both ends are spaces and the content is not all
   spaces. */
static void code_range(const char *s, size_t *a, size_t *b)
{
    size_t i;
    int all_space = 1;

    for (i = *a; i < *b; i++) {
        if (s[i] != ' ' && s[i] != '\n') {
            all_space = 0;
            break;
        }
    }
    if (!all_space && *b - *a >= 2u && (s[*a] == ' ' || s[*a] == '\n') &&
        (s[*b - 1u] == ' ' || s[*b - 1u] == '\n')) {
        (*a)++;
        (*b)--;
    }
}

/* ------------------------------------------------------------------ */
/* Emit: feed styled text to the layout, capturing plain text          */
/* ------------------------------------------------------------------ */

typedef struct {
    ShioriInline *ic;
    ShioriLayout *lay;
    const char *s;
    unsigned base;
    unsigned em;
    unsigned st;
    unsigned lk;          /* inside link text */
    size_t rec;           /* link record of the open link, or NO_REC */
    int link_auto;        /* the open link is an autolink */
} EmitCtx;

/* Append text to a plain-text capture: line breaks and runs of spaces become
   one space, leading spaces are dropped. */
static int capture(ShioriBuf *b, const char *s, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        int rc;

        if (s[i] == ' ' || s[i] == '\n') {
            if (b->len == 0u || b->data[b->len - 1u] == ' ') {
                continue;
            }
            rc = shiori_buf_putc(b, ' ');
        } else {
            rc = shiori_buf_putc(b, s[i]);
        }
        if (rc < 0) {
            return rc;
        }
    }
    return 0;
}

static int capture_all(EmitCtx *e, const char *s, size_t n)
{
    int rc = 0;

    if (e->lk > 0u) {
        rc = capture(&e->ic->ltext, s, n);
        if (rc < 0) {
            return rc;
        }
    }
    if (e->lay->col != NULL && e->lay->col->cap_heading) {
        rc = capture(&e->lay->col->htext, s, n);
    }
    return rc;
}

static unsigned cur_style(const EmitCtx *e, unsigned extra)
{
    return SHIORI_ST_MAKE(e->base, style_flags(e->em, e->st, e->lk) | extra);
}

static int feed_text(EmitCtx *e, unsigned extra, const char *s, size_t n)
{
    int rc = shiori_lay_text(e->lay, cur_style(e, extra), s, n);

    if (rc < 0) {
        return rc;
    }
    return capture_all(e, s, n);
}

static int feed_space(EmitCtx *e)
{
    int rc = shiori_lay_space(e->lay, cur_style(e, 0u));

    if (rc < 0) {
        return rc;
    }
    return capture_all(e, " ", 1u);
}

/* Resolve the destination of link `li` into ic->url (autolinks: the content,
   e-mail addresses get a mailto: scheme). */
static int resolve_url(EmitCtx *e, const ShioriInlLink *l)
{
    int rc;

    e->ic->url.len = 0;
    if (e->ic->url.data != NULL) {
        e->ic->url.data[0] = '\0';
    }
    if (l->auto_kind == 2u) {
        rc = shiori_buf_append(&e->ic->url, "mailto:", 7u);
        if (rc < 0) {
            return rc;
        }
    }
    if (l->auto_kind != 0u) {
        return shiori_buf_append(&e->ic->url, e->s + l->d_off, l->d_len);
    }
    return shiori_link_unescape(&e->ic->url, e->s + l->d_off, l->d_len);
}

static int link_begin(EmitCtx *e, const ShioriInlLink *l)
{
    ShioriCollect *col = e->lay->col;
    size_t ulen;
    int osc;
    int rc;

    rc = resolve_url(e, l);
    if (rc < 0) {
        return rc;
    }
    ulen = e->ic->url.len;
    osc = shiori_url_encoded_len(e->ic->url.data == NULL ? "" : e->ic->url.data, ulen) != 0u;
    e->rec = NO_REC;
    if (col != NULL) {
        size_t off = 0;

        rc = shiori_collect_add_link(col, &e->rec);
        if (rc < 0) {
            return rc;
        }
        rc = shiori_collect_store(col, e->ic->url.data == NULL ? "" : e->ic->url.data, ulen, &off);
        if (rc < 0) {
            return rc;
        }
        col->links[e->rec].url_off = off;
        col->links[e->rec].pub.url_len = ulen;
        col->links[e->rec].pub.allowed = osc;
        col->links[e->rec].pub.line = 0;
    }
    rc = shiori_lay_link_begin(e->lay, e->rec, e->ic->url.data == NULL ? "" : e->ic->url.data,
                               ulen, osc);
    if (rc < 0) {
        return rc;
    }
    e->ic->ltext.len = 0;
    if (e->ic->ltext.data != NULL) {
        e->ic->ltext.data[0] = '\0';
    }
    e->lk = 1u;
    e->link_auto = l->auto_kind != 0u;
    return 0;
}

static int link_end(EmitCtx *e)
{
    ShioriBuf *lt = &e->ic->ltext;
    int rc;

    while (lt->len > 0u && lt->data[lt->len - 1u] == ' ') {
        lt->len--;
        lt->data[lt->len] = '\0';
    }
    if (lt->len == 0u && e->ic->url.len > 0u) {
        /* no visible text: show the target as the text */
        rc = feed_text(e, 0u, e->ic->url.data, e->ic->url.len);
        if (rc < 0) {
            return rc;
        }
    }
    shiori_lay_link_end(e->lay);
    e->lk = 0u;
    if (e->lay->col != NULL && e->rec != NO_REC) {
        size_t off = 0;

        while (lt->len > 0u && lt->data[lt->len - 1u] == ' ') {
            lt->len--;
            lt->data[lt->len] = '\0';
        }
        rc = shiori_collect_store(e->lay->col, lt->data == NULL ? "" : lt->data, lt->len, &off);
        if (rc < 0) {
            return rc;
        }
        e->lay->col->links[e->rec].text_off = off;
        e->lay->col->links[e->rec].pub.text_len = lt->len;
    }
    if ((e->lay->flags & SHIORI_LINK_LIST) != 0u && !e->link_auto && e->ic->url.len > 0u &&
        !(lt->len == e->ic->url.len && memcmp(lt->data, e->ic->url.data, lt->len) == 0)) {
        /* " (target)" after the text, in the URL style; not part of the captured text */
        unsigned style = cur_style(e, SHIORI_ST_URL);

        rc = shiori_lay_space(e->lay, style);
        if (rc < 0) {
            return rc;
        }
        rc = shiori_lay_text(e->lay, style, "(", 1u);
        if (rc < 0) {
            return rc;
        }
        rc = shiori_lay_text(e->lay, style, e->ic->url.data, e->ic->url.len);
        if (rc < 0) {
            return rc;
        }
        rc = shiori_lay_text(e->lay, style, ")", 1u);
        if (rc < 0) {
            return rc;
        }
    }
    e->rec = NO_REC;
    return 0;
}

static int emit(ShioriInline *ic, ShioriLayout *lay, const char *s, unsigned base_el)
{
    EmitCtx e;
    unsigned depth = 0;
    unsigned rejected = 0;
    size_t t;

    memset(&e, 0, sizeof e);
    e.ic = ic;
    e.lay = lay;
    e.s = s;
    e.base = base_el;
    e.rec = NO_REC;

    for (t = 0; t < ic->ntok; t++) {
        const ShioriTok *tk = &ic->toks[t];
        int rc = 0;

        switch (tk->kind) {
        case TK_TEXT:
            rc = feed_text(&e, 0u, s + tk->off, tk->len);
            break;
        case TK_BRACKET:
            rc = feed_text(&e, 0u, s + tk->off, tk->len);
            break;
        case TK_CODE: {
            size_t a = tk->off;
            size_t b = (size_t)tk->off + tk->len;

            code_range(s, &a, &b);
            rc = feed_text(&e, SHIORI_ST_CODE, s + a, b - a);
            break;
        }
        case TK_SOFT:
            rc = feed_space(&e);
            break;
        case TK_HARD:
            rc = shiori_lay_hard_break(lay);
            if (rc >= 0) {
                rc = capture_all(&e, " ", 1u);
            }
            break;
        case TK_LINK_OPEN:
            rc = link_begin(&e, &ic->links[tk->aux]);
            break;
        case TK_LINK_CLOSE:
            rc = link_end(&e);
            break;
        case TK_IMG_OPEN:
        case TK_IMG_CLOSE:
            break; /* an image shows its alt text, which is the content between */
        case TK_AUTO:
            if (e.lk > 0u) {
                rc = feed_text(&e, 0u, s + tk->off, tk->len); /* links do not nest */
            } else {
                rc = link_begin(&e, &ic->links[tk->aux]);
                if (rc >= 0) {
                    rc = feed_text(&e, 0u, s + tk->off, tk->len);
                }
                if (rc >= 0) {
                    rc = link_end(&e);
                }
            }
            break;
        default: {
            size_t i = tk->off;
            size_t end = (size_t)tk->off + tk->len;

            while (i < end && rc >= 0) {
                unsigned char role = ic->roles[i];

                if (role == R_LIT) {
                    size_t j = i;

                    while (j < end && ic->roles[j] == R_LIT) {
                        j++;
                    }
                    rc = feed_text(&e, 0u, s + i, j - i);
                    i = j;
                } else {
                    int open = (role == R_EM_OPEN || role == R_ST_OPEN);
                    int strong = (role == R_ST_OPEN || role == R_ST_CLOSE);
                    size_t width = strong ? 2u : 1u;
                    int literal = 0;

                    if (width > end - i) {
                        width = end - i; /* cannot happen; keeps the walk in bounds */
                    }
                    if (open) {
                        if (depth >= (unsigned)SHIORI_MAX_DEPTH) {
                            rejected++;
                            literal = 1;
                        } else {
                            depth++;
                            if (strong) {
                                e.st++;
                            } else {
                                e.em++;
                            }
                        }
                    } else if (rejected > 0u) {
                        rejected--;
                        literal = 1;
                    } else {
                        if (depth > 0u) {
                            depth--;
                        }
                        if (strong) {
                            if (e.st > 0u) {
                                e.st--;
                            }
                        } else if (e.em > 0u) {
                            e.em--;
                        }
                    }
                    if (literal) {
                        rc = feed_text(&e, 0u, s + i, width);
                    }
                    i += width;
                }
            }
            break;
        }
        }
        if (rc < 0) {
            return rc;
        }
    }
    return 0;
}

int shiori_inline_render(ShioriInline *ic, ShioriLayout *lay, const char *s, size_t n,
                         unsigned base_el)
{
    int rc;

    if (n == 0u) {
        return 0;
    }
    if (n >= (size_t)NONE) {
        return SHIORI_ERR_TOO_LONG;
    }
    if (ic->crole < n) {
        unsigned char *p = (unsigned char *)shiori_mem_realloc(ic->roles, n);

        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        ic->roles = p;
        ic->crole = n;
    }
    memset(ic->roles, 0, n);

    rc = tokenize(ic, s, n);
    if (rc < 0) {
        return rc;
    }
    process_emphasis(ic, NONE);
    return emit(ic, lay, s, base_el);
}
