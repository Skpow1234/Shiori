/*
 * Inline pass: emphasis, strong, code spans, hard / soft breaks and backslash
 * escapes over the content of one leaf block.
 *
 * The content is tokenized in one forward scan (code spans and escapes are
 * resolved there; `*` / `_` runs become delimiter tokens with CommonMark
 * flanking flags). Emphasis is then resolved with the delimiter-stack
 * algorithm and its per-class "openers bottom" bound, which records for every
 * delimiter character whether it opens / closes a span (a `roles` byte per
 * content byte). A final walk feeds styled text to the layout.
 *
 * Time and memory are linear in the content size: no recursion, no
 * backtracking, no per-opener rescans (a failed code span search is cached per
 * run length).
 */
#include "shiori_internal.h"

#include <string.h>

#define NONE ((uint32_t)0xFFFFFFFFu)

enum { TK_TEXT = 0, TK_CODE, TK_SOFT, TK_HARD, TK_DELIM };
enum { R_LIT = 0, R_EM_OPEN, R_EM_CLOSE, R_ST_OPEN, R_ST_CLOSE };

void shiori_inline_init(ShioriInline *ic)
{
    memset(ic, 0, sizeof *ic);
    ic->dhead = NONE;
}

void shiori_inline_free(ShioriInline *ic)
{
    shiori_mem_free(ic->toks);
    shiori_mem_free(ic->roles);
    ic->toks = NULL;
    ic->roles = NULL;
    ic->ntok = 0;
    ic->ctok = 0;
    ic->crole = 0;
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

static int tokenize(ShioriInline *ic, const char *s, size_t n)
{
    size_t i = 0;
    size_t ts = 0;
    uint32_t dtail = NONE;
    int rc;

    memset(ic->no_closer, 0, sizeof ic->no_closer);
    ic->ntok = 0;
    ic->dhead = NONE;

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
                t->prev = dtail;
                if (dtail != NONE) {
                    ic->toks[dtail].next = (uint32_t)(ic->ntok - 1u);
                } else {
                    ic->dhead = (uint32_t)(ic->ntok - 1u);
                }
                dtail = (uint32_t)(ic->ntok - 1u);
                ts = j;
            }
            i = j;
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

/* CommonMark "process emphasis", recording the result as roles per byte. */
static void process_emphasis(ShioriInline *ic)
{
    uint32_t bottom[2][2][3];
    uint32_t closer = ic->dhead;
    size_t a;
    size_t b;
    size_t c3;

    for (a = 0; a < 2u; a++) {
        for (b = 0; b < 2u; b++) {
            for (c3 = 0; c3 < 3u; c3++) {
                bottom[a][b][c3] = NONE;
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

static unsigned style_flags(unsigned em, unsigned st)
{
    return (em > 0u ? SHIORI_ST_EM : 0u) | (st > 0u ? SHIORI_ST_STRONG : 0u);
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

static int emit(ShioriInline *ic, ShioriLayout *lay, const char *s, unsigned base_el)
{
    unsigned em = 0;
    unsigned st = 0;
    unsigned depth = 0;
    unsigned rejected = 0;
    size_t t;

    for (t = 0; t < ic->ntok; t++) {
        const ShioriTok *tk = &ic->toks[t];
        int rc = 0;

        switch (tk->kind) {
        case TK_TEXT:
            rc = shiori_lay_text(lay, SHIORI_ST_MAKE(base_el, style_flags(em, st)), s + tk->off,
                                 tk->len);
            break;
        case TK_CODE: {
            size_t a = tk->off;
            size_t b = (size_t)tk->off + tk->len;

            code_range(s, &a, &b);
            rc = shiori_lay_text(lay,
                                 SHIORI_ST_MAKE(base_el, style_flags(em, st) | SHIORI_ST_CODE),
                                 s + a, b - a);
            break;
        }
        case TK_SOFT:
            rc = shiori_lay_space(lay, SHIORI_ST_MAKE(base_el, style_flags(em, st)));
            break;
        case TK_HARD:
            rc = shiori_lay_hard_break(lay);
            break;
        default: {
            size_t i = tk->off;
            size_t e = (size_t)tk->off + tk->len;

            while (i < e && rc >= 0) {
                unsigned char role = ic->roles[i];

                if (role == R_LIT) {
                    size_t j = i;

                    while (j < e && ic->roles[j] == R_LIT) {
                        j++;
                    }
                    rc = shiori_lay_text(lay,
                                         SHIORI_ST_MAKE(base_el, style_flags(em, st)), s + i,
                                         j - i);
                    i = j;
                } else {
                    int open = (role == R_EM_OPEN || role == R_ST_OPEN);
                    int strong = (role == R_ST_OPEN || role == R_ST_CLOSE);
                    size_t width = strong ? 2u : 1u;
                    int literal = 0;

                    if (width > e - i) {
                        width = e - i; /* cannot happen; keeps the walk in bounds */
                    }
                    if (open) {
                        if (depth >= (unsigned)SHIORI_MAX_DEPTH) {
                            rejected++;
                            literal = 1;
                        } else {
                            depth++;
                            if (strong) {
                                st++;
                            } else {
                                em++;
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
                            if (st > 0u) {
                                st--;
                            }
                        } else if (em > 0u) {
                            em--;
                        }
                    }
                    if (literal) {
                        rc = shiori_lay_text(lay,
                                             SHIORI_ST_MAKE(base_el, style_flags(em, st)),
                                             s + i, width);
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
    process_emphasis(ic);
    return emit(ic, lay, s, base_el);
}
