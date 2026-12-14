/*
 * Layout: greedy word wrap with widths from Irodori, and per-line
 * self-contained styled output.
 *
 * The inline pass feeds styled text. Text is collected into a "word" (a run of
 * non-space characters, possibly made of several styled fragments); a space
 * only waits as `pending_space` until the next word is known to fit on the
 * same line, so a line never starts or ends with a space. A word that fits on
 * an empty line moves to the next line; a word wider than the line is split
 * into pieces at unit boundaries (irodori_truncate decides where, over a small
 * window so long words stay linear).
 *
 * Output is assembled as styled runs: consecutive text of the same style (and
 * hyperlink) is collected and rendered once with irodori_render (SGR open ...
 * reset), and every run is flushed before a line ends, so each line stands on
 * its own. A block can have a margin (quote bars, list markers, indentation):
 * it is written at the start of every line and the content width shrinks by
 * its columns.
 */
#include "shiori_internal.h"

#include <string.h>

#define NO_REC ((size_t)-1)

static int map_irodori_err(int rc)
{
    return rc == IRODORI_ERR_TOO_LONG ? SHIORI_ERR_TOO_LONG : SHIORI_ERR_ARG;
}

void shiori_lay_init(ShioriLayout *lay, int width, irodori_color_level level,
                     const ShioriTheme *theme, uint32_t flags, ShioriCollect *col)
{
    memset(lay, 0, sizeof *lay);
    shiori_buf_init(&lay->out, SHIORI_MAX_OUTPUT_LEN);
    shiori_buf_init(&lay->run, SHIORI_RUN_FLUSH_BYTES + SHIORI_MAX_WORD_BYTES);
    shiori_buf_init(&lay->word, SHIORI_MAX_WORD_BYTES);
    shiori_buf_init(&lay->tmp, SHIORI_MAX_WORD_BYTES + 16u);
    shiori_buf_init(&lay->osc_urls, SHIORI_MAX_OUTPUT_LEN);
    lay->theme = *theme;
    lay->level = level;
    lay->flags = flags;
    lay->total_width = width;
    lay->width = width;
    lay->block_first_line = -1;
    lay->col = col;
    lay->mark_rec = NO_REC;
}

void shiori_lay_free(ShioriLayout *lay)
{
    shiori_buf_free(&lay->out);
    shiori_buf_free(&lay->run);
    shiori_buf_free(&lay->word);
    shiori_buf_free(&lay->tmp);
    shiori_buf_free(&lay->osc_urls);
    shiori_mem_free(lay->frags);
    shiori_mem_free(lay->osc_off);
    shiori_mem_free(lay->marks);
    lay->frags = NULL;
    lay->osc_off = NULL;
    lay->marks = NULL;
    lay->nfrag = 0;
    lay->cfrag = 0;
    lay->n_osc = 0;
    lay->c_osc = 0;
    lay->nmarks = 0;
    lay->cmarks = 0;
}

size_t shiori_lay_line_count(const ShioriLayout *lay)
{
    return lay->any_line ? (size_t)lay->nl_count + 1u : 0u;
}

/* ------------------------------------------------------------------ */
/* Lines and styled runs                                               */
/* ------------------------------------------------------------------ */

/* Append `text` (NUL-terminated) rendered in `st` to the output. */
static int emit_styled(ShioriLayout *lay, const char *text, IrodoriStyle st)
{
    int need = irodori_render(NULL, 0, text, st, lay->level);
    int wrote;
    int rc;

    if (need < 0) {
        return map_irodori_err(need);
    }
    rc = shiori_buf_reserve(&lay->out, (size_t)need);
    if (rc < 0) {
        return rc;
    }
    wrote = irodori_render(lay->out.data + lay->out.len, lay->out.cap - lay->out.len, text, st,
                           lay->level);
    if (wrote != need) {
        return SHIORI_ERR_ARG;
    }
    lay->out.len += (size_t)need;
    return 0;
}

