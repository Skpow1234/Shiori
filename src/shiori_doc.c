/*
 * The document-structure API (shiori_doc_*) and the collector that the layout
 * fills while it renders: heading outline and link table.
 *
 * A ShioriDoc owns three things, all allocated through shiori_mem_*: the
 * rendered text, the line offset table, and the collector (records plus one
 * string pool). Nothing is shared with the caller or between documents.
 */
#include "shiori_internal.h"

#include <string.h>

/* The string pool (heading texts, link texts and targets) never grows past
   this; every string in it is a copy of at most the same amount of input. */
#define POOL_LIMIT ((size_t)16777216)

struct ShioriDoc {
    char *text;
    size_t len;
    size_t *line_off;
    size_t nlines;
    ShioriCollect col;
};

/* ------------------------------------------------------------------ */
/* Collector                                                           */
/* ------------------------------------------------------------------ */

void shiori_collect_init(ShioriCollect *c)
{
    memset(c, 0, sizeof *c);
    shiori_buf_init(&c->pool, POOL_LIMIT);
    shiori_buf_init(&c->htext, SHIORI_MAX_INPUT_LEN + 1u);
}

void shiori_collect_free(ShioriCollect *c)
{
    shiori_buf_free(&c->pool);
    shiori_buf_free(&c->htext);
    shiori_mem_free(c->heads);
    shiori_mem_free(c->links);
    memset(c, 0, sizeof *c);
}

int shiori_collect_store(ShioriCollect *c, const char *s, size_t n, size_t *off)
{
    int rc;

    *off = c->pool.len;
    rc = shiori_buf_append(&c->pool, s, n);
    if (rc < 0) {
        return rc;
    }
    return shiori_buf_putc(&c->pool, '\0');
}

int shiori_collect_add_link(ShioriCollect *c, size_t *idx)
{
    if (c->nlinks >= (size_t)SHIORI_MAX_LINKS) {
        return SHIORI_ERR_TOO_LONG;
    }
    if (c->nlinks == c->clinks) {
        size_t ncap = c->clinks == 0u ? 16u : c->clinks * 2u;
        ShioriLinkRec *p;

        if (ncap > (size_t)SHIORI_MAX_LINKS) {
            ncap = (size_t)SHIORI_MAX_LINKS;
        }
        p = (ShioriLinkRec *)shiori_mem_realloc(c->links, ncap * sizeof *p);
        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        c->links = p;
        c->clinks = ncap;
    }
    memset(&c->links[c->nlinks], 0, sizeof c->links[0]);
    *idx = c->nlinks++;
    return 0;
}

