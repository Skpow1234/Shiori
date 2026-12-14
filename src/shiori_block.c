/*
 * Block pass: the document as a flat list of block records.
 *
 * Containers (block quotes, list items) and leaves (paragraphs, ATX / setext
 * headings, fenced / indented code, thematic breaks) follow the CommonMark
 * line-by-line algorithm: for each line the open containers are matched, an
 * unmatched line may still continue a paragraph lazily, new containers are
 * opened, and the rest of the line is a leaf. The result is a sequence of
 * records (see shiori_internal.h): open / close records for quotes, lists and
 * items, and one record per leaf with its text copied into an arena.
 *
 * Bounds: one forward loop over the lines, no recursion. At most
 * SHIORI_MAX_BLOCK_DEPTH containers are open at once: a quote marker or list
 * marker that would open a deeper one stays literal text. Each line costs
 * O(its length + open containers). The number of records is capped by
 * SHIORI_MAX_BLOCKS (SHIORI_ERR_TOO_LONG).
 *
 * Tabs were expanded to spaces by the sanitizer, so indentation is counted in
 * spaces.
 */
#include "shiori_internal.h"

#include <string.h>

enum { LV_DOC = 0, LV_QUOTE, LV_ITEM };
enum { LEAF_NONE = 0, LEAF_PARA, LEAF_FENCE, LEAF_ICODE };

#define MAX_INFO ((size_t)256)

typedef struct {
    uint8_t kind;
    uint8_t has_child;   /* a block started inside (items) */
    uint8_t blank;       /* a blank line came after the last content (items) */
    uint8_t empty_start; /* item began with an empty first line */
    uint32_t indent;     /* item: columns the content is indented */
    /* the list that is a direct child of this container */
    uint8_t list_open;
    uint8_t list_ordered;
    char list_ch;
    uint8_t list_loose;
    uint8_t list_last_blank; /* the previous item of the list ended with a blank line */
    uint32_t list_ev;
    uint32_t list_count;
} Level;

typedef struct {
    ShioriBlocks *b;
    Level lv[SHIORI_MAX_BLOCK_DEPTH + 1];
    int depth;
    int leaf;
    size_t leaf_off;
    uint32_t leaf_line;
    size_t info_len;
    char fence_ch;
    size_t fence_len;
    size_t fence_indent;
} Parser;

void shiori_blocks_free(ShioriBlocks *b)
{
    shiori_mem_free(b->ev);
    shiori_buf_free(&b->arena);
    b->ev = NULL;
    b->n = 0;
    b->cap = 0;
}

