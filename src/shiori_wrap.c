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
 * Output is assembled as styled runs: consecutive text of the same style is
 * collected and rendered once with irodori_render (SGR open ... reset), and
 * every run is flushed before a line ends, so each line stands on its own.
 */
#include "shiori_internal.h"

#include <string.h>

static int map_irodori_err(int rc)
{
    return rc == IRODORI_ERR_TOO_LONG ? SHIORI_ERR_TOO_LONG : SHIORI_ERR_ARG;
}

void shiori_lay_init(ShioriLayout *lay, int width, irodori_color_level level,
                     const ShioriTheme *theme)
{
    memset(lay, 0, sizeof *lay);
    shiori_buf_init(&lay->out, SHIORI_MAX_OUTPUT_LEN);
    shiori_buf_init(&lay->run, SHIORI_RUN_FLUSH_BYTES + SHIORI_MAX_WORD_BYTES);
    shiori_buf_init(&lay->word, SHIORI_MAX_WORD_BYTES);
    shiori_buf_init(&lay->tmp, SHIORI_MAX_WORD_BYTES + 16u);
    lay->theme = *theme;
    lay->level = level;
    lay->width = width;
    lay->sep_nl = 1;
}

void shiori_lay_free(ShioriLayout *lay)
{
    shiori_buf_free(&lay->out);
    shiori_buf_free(&lay->run);
    shiori_buf_free(&lay->word);
    shiori_buf_free(&lay->tmp);
    shiori_mem_free(lay->frags);
    lay->frags = NULL;
    lay->nfrag = 0;
    lay->cfrag = 0;
}

/* ------------------------------------------------------------------ */
/* Lines and styled runs                                               */
/* ------------------------------------------------------------------ */

static int flush_run(ShioriLayout *lay)
{
    IrodoriStyle st;
    int need;
    int wrote;
    int rc;

    if (lay->run.len == 0u) {
        return 0;
    }
    st = shiori_theme_compose(&lay->theme, lay->run_style);
    need = irodori_render(NULL, 0, lay->run.data, st, lay->level);
    if (need < 0) {
        return map_irodori_err(need);
    }
    rc = shiori_buf_reserve(&lay->out, (size_t)need);
    if (rc < 0) {
        return rc;
    }
    wrote = irodori_render(lay->out.data + lay->out.len, lay->out.cap - lay->out.len,
                           lay->run.data, st, lay->level);
    if (wrote != need) {
        return SHIORI_ERR_ARG;
    }
    lay->out.len += (size_t)need;
    lay->run.len = 0;
    lay->run.data[0] = '\0';
    return 0;
}

static int ensure_line(ShioriLayout *lay)
{
    if (!lay->line_open) {
        if (lay->any_line) {
            int i;

            for (i = 0; i < lay->sep_nl; i++) {
                int rc = shiori_buf_putc(&lay->out, '\n');

                if (rc < 0) {
                    return rc;
                }
            }
        }
        lay->line_open = 1;
        lay->any_line = 1;
        lay->sep_nl = 1;
    }
    return 0;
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

static int put(ShioriLayout *lay, unsigned style, const char *s, size_t n)
{
    int rc = ensure_line(lay);

    if (rc < 0) {
        return rc;
    }
    if (lay->run.len > 0u &&
        (lay->run_style != style || n > SHIORI_RUN_FLUSH_BYTES - lay->run.len)) {
        rc = flush_run(lay);
        if (rc < 0) {
            return rc;
        }
    }
    lay->run_style = style;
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
}

static int frag_add(ShioriLayout *lay, unsigned style)
{
    if (lay->nfrag > 0u && lay->frags[lay->nfrag - 1u].style == style) {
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
    lay->nfrag++;
    return 0;
}

/* Put word bytes [a, b) on the line, keeping the fragment styles. Calls for
   one word must use non-decreasing ranges. */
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
        rc = put(lay, lay->frags[lay->fcur].style, lay->word.data + a, e - a);
        if (rc < 0) {
            return rc;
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
            rc = put(lay, lay->pending_style, " ", 1u);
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
        rc = shiori_buf_append(&lay->word, s, take);
        if (rc < 0) {
            return rc;
        }
        rc = frag_add(lay, style);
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

void shiori_lay_begin_block(ShioriLayout *lay, int tight)
{
    lay->sep_nl = (lay->any_line && !tight) ? 2 : 1;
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