static int flush_run(ShioriLayout *lay)
{
    IrodoriStyle st;
    int rc;

    if (lay->run.len == 0u) {
        return 0;
    }
    if (lay->run_link != 0u) {
        rc = shiori_buf_append(&lay->out, "\x1b]8;;", 5u);
        if (rc < 0) {
            return rc;
        }
        rc = shiori_buf_append(&lay->out, lay->osc_urls.data + lay->osc_off[lay->run_link - 1u],
                               strlen(lay->osc_urls.data + lay->osc_off[lay->run_link - 1u]));
        if (rc < 0) {
            return rc;
        }
        rc = shiori_buf_append(&lay->out, "\x1b\\", 2u);
        if (rc < 0) {
            return rc;
        }
    }
    st = shiori_theme_compose(&lay->theme, lay->run_style);
    rc = emit_styled(lay, lay->run.data, st);
    if (rc < 0) {
        return rc;
    }
    if (lay->run_link != 0u) {
        rc = shiori_buf_append(&lay->out, "\x1b]8;;\x1b\\", 7u);
        if (rc < 0) {
            return rc;
        }
    }
    lay->run.len = 0;
    lay->run.data[0] = '\0';
    return 0;
}

/* Number of leading pieces up to and including the last styled one. */
static unsigned styled_end(const ShioriPiece *p, unsigned n)
{
    unsigned i;
    unsigned end = 0;

    for (i = 0; i < n; i++) {
        if (p[i].el != SHIORI_PIECE_RAW && p[i].len > 0u) {
            end = i + 1u;
        }
    }
    return end;
}

static int write_pieces(ShioriLayout *lay, const ShioriPiece *p, unsigned n)
{
    unsigned i;

    for (i = 0; i < n; i++) {
        int rc;

        if (p[i].len == 0u) {
            continue;
        }
        if (p[i].el == SHIORI_PIECE_RAW) {
            rc = shiori_buf_append(&lay->out, p[i].text, p[i].len);
        } else {
            rc = emit_styled(lay, p[i].text, lay->theme.style[p[i].el]);
        }
        if (rc < 0) {
            return rc;
        }
    }
    return 0;
}

/* Open a line: the newline(s) after the previous line, the separator empty
   line (with its margin) and the block margin. `trim` = a line without
   content: trailing unstyled padding of the margin is dropped. */
static int open_line(ShioriLayout *lay, int trim)
{
    const ShioriPiece *p = NULL;
    unsigned n = 0;
    int rc;

    if (lay->line_open) {
        return 0;
    }
    if (lay->any_line) {
        rc = shiori_buf_putc(&lay->out, '\n');
        if (rc < 0) {
            return rc;
        }
        lay->nl_count++;
        if (lay->sep_blank) {
            if (lay->sep != NULL) {
                rc = write_pieces(lay, lay->sep->rest, styled_end(lay->sep->rest, lay->sep->n));
                if (rc < 0) {
                    return rc;
                }
            }
            rc = shiori_buf_putc(&lay->out, '\n');
            if (rc < 0) {
                return rc;
            }
            lay->nl_count++;
        }
    }
    lay->sep_blank = 0;
    if (lay->block_first_line < 0) {
        lay->block_first_line = lay->nl_count;
    }
    if (lay->pre != NULL) {
        p = lay->line_in_block == 0 ? lay->pre->first : lay->pre->rest;
        n = lay->pre->n;
        if (trim) {
            n = styled_end(p, n);
        }
        rc = write_pieces(lay, p, n);
        if (rc < 0) {
            return rc;
        }
    }
    lay->line_in_block++;
    lay->line_open = 1;
    lay->any_line = 1;
    return 0;
}

static int ensure_line(ShioriLayout *lay)
{
    return open_line(lay, 0);
}

static int end_line(ShioriLayout *lay)
{
    int rc = flush_run(lay);

    lay->line_open = 0;
    lay->line_has = 0;
    lay->line_cols = 0;
    lay->pending_space = 0;
    return rc;
}