static int ev_push(Parser *p, uint8_t kind, uint8_t level, uint16_t flags, size_t off, size_t len,
                   uint32_t line)
{
    ShioriBlocks *b = p->b;
    ShioriEvent *e;

    if (b->n >= SHIORI_MAX_BLOCKS) {
        return SHIORI_ERR_TOO_LONG;
    }
    if (b->n == b->cap) {
        size_t new_cap = b->cap == 0u ? 64u : b->cap * 2u;
        ShioriEvent *p2;

        if (new_cap > SHIORI_MAX_BLOCKS) {
            new_cap = SHIORI_MAX_BLOCKS;
        }
        p2 = (ShioriEvent *)shiori_mem_realloc(b->ev, new_cap * sizeof *p2);
        if (p2 == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        b->ev = p2;
        b->cap = new_cap;
    }
    e = &b->ev[b->n++];
    e->kind = kind;
    e->level = level;
    e->flags = flags;
    e->off = (uint32_t)off;
    e->len = (uint32_t)len;
    e->line = line;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Line classification                                                 */
/* ------------------------------------------------------------------ */

static size_t spaces_at(const char *line, size_t ll, size_t pos)
{
    size_t k = 0;

    while (pos + k < ll && line[pos + k] == ' ') {
        k++;
    }
    return k;
}

static int all_spaces(const char *c, size_t cl)
{
    size_t i;

    for (i = 0; i < cl; i++) {
        if (c[i] != ' ') {
            return 0;
        }
    }
    return 1;
}

/* ATX heading on c[0..cl) (indent already removed). Sets the level and the
   content range [*cs, *ce). */
static int parse_atx(const char *c, size_t cl, unsigned *level, size_t *cs, size_t *ce)
{
    size_t i = 0;
    size_t start;
    size_t end;
    size_t e2;

    while (i < cl && c[i] == '#') {
        i++;
    }
    if (i < 1u || i > 6u) {
        return 0;
    }
    if (i < cl && c[i] != ' ') {
        return 0;
    }
    *level = (unsigned)i;
    start = i;
    while (start < cl && c[start] == ' ') {
        start++;
    }
    end = cl;
    while (end > start && c[end - 1u] == ' ') {
        end--;
    }
    /* optional closing sequence: '#'s preceded by a space (or the whole content) */
    e2 = end;
    while (e2 > start && c[e2 - 1u] == '#') {
        e2--;
    }
    if (e2 < end) {
        if (e2 == start) {
            end = start;
        } else if (c[e2 - 1u] == ' ') {
            end = e2;
            while (end > start && c[end - 1u] == ' ') {
                end--;
            }
        }
    }
    *cs = start;
    *ce = end;
    return 1;
}

/* Setext underline: only '=' or only '-', then optional spaces. Returns the
   heading level (1 or 2), or 0. */
static unsigned setext_level(const char *c, size_t cl)
{
    char ch = c[0];
    size_t i = 1;

    if (ch != '=' && ch != '-') {
        return 0;
    }
    while (i < cl && c[i] == ch) {
        i++;
    }
    while (i < cl && c[i] == ' ') {
        i++;
    }
    if (i != cl) {
        return 0;
    }
    return ch == '=' ? 1u : 2u;
}

static int is_thematic_break(const char *c, size_t cl)
{
    char ch = c[0];
    size_t i;
    size_t count = 0;

    if (ch != '-' && ch != '*' && ch != '_') {
        return 0;
    }
    for (i = 0; i < cl; i++) {
        if (c[i] == ch) {
            count++;
        } else if (c[i] != ' ') {
            return 0;
        }
    }
    return count >= 3u;
}

typedef struct {
    int ordered;
    char delim;           /* bullet character, or '.' / ')' */
    unsigned long number; /* ordered lists */
    size_t indent;        /* content column relative to the marker */
    size_t content;       /* offset of the content (cl when the item is empty) */
    int empty;
} Marker;

/* A list item marker at c[0..cl): "-", "+", "*" or "N." / "N)" (1..9 digits),
   followed by a space or the end of the line. */
static int parse_marker(const char *c, size_t cl, Marker *m)
{
    size_t w;
    size_t sp;

    memset(m, 0, sizeof *m);
    if ((c[0] == '-' || c[0] == '+' || c[0] == '*') && (cl == 1u || c[1] == ' ')) {
        m->ordered = 0;
        m->delim = c[0];
        w = 1;
    } else {
        size_t i = 0;

        while (i < cl && i < 10u && c[i] >= '0' && c[i] <= '9') {
            m->number = m->number * 10u + (unsigned long)(c[i] - '0');
            i++;
        }
        if (i < 1u || i > 9u || i >= cl || (c[i] != '.' && c[i] != ')') ||
            (i + 1u < cl && c[i + 1u] != ' ')) {
            return 0;
        }
        m->ordered = 1;
        m->delim = c[i];
        w = i + 1u;
    }
    sp = 0;
    while (w + sp < cl && c[w + sp] == ' ') {
        sp++;
    }
    if (w + sp >= cl) {
        m->empty = 1;
        m->indent = w + 1u;
        m->content = cl;
    } else if (sp >= 5u) {
        m->indent = w + 1u; /* the content is an indented code block */
        m->content = w + 1u;
    } else {
        m->indent = w + sp;
        m->content = w + sp;
    }
    return 1;
}

/* Opening code fence at c[0..cl): 3 or more backticks / tildes (a backtick
   fence's info string has no backtick). */
static int parse_fence(const char *c, size_t cl, char *ch, size_t *run, size_t *info_s,
                       size_t *info_e)
{
    size_t r = 0;
    size_t s;
    size_t e;

    if (c[0] != '`' && c[0] != '~') {
        return 0;
    }
    while (r < cl && c[r] == c[0]) {
        r++;
    }
    if (r < 3u) {
        return 0;
    }
    if (c[0] == '`' && memchr(c + r, '`', cl - r) != NULL) {
        return 0;
    }
    s = r;
    while (s < cl && c[s] == ' ') {
        s++;
    }
    e = cl;
    while (e > s && c[e - 1u] == ' ') {
        e--;
    }
    *ch = c[0];
    *run = r;
    *info_s = s;
    *info_e = e;
    return 1;
}

static int closing_fence(const char *c, size_t cl, char ch, size_t len)
{
    size_t r = 0;

    while (r < cl && c[r] == ch) {
        r++;
    }
    return r >= len && all_spaces(c + r, cl - r);
}

/* Would the line c[0..cl) (indent <= 3 already checked) start a block that can
   interrupt a paragraph? `unmatched` = some open container did not match the
   line, so the paragraph is not the innermost matched block. */
static int interrupts_paragraph(const char *c, size_t cl, int unmatched)
{
    unsigned level;
    size_t a;
    size_t b;
    char ch;
    size_t run;
    size_t is;
    size_t ie;
    Marker m;

    if (parse_atx(c, cl, &level, &a, &b)) {
        return 1;
    }
    if (parse_fence(c, cl, &ch, &run, &is, &ie)) {
        return 1;
    }
    if (is_thematic_break(c, cl)) {
        return 1;
    }
    if (c[0] == '>') {
        return 1;
    }
    /* A list item that is not the unmatched-container case may not interrupt
       with an empty first line or a number other than 1. */
    if (parse_marker(c, cl, &m) && (unmatched || (!m.empty && (!m.ordered || m.number == 1u)))) {
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Records                                                             */
/* ------------------------------------------------------------------ */

static int close_list(Parser *p, int k)
{
    Level *L = &p->lv[k];
    ShioriEvent *e;

    if (!L->list_open) {
        return 0;
    }
    e = &p->b->ev[L->list_ev];
    e->len = L->list_count;
    if (L->list_loose) {
        e->flags = (uint16_t)(e->flags | SHIORI_LIST_LOOSE);
    }
    L->list_open = 0;
    return ev_push(p, SHIORI_EV_LIST_CLOSE, 0, 0, 0, 0, 0);
}

static int close_leaf(Parser *p)
{
    ShioriBuf *a = &p->b->arena;
    int rc = 0;

    switch (p->leaf) {
    case LEAF_PARA:
        while (a->len > p->leaf_off && (a->data[a->len - 1u] == ' ' || a->data[a->len - 1u] == '\n')) {
            a->len--;
        }
        a->data[a->len] = '\0';
        rc = ev_push(p, SHIORI_EV_PARA, 0, 0, p->leaf_off, a->len - p->leaf_off, p->leaf_line);
        break;
    case LEAF_FENCE:
    case LEAF_ICODE:
        while (a->len > p->leaf_off && a->data[a->len - 1u] == '\n') {
            a->len--;
            if (p->leaf == LEAF_FENCE) {
                break; /* only the terminator of the last line */
            }
        }
        a->data[a->len] = '\0';
        rc = ev_push(p, SHIORI_EV_CODE, p->leaf == LEAF_FENCE ? 1u : 0u, (uint16_t)p->info_len,
                     p->leaf_off, a->len - p->leaf_off, p->leaf_line);
        break;
    default:
        break;
    }
    p->leaf = LEAF_NONE;
    return rc;
}

static int pop_container(Parser *p)
{
    int k = p->depth;
    Level *L = &p->lv[k];
    int rc = close_list(p, k);

    if (rc < 0) {
        return rc;
    }
    if (L->kind == LV_ITEM && L->blank) {
        p->lv[k - 1].list_last_blank = 1;
    }
    p->depth--;
    return ev_push(p, L->kind == LV_QUOTE ? SHIORI_EV_QUOTE_CLOSE : SHIORI_EV_ITEM_CLOSE, 0, 0, 0,
                   0, 0);
}

static int close_to(Parser *p, int depth)
{
    int rc = close_leaf(p);

    while (rc >= 0 && p->depth > depth) {
        rc = pop_container(p);
    }
    return rc;
}

/* A new block starts in the innermost container: note a blank line between
   two children of an item (a loose list) and end the list that was open here. */
static int begin_block(Parser *p)
{
    Level *L = &p->lv[p->depth];

    if (L->kind == LV_ITEM) {
        if (L->has_child && L->blank) {
            p->lv[p->depth - 1].list_loose = 1;
        }
        L->has_child = 1;
    }
    return close_list(p, p->depth);
}

static void clear_blank(Parser *p)
{
    int k;

    for (k = 1; k <= p->depth; k++) {
        p->lv[k].blank = 0;
    }
}

static int open_quote(Parser *p, uint32_t lno)
{
    Level *L;
    int rc = close_leaf(p);

    if (rc < 0) {
        return rc;
    }
    rc = begin_block(p);
    if (rc < 0) {
        return rc;
    }
    p->depth++;
    L = &p->lv[p->depth];
    memset(L, 0, sizeof *L);
    L->kind = LV_QUOTE;
    return ev_push(p, SHIORI_EV_QUOTE_OPEN, 0, 0, 0, 0, lno);
}

static int open_item(Parser *p, const Marker *m, size_t indent, uint32_t lno)
{
    Level *par;
    Level *L;
    int rc = close_leaf(p);

    if (rc < 0) {
        return rc;
    }
    par = &p->lv[p->depth];
    if (par->list_open && par->list_ordered == (uint8_t)m->ordered && par->list_ch == m->delim) {
        if (par->list_last_blank) {
            par->list_loose = 1;
        }
        par->list_last_blank = 0;
    } else {
        rc = begin_block(p); /* also closes a list of another kind */
        if (rc < 0) {
            return rc;
        }
        par->list_open = 1;
        par->list_ordered = (uint8_t)m->ordered;
        par->list_ch = m->delim;
        par->list_loose = 0;
        par->list_last_blank = 0;
        par->list_count = 0;
        par->list_ev = (uint32_t)p->b->n;
        rc = ev_push(p, SHIORI_EV_LIST_OPEN, (uint8_t)m->ordered, 0,
                     m->ordered ? (size_t)m->number : 0u, 0, lno);
        if (rc < 0) {
            return rc;
        }
    }
    par->list_count++;
    p->depth++;
    L = &p->lv[p->depth];
    memset(L, 0, sizeof *L);
    L->kind = LV_ITEM;
    L->indent = (uint32_t)indent;
    L->empty_start = (uint8_t)m->empty;
    return ev_push(p, SHIORI_EV_ITEM_OPEN, (uint8_t)m->ordered, 0,
                   m->ordered ? (size_t)m->number : 0u, 0, lno);
}

/* ------------------------------------------------------------------ */
/* One line                                                            */
/* ------------------------------------------------------------------ */

static int arena_line(Parser *p, const char *s, size_t n)
{
    int rc = shiori_buf_append(&p->b->arena, s, n);

    if (rc < 0) {
        return rc;
    }
    return shiori_buf_putc(&p->b->arena, '\n');
}

static int process_line(Parser *p, const char *line, size_t ll, uint32_t lno, int *was_blank)
{
    size_t pos = 0;
    int matched = 0;
    int k;
    int rest_blank;
    int opened = 0;
    int rc;
    size_t ind;
    const char *c;
    size_t cl;
    ShioriBuf *arena = &p->b->arena;

    *was_blank = 0;

    /* 1. match the open containers */
    for (k = 1; k <= p->depth; k++) {
        Level *L = &p->lv[k];
        size_t sp = spaces_at(line, ll, pos);

        if (L->kind == LV_QUOTE) {
            if (sp <= 3u && pos + sp < ll && line[pos + sp] == '>') {
                pos += sp + 1u;
                if (pos < ll && line[pos] == ' ') {
                    pos++;
                }
                matched = k;
            } else {
                break;
            }
        } else if (pos + sp >= ll) { /* blank for this item */
            if (L->empty_start && !L->has_child) {
                break;
            }
            pos = ll;
            matched = k;
        } else if (sp >= L->indent) {
            pos += L->indent;
            matched = k;
        } else {
            break;
        }
    }
    rest_blank = all_spaces(line + pos, ll - pos);

    /* 2. inside a fenced code block */
    if (p->leaf == LEAF_FENCE) {
        if (matched == p->depth) {
            ind = spaces_at(line, ll, pos);
            if (!rest_blank && ind <= 3u &&
                closing_fence(line + pos + ind, ll - pos - ind, p->fence_ch, p->fence_len)) {
                return close_leaf(p);
            }
            if (rest_blank) {
                return shiori_buf_putc(arena, '\n');
            }
            ind = ind < p->fence_indent ? ind : p->fence_indent;
            {
                size_t e = ll;

                while (e > pos + ind && line[e - 1u] == ' ') {
                    e--;
                }
                return arena_line(p, line + pos + ind, e - (pos + ind));
            }
        }
        rc = close_leaf(p);
        if (rc < 0) {
            return rc;
        }
    }

    /* 3. containers that did not match: a lazy paragraph continuation or close */
    if (matched < p->depth) {
        if (p->leaf == LEAF_PARA && !rest_blank) {
            ind = spaces_at(line, ll, pos);
            if (ind >= 4u || !interrupts_paragraph(line + pos + ind, ll - pos - ind, 1)) {
                rc = shiori_buf_putc(arena, '\n');
                if (rc < 0) {
                    return rc;
                }
                return shiori_buf_append(arena, line + pos + ind, ll - pos - ind);
            }
        }
        rc = close_to(p, matched);
        if (rc < 0) {
            return rc;
        }
    }

    /* 4. new containers */
    for (;;) {
        Marker m;

        ind = spaces_at(line, ll, pos);
        if (ind >= 4u || pos + ind >= ll || p->depth >= SHIORI_MAX_BLOCK_DEPTH) {
            break;
        }
        c = line + pos + ind;
        cl = ll - pos - ind;
        if (c[0] == '>') {
            rc = open_quote(p, lno);
            if (rc < 0) {
                return rc;
            }
            pos += ind + 1u;
            if (pos < ll && line[pos] == ' ') {
                pos++;
            }
            opened++;
            continue;
        }
        if (is_thematic_break(c, cl) || !parse_marker(c, cl, &m)) {
            break;
        }
        if (p->leaf == LEAF_PARA && (m.empty || (m.ordered && m.number != 1u))) {
            break; /* cannot interrupt a paragraph */
        }
        rc = open_item(p, &m, ind + m.indent, lno);
        if (rc < 0) {
            return rc;
        }
        pos += ind + m.content;
        opened++;
    }

    /* 5. the rest of the line is a leaf */
    rest_blank = all_spaces(line + pos, ll - pos);
    if (rest_blank) {
        if (opened > 0) {
            return 0; /* a bare marker line: an item or quote that starts empty */
        }
        *was_blank = 1;
        if (p->leaf == LEAF_PARA) {
            rc = close_leaf(p);
            if (rc < 0) {
                return rc;
            }
        } else if (p->leaf == LEAF_ICODE) {
            rc = shiori_buf_putc(arena, '\n');
            if (rc < 0) {
                return rc;
            }
        }
        for (k = 1; k <= p->depth; k++) {
            if (p->lv[k].kind == LV_ITEM) {
                p->lv[k].blank = 1;
            }
        }
        return 0;
    }

    ind = spaces_at(line, ll, pos);
    c = line + pos + ind;
    cl = ll - pos - ind;

    if (p->leaf == LEAF_ICODE) {
        if (ind >= 4u) {
            size_t e = ll;

            while (e > pos + 4u && line[e - 1u] == ' ') {
                e--;
            }
            return arena_line(p, line + pos + 4u, e - (pos + 4u));
        }
        rc = close_leaf(p);
        if (rc < 0) {
            return rc;
        }
    }
    if (ind >= 4u) {
        if (p->leaf == LEAF_PARA) { /* an indented line continues the paragraph */
            rc = shiori_buf_putc(arena, '\n');
            if (rc < 0) {
                return rc;
            }
            return shiori_buf_append(arena, c, cl);
        }
        {
            size_t e = ll;

            rc = begin_block(p);
            if (rc < 0) {
                return rc;
            }
            p->leaf = LEAF_ICODE;
            p->leaf_off = arena->len;
            p->leaf_line = lno;
            p->info_len = 0;
            while (e > pos + 4u && line[e - 1u] == ' ') {
                e--;
            }
            return arena_line(p, line + pos + 4u, e - (pos + 4u));
        }
    }

    if (p->leaf == LEAF_PARA) {
        unsigned sl = setext_level(c, cl);

        if (sl != 0u) {
            ShioriBuf *a = arena;

            while (a->len > p->leaf_off && (a->data[a->len - 1u] == ' ' || a->data[a->len - 1u] == '\n')) {
                a->len--;
            }
            a->data[a->len] = '\0';
            rc = ev_push(p, SHIORI_EV_HEADING, (uint8_t)sl, 0, p->leaf_off, a->len - p->leaf_off,
                         p->leaf_line);
            p->leaf = LEAF_NONE;
            return rc;
        }
    }
    {
        unsigned level = 0;
        size_t cs = 0;
        size_t ce = 0;
        char fch = 0;
        size_t frun = 0;
        size_t is = 0;
        size_t ie = 0;

        if (parse_atx(c, cl, &level, &cs, &ce)) {
            size_t off;

            rc = close_leaf(p);
            if (rc < 0) {
                return rc;
            }
            rc = begin_block(p);
            if (rc < 0) {
                return rc;
            }
            off = arena->len;
            rc = shiori_buf_append(arena, c + cs, ce - cs);
            if (rc < 0) {
                return rc;
            }
            return ev_push(p, SHIORI_EV_HEADING, (uint8_t)level, 0, off, ce - cs, lno);
        }
        if (parse_fence(c, cl, &fch, &frun, &is, &ie)) {
            size_t il = ie - is;

            rc = close_leaf(p);
            if (rc < 0) {
                return rc;
            }
            rc = begin_block(p);
            if (rc < 0) {
                return rc;
            }
            if (il > MAX_INFO) {
                il = MAX_INFO;
            }
            rc = shiori_buf_append(arena, c + is, il);
            if (rc < 0) {
                return rc;
            }
            p->leaf = LEAF_FENCE;
            p->leaf_off = arena->len;
            p->leaf_line = lno;
            p->info_len = il;
            p->fence_ch = fch;
            p->fence_len = frun;
            p->fence_indent = ind;
            return 0;
        }
        if (is_thematic_break(c, cl)) {
            rc = close_leaf(p);
            if (rc < 0) {
                return rc;
            }
            rc = begin_block(p);
            if (rc < 0) {
                return rc;
            }
            return ev_push(p, SHIORI_EV_RULE, 0, 0, 0, 0, lno);
        }
    }

    /* paragraph text */
    if (p->leaf == LEAF_PARA) {
        rc = shiori_buf_putc(arena, '\n');
        if (rc < 0) {
            return rc;
        }
    } else {
        rc = begin_block(p);
        if (rc < 0) {
            return rc;
        }
        p->leaf = LEAF_PARA;
        p->leaf_off = arena->len;
        p->leaf_line = lno;
    }
    return shiori_buf_append(arena, c, cl);
}

int shiori_blocks_parse(ShioriBlocks *b, const char *s, size_t n)
{
    Parser p;
    size_t pos = 0;
    uint32_t lno = 0;
    int rc = 0;

    memset(b, 0, sizeof *b);
    shiori_buf_init(&b->arena, n * 2u + 64u);
    memset(&p, 0, sizeof p);
    p.b = b;

    while (pos < n && rc >= 0) {
        const char *line = s + pos;
        const char *nl = (const char *)memchr(line, '\n', n - pos);
        size_t ll = nl != NULL ? (size_t)(nl - line) : n - pos;
        int was_blank = 0;

        pos += ll + (nl != NULL ? 1u : 0u);
        rc = process_line(&p, line, ll, lno, &was_blank);
        if (rc >= 0 && !was_blank) {
            clear_blank(&p);
        }
        lno++;
    }
    if (rc >= 0) {
        rc = close_to(&p, 0);
    }
    if (rc >= 0) {
        rc = close_list(&p, 0);
    }
    if (rc < 0) {
        shiori_blocks_free(b);
        return rc;
    }
    return 0;
}