int shiori_collect_add_heading(ShioriCollect *c, int level, size_t line, size_t src_line,
                               const char *text, size_t text_len)
{
    ShioriHeadRec *h;
    size_t off = 0;
    int rc;

    if (c->nheads >= (size_t)SHIORI_MAX_HEADINGS) {
        return SHIORI_ERR_TOO_LONG;
    }
    if (c->nheads == c->cheads) {
        size_t ncap = c->cheads == 0u ? 16u : c->cheads * 2u;
        ShioriHeadRec *p;

        if (ncap > (size_t)SHIORI_MAX_HEADINGS) {
            ncap = (size_t)SHIORI_MAX_HEADINGS;
        }
        p = (ShioriHeadRec *)shiori_mem_realloc(c->heads, ncap * sizeof *p);
        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        c->heads = p;
        c->cheads = ncap;
    }
    rc = shiori_collect_store(c, text, text_len, &off);
    if (rc < 0) {
        return rc;
    }
    h = &c->heads[c->nheads++];
    memset(h, 0, sizeof *h);
    h->pub.level = level;
    h->pub.line = line;
    h->pub.src_line = src_line;
    h->pub.text_len = text_len;
    h->text_off = off;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Document                                                            */
/* ------------------------------------------------------------------ */

static int build_lines(ShioriDoc *d)
{
    size_t i;
    size_t n = 0;
    size_t k = 1;

    if (d->len == 0u) {
        d->nlines = 0;
        return 0;
    }
    for (i = 0; i < d->len; i++) {
        if (d->text[i] == '\n') {
            n++;
        }
    }
    d->nlines = n + 1u;
    d->line_off = (size_t *)shiori_mem_alloc(d->nlines * sizeof *d->line_off);
    if (d->line_off == NULL) {
        return SHIORI_ERR_NOMEM;
    }
    d->line_off[0] = 0;
    for (i = 0; i < d->len; i++) {
        if (d->text[i] == '\n') {
            d->line_off[k++] = i + 1u;
        }
    }
    return 0;
}

int shiori_doc_open(ShioriDoc **out, const char *md, size_t len, const ShioriOptions *opts)
{
    ShioriOptions o;
    ShioriTheme theme;
    ShioriLayout lay;
    ShioriDoc *d;
    size_t i;
    int rc;

    if (out == NULL) {
        return SHIORI_ERR_ARG;
    }
    *out = NULL;
    if (md == NULL && len != 0u) {
        return SHIORI_ERR_ARG;
    }
    rc = shiori_check_options(opts, &o, &theme);
    if (rc < 0) {
        return rc;
    }
    if (len > SHIORI_MAX_INPUT_LEN) {
        return SHIORI_ERR_TOO_LONG;
    }
    d = (ShioriDoc *)shiori_mem_alloc(sizeof *d);
    if (d == NULL) {
        return SHIORI_ERR_NOMEM;
    }
    memset(d, 0, sizeof *d);
    shiori_collect_init(&d->col);

    rc = shiori_render_core(&lay, md, len, &o, &theme, &d->col);
    if (rc < 0) {
        shiori_doc_close(d);
        return rc;
    }
    d->len = lay.out.len;
    if (lay.out.data != NULL) {
        d->text = lay.out.data;
        lay.out.data = NULL;
        lay.out.len = 0;
        lay.out.cap = 0;
    } else {
        d->text = (char *)shiori_mem_alloc(1u);
        if (d->text == NULL) {
            shiori_lay_free(&lay);
            shiori_doc_close(d);
            return SHIORI_ERR_NOMEM;
        }
        d->text[0] = '\0';
    }
    shiori_lay_free(&lay);

    rc = build_lines(d);
    if (rc < 0) {
        shiori_doc_close(d);
        return rc;
    }
    /* The pool is final: turn offsets into pointers. */
    if (d->col.pool.data == NULL) {
        rc = shiori_buf_putc(&d->col.pool, '\0'); /* a valid (empty) string base */
        if (rc < 0) {
            shiori_doc_close(d);
            return rc;
        }
    }
    for (i = 0; i < d->col.nheads; i++) {
        d->col.heads[i].pub.text = d->col.pool.data + d->col.heads[i].text_off;
    }
    for (i = 0; i < d->col.nlinks; i++) {
        ShioriLinkRec *r = &d->col.links[i];

        r->pub.text = d->col.pool.data + r->text_off;
        r->pub.url = d->col.pool.data + r->url_off;
    }
    *out = d;
    return 0;
}

void shiori_doc_close(ShioriDoc *doc)
{
    if (doc == NULL) {
        return;
    }
    shiori_mem_free(doc->text);
    shiori_mem_free(doc->line_off);
    shiori_collect_free(&doc->col);
    shiori_mem_free(doc);
}

const char *shiori_doc_text(const ShioriDoc *doc, size_t *len)
{
    if (doc == NULL) {
        if (len != NULL) {
            *len = 0;
        }
        return NULL;
    }
    if (len != NULL) {
        *len = doc->len;
    }
    return doc->text;
}

size_t shiori_doc_line_count(const ShioriDoc *doc)
{
    return doc != NULL ? doc->nlines : 0u;
}

const char *shiori_doc_line(const ShioriDoc *doc, size_t i, size_t *len)
{
    size_t end;

    if (len != NULL) {
        *len = 0;
    }
    if (doc == NULL || i >= doc->nlines) {
        return NULL;
    }
    end = i + 1u < doc->nlines ? doc->line_off[i + 1u] - 1u : doc->len;
    if (len != NULL) {
        *len = end - doc->line_off[i];
    }
    return doc->text + doc->line_off[i];
}

size_t shiori_doc_heading_count(const ShioriDoc *doc)
{
    return doc != NULL ? doc->col.nheads : 0u;
}

const ShioriHeading *shiori_doc_heading(const ShioriDoc *doc, size_t i)
{
    if (doc == NULL || i >= doc->col.nheads) {
        return NULL;
    }
    return &doc->col.heads[i].pub;
}

size_t shiori_doc_link_count(const ShioriDoc *doc)
{
    return doc != NULL ? doc->col.nlinks : 0u;
}

const ShioriLink *shiori_doc_link(const ShioriDoc *doc, size_t i)
{
    if (doc == NULL || i >= doc->col.nlinks) {
        return NULL;
    }
    return &doc->col.links[i].pub;
}