static int put(ShioriLayout *lay, unsigned style, uint32_t link, const char *s, size_t n)
{
    int rc = ensure_line(lay);

    if (rc < 0) {
        return rc;
    }
    if (lay->run.len > 0u && (lay->run_style != style || lay->run_link != link ||
                              n > SHIORI_RUN_FLUSH_BYTES - lay->run.len)) {
        rc = flush_run(lay);
        if (rc < 0) {
            return rc;
        }
    }
    lay->run_style = style;
    lay->run_link = link;
    rc = shiori_buf_append(&lay->run, s, n);
    if (rc < 0) {
        return rc;
    }
    lay->line_has = 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Words                                                               */
/* ------------------------------------------------------------------ */

static void reset_word(ShioriLayout *lay)
{
    lay->word.len = 0;
    if (lay->word.data != NULL) {
        lay->word.data[0] = '\0';
    }
    lay->nfrag = 0;
    lay->fcur = 0;
    lay->nmarks = 0;
    lay->mcur = 0;
}

static int frag_add(ShioriLayout *lay, unsigned style, uint32_t link)
{
    if (lay->nfrag > 0u && lay->frags[lay->nfrag - 1u].style == style &&
        lay->frags[lay->nfrag - 1u].link == link) {
        lay->frags[lay->nfrag - 1u].end = lay->word.len;
        return 0;
    }
    if (lay->nfrag == lay->cfrag) {
        size_t new_cap = lay->cfrag == 0u ? 16u : lay->cfrag * 2u;
        ShioriFrag *p = (ShioriFrag *)shiori_mem_realloc(lay->frags, new_cap * sizeof *p);

        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        lay->frags = p;
        lay->cfrag = new_cap;
    }
    lay->frags[lay->nfrag].end = lay->word.len;
    lay->frags[lay->nfrag].style = style;
    lay->frags[lay->nfrag].link = link;
    lay->nfrag++;
    return 0;
}

static int mark_add(ShioriLayout *lay, size_t off, size_t rec)
{
    if (lay->nmarks == lay->cmarks) {
        size_t new_cap = lay->cmarks == 0u ? 8u : lay->cmarks * 2u;
        ShioriMark *p = (ShioriMark *)shiori_mem_realloc(lay->marks, new_cap * sizeof *p);

        if (p == NULL) {
            return SHIORI_ERR_NOMEM;
        }
        lay->marks = p;
        lay->cmarks = new_cap;
    }
    lay->marks[lay->nmarks].off = off;
    lay->marks[lay->nmarks].rec = rec;
    lay->nmarks++;
    return 0;
}

/* Put word bytes [a, b) on the line, keeping the fragment styles. Calls for
   one word must use non-decreasing ranges. Link marks that start inside the
   range learn the line they landed on. */
static int put_range(ShioriLayout *lay, size_t a, size_t b)
{
    while (a < b) {
        size_t e;
        int rc;

        while (lay->fcur < lay->nfrag && lay->frags[lay->fcur].end <= a) {
            lay->fcur++;
        }
        if (lay->fcur >= lay->nfrag) {
            return SHIORI_ERR_ARG; /* cannot happen: the last fragment ends at word.len */
        }
        e = lay->frags[lay->fcur].end;
        if (e > b) {
            e = b;
        }
        rc = put(lay, lay->frags[lay->fcur].style, lay->frags[lay->fcur].link,
                 lay->word.data + a, e - a);
        if (rc < 0) {
            return rc;
        }
        while (lay->mcur < lay->nmarks && lay->marks[lay->mcur].off < e) {
            if (lay->col != NULL) {
                lay->col->links[lay->marks[lay->mcur].rec].pub.line = (size_t)lay->nl_count;
            }
            lay->mcur++;
        }
        a = e;
    }
    return 0;
}

static size_t utf8_step(const char *p, size_t n)
{
    unsigned char c = (unsigned char)p[0];
    size_t k = c < 0xC0u ? 1u : (c < 0xE0u ? 2u : (c < 0xF0u ? 3u : 4u));

    return k > n ? n : k;
}

/* A unit wider than the line (a long emoji ZWJ sequence, for example) cannot
   be placed whole: take its first code point plus the zero-width code points
   that follow (a ZWJ stays with the character before it). Always >= 1 byte. */
static size_t forced_step(const char *p, size_t n)
{
    size_t k = utf8_step(p, n);

    while (k < n) {
        size_t s = utf8_step(p + k, n - k);

        if (irodori_width(p + k, s) != 0) {
            break;
        }
        k += s;
    }
    return k;
}

/* Bytes of p[0..n) to put on one line of `cols` columns: the longest prefix
   of whole units that fits, at least one code point so the caller always
   makes progress. Works on a window of the word, grown until it holds more
   than `cols` columns, so the cost is linear in the consumed text. */
static int cut_len(ShioriLayout *lay, const char *p, size_t n, int cols, size_t *k)
{
    size_t win = (size_t)cols * 4u + 16u;
    int r;

    for (;;) {
        int tw;

        if (win >= n) {
            win = n;
        } else {
            while (win > 0u && ((unsigned char)p[win] & 0xC0u) == 0x80u) {
                win--;
            }
            if (win == 0u) {
                win = utf8_step(p, n);
            }
        }
        tw = irodori_width(p, win);
        if (tw < 0) {
            return map_irodori_err(tw);
        }
        if (tw > cols || win == n) {
            break;
        }
        win *= 2u;
    }
    lay->tmp.len = 0;
    r = shiori_buf_reserve(&lay->tmp, win);
    if (r < 0) {
        return r;
    }
    r = irodori_truncate(lay->tmp.data, lay->tmp.cap, p, win, cols, NULL);
    if (r < 0) {
        return map_irodori_err(r);
    }
    if (r == 0 || (size_t)r > win || memcmp(lay->tmp.data, p, (size_t)r) != 0) {
        *k = forced_step(p, n); /* a unit wider than the line: split it */
    } else {
        *k = (size_t)r;
    }
    return 0;
}

static int flush_word(ShioriLayout *lay)
{
    int w;
    int sp;
    int rc;
    size_t len = lay->word.len;

    if (len == 0u) {
        return 0;
    }
    w = irodori_width(lay->word.data, len);
    if (w < 0) {
        return map_irodori_err(w);
    }
    sp = (lay->pending_space && lay->line_has) ? 1 : 0;

    if (w > lay->width) {
        size_t pos = 0;

        if (lay->line_has) {
            rc = end_line(lay);
            if (rc < 0) {
                return rc;
            }
        }
        lay->pending_space = 0;
        while (pos < len) {
            size_t k = 0;

            rc = cut_len(lay, lay->word.data + pos, len - pos, lay->width, &k);
            if (rc < 0) {
                return rc;
            }
            rc = put_range(lay, pos, pos + k);
            if (rc < 0) {
                return rc;
            }
            pos += k;
            if (pos < len) {
                rc = end_line(lay);
                if (rc < 0) {
                    return rc;
                }
            } else {
                int lw = irodori_width(lay->word.data + (pos - k), k);

                if (lw < 0) {
                    return map_irodori_err(lw);
                }
                lay->line_cols = lw;
            }
        }
    } else {
        if (lay->line_cols + sp + w > lay->width) {
            rc = end_line(lay);
            if (rc < 0) {
                return rc;
            }
            sp = 0;
        }
        if (sp) {
            rc = put(lay, lay->pending_style, lay->pending_link, " ", 1u);
            if (rc < 0) {
                return rc;
            }
        }
        rc = put_range(lay, 0, len);
        if (rc < 0) {
            return rc;
        }
        lay->line_cols += sp + w;
        lay->pending_space = 0;
    }
    reset_word(lay);
    return 0;
}

static int word_add(ShioriLayout *lay, unsigned style, const char *s, size_t n)
{
    while (n > 0u) {
        size_t room = SHIORI_MAX_WORD_BYTES - lay->word.len;
        size_t take;
        size_t before;
        int rc;

        if (room == 0u) {
            rc = flush_word(lay);
            if (rc < 0) {
                return rc;
            }
            continue;
        }
        take = n < room ? n : room;
        if (take < n) {
            while (take > 0u && ((unsigned char)s[take] & 0xC0u) == 0x80u) {
                take--;
            }
        }
        if (take == 0u) {
            if (lay->word.len > 0u) {
                rc = flush_word(lay);
                if (rc < 0) {
                    return rc;
                }
                continue;
            }
            take = 1u; /* malformed text only: keep moving */
        }
        before = lay->word.len;
        rc = shiori_buf_append(&lay->word, s, take);
        if (rc < 0) {
            return rc;
        }
        if (lay->mark_rec != NO_REC) {
            rc = mark_add(lay, before, lay->mark_rec);
            if (rc < 0) {
                return rc;
            }
            lay->mark_rec = NO_REC;
        }
        rc = frag_add(lay, style, lay->cur_link);
        if (rc < 0) {
            return rc;
        }
        s += take;
        n -= take;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Public (internal) layout API                                        */
/* ------------------------------------------------------------------ */

void shiori_lay_begin_block(ShioriLayout *lay, int blank, const ShioriPrefix *pre,
                            const ShioriPrefix *sep)
{
    lay->sep_blank = blank;
    lay->pre = pre;
    lay->sep = sep;
    lay->width = lay->total_width - (pre != NULL ? pre->cols : 0);
    lay->line_in_block = 0;
    lay->block_first_line = -1;
    lay->cur_link = 0;
    lay->mark_rec = NO_REC;
    lay->osc_urls.len = 0;
    if (lay->osc_urls.data != NULL) {
        lay->osc_urls.data[0] = '\0';
    }
    lay->n_osc = 0;
}

int shiori_lay_space(ShioriLayout *lay, unsigned style)
{
    int rc = flush_word(lay);

    if (rc < 0) {
        return rc;
    }
    if (lay->line_has) {
        lay->pending_space = 1;
        lay->pending_style = style;
        lay->pending_link = lay->cur_link;
    }
    return 0;
}

int shiori_lay_text(ShioriLayout *lay, unsigned style, const char *s, size_t n)
{
    size_t i = 0;

    while (i < n) {
        if (s[i] == ' ' || s[i] == '\n') {
            int rc = shiori_lay_space(lay, style);

            if (rc < 0) {
                return rc;
            }
            while (i < n && (s[i] == ' ' || s[i] == '\n')) {
                i++;
            }
        } else {
            size_t j = i;
            int rc;

            while (j < n && s[j] != ' ' && s[j] != '\n') {
                j++;
            }
            rc = word_add(lay, style, s + i, j - i);
            if (rc < 0) {
                return rc;
            }
            i = j;
        }
    }
    return 0;
}

int shiori_lay_hard_break(ShioriLayout *lay)
{
    int rc = flush_word(lay);

    if (rc < 0) {
        return rc;
    }
    if (lay->line_open) {
        return end_line(lay);
    }
    return 0;
}

int shiori_lay_end_block(ShioriLayout *lay)
{
    int rc = flush_word(lay);

    if (rc < 0) {
        return rc;
    }
    return end_line(lay);
}

int shiori_lay_margin_line(ShioriLayout *lay)
{
    int rc = open_line(lay, 1);

    if (rc < 0) {
        return rc;
    }
    return end_line(lay);
}

int shiori_lay_verbatim(ShioriLayout *lay, unsigned style, const char *s, size_t n)
{
    int rc;

    if (n == 0u) {
        return shiori_lay_margin_line(lay);
    }
    lay->pending_space = 0;
    rc = word_add(lay, style, s, n);
    if (rc < 0) {
        return rc;
    }
    rc = flush_word(lay);
    if (rc < 0) {
        return rc;
    }
    return end_line(lay);
}

int shiori_lay_repeat(ShioriLayout *lay, unsigned style, const char *ch, int n)
{
    int i;
    int rc;

    if (n <= 0) {
        return 0;
    }
    lay->tmp.len = 0;
    for (i = 0; i < n; i++) {
        rc = shiori_buf_append(&lay->tmp, ch, 3u);
        if (rc < 0) {
            return rc;
        }
    }
    rc = put(lay, style, 0u, lay->tmp.data, lay->tmp.len);
    if (rc < 0) {
        return rc;
    }
    lay->line_cols = n;
    return end_line(lay);
}

int shiori_lay_link_begin(ShioriLayout *lay, size_t rec, const char *url, size_t n, int osc)
{
    int rc;

    lay->mark_rec = rec;
    lay->cur_link = 0;
    if (osc && (lay->flags & SHIORI_OSC8) != 0u) {
        if (lay->n_osc == lay->c_osc) {
            size_t new_cap = lay->c_osc == 0u ? 8u : lay->c_osc * 2u;
            size_t *p = (size_t *)shiori_mem_realloc(lay->osc_off, new_cap * sizeof *p);

            if (p == NULL) {
                return SHIORI_ERR_NOMEM;
            }
            lay->osc_off = p;
            lay->c_osc = new_cap;
        }
        lay->osc_off[lay->n_osc] = lay->osc_urls.len;
        rc = shiori_url_encode(&lay->osc_urls, url, n);
        if (rc < 0) {
            return rc;
        }
        rc = shiori_buf_putc(&lay->osc_urls, '\0');
        if (rc < 0) {
            return rc;
        }
        lay->n_osc++;
        lay->cur_link = (uint32_t)lay->n_osc;
    }
    return 0;
}

void shiori_lay_link_end(ShioriLayout *lay)
{
    if (lay->mark_rec != NO_REC && lay->col != NULL) {
        /* a link without any text: the line it would have started on */
        lay->col->links[lay->mark_rec].pub.line =
            lay->any_line ? (size_t)lay->nl_count + (lay->line_open ? 0u : 1u) : 0u;
    }
    lay->mark_rec = NO_REC;
    lay->cur_link = 0;
}
