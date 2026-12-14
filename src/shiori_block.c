/*
 * Block pass (M0): blank lines, ATX and setext headings, paragraphs.
 *
 * Constructs that belong to later milestones (lists, block quotes, code
 * blocks, thematic breaks) are not interpreted: their lines are shown as
 * literal paragraph text. A line that would start one of them while a
 * paragraph is open ends that paragraph and starts the next one without an
 * empty line in between ("tight"), so a plain list stays one item per line.
 *
 * The pass is a single loop over the lines of the sanitized text; there is no
 * recursion and no per-line rescanning.
 */
#include "shiori_internal.h"

#include <string.h>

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

/* A list item marker at the start of c[0..cl): "- ", "+ ", "* " or "N. " /
   "N) " (1 to 9 digits) followed by text. Sets *number (0 for a bullet). */
static int list_marker(const char *c, size_t cl, unsigned long *number)
{
    size_t i = 0;

    *number = 0;
    if ((c[0] == '-' || c[0] == '+' || c[0] == '*') && cl >= 2u && c[1] == ' ' &&
        !all_spaces(c + 1, cl - 1u)) {
        return 1;
    }
    while (i < cl && i < 10u && c[i] >= '0' && c[i] <= '9') {
        *number = *number * 10u + (unsigned long)(c[i] - '0');
        i++;
    }
    if (i >= 1u && i <= 9u && i + 1u < cl && (c[i] == '.' || c[i] == ')') && c[i + 1u] == ' ' &&
        !all_spaces(c + i + 1u, cl - i - 1u)) {
        return 1;
    }
    return 0;
}

/* A line (indent <= 3, non-blank) that would start a block interrupting a
   paragraph in CommonMark and that M0 does not render as a block. Inside a
   paragraph that itself began with a list marker, any numbered marker counts
   (CommonMark only lets "1." interrupt prose), so a plain list stays one item
   per line. */
static int is_interrupter(const char *c, size_t cl, int para_is_item)
{
    unsigned long number;

    if (c[0] == '>') {
        return 1;
    }
    if (is_thematic_break(c, cl)) {
        return 1;
    }
    if (list_marker(c, cl, &number) && (number == 0u || number == 1u || para_is_item)) {
        return 1;
    }
    if (c[0] == '`' || c[0] == '~') {
        size_t run = 0;

        while (run < cl && c[run] == c[0]) {
            run++;
        }
        if (run >= 3u && (c[0] == '~' || memchr(c + run, '`', cl - run) == NULL)) {
            return 1;
        }
    }
    return 0;
}

static int emit_block(ShioriInline *ic, ShioriLayout *lay, const char *s, size_t n,
                      unsigned base_el, int tight)
{
    int rc;

    shiori_lay_begin_block(lay, tight);
    rc = shiori_inline_render(ic, lay, s, n, base_el);
    if (rc < 0) {
        return rc;
    }
    return shiori_lay_end_block(lay);
}

static void trim_trailing_spaces(ShioriBuf *b)
{
    while (b->len > 0u && b->data[b->len - 1u] == ' ') {
        b->len--;
    }
    if (b->data != NULL) {
        b->data[b->len] = '\0';
    }
}

int shiori_blocks_render(const char *s, size_t n, ShioriLayout *lay)
{
    ShioriInline ic;
    ShioriBuf para;
    size_t pos = 0;
    int in_para = 0;
    int para_tight = 0;
    int para_is_item = 0;
    int rc = 0;

    shiori_inline_init(&ic);
    shiori_buf_init(&para, n);

    while (pos < n && rc >= 0) {
        const char *line = s + pos;
        const char *nl = (const char *)memchr(line, '\n', n - pos);
        size_t ll = nl != NULL ? (size_t)(nl - line) : n - pos;
        size_t ind = 0;
        const char *c;
        size_t cl;
        unsigned level = 0;
        size_t cs = 0;
        size_t ce = 0;
        int interrupted = 0;

        pos += ll + (nl != NULL ? 1u : 0u);
        while (ind < ll && line[ind] == ' ') {
            ind++;
        }
        c = line + ind;
        cl = ll - ind;

        if (cl == 0u) { /* blank line */
            if (in_para) {
                trim_trailing_spaces(&para);
                rc = emit_block(&ic, lay, para.data, para.len, SHIORI_EL_TEXT, para_tight);
                para.len = 0;
                in_para = 0;
            }
            continue;
        }

        if (ind <= 3u) {
            if (parse_atx(c, cl, &level, &cs, &ce)) {
                if (in_para) {
                    trim_trailing_spaces(&para);
                    rc = emit_block(&ic, lay, para.data, para.len, SHIORI_EL_TEXT, para_tight);
                    para.len = 0;
                    in_para = 0;
                    if (rc < 0) {
                        break;
                    }
                }
                rc = emit_block(&ic, lay, c + cs, ce - cs, level, 0);
                continue;
            }
            if (in_para) {
                unsigned sl = setext_level(c, cl);

                if (sl != 0u) {
                    trim_trailing_spaces(&para);
                    rc = emit_block(&ic, lay, para.data, para.len, sl, 0);
                    para.len = 0;
                    in_para = 0;
                    continue;
                }
                if (is_interrupter(c, cl, para_is_item)) {
                    trim_trailing_spaces(&para);
                    rc = emit_block(&ic, lay, para.data, para.len, SHIORI_EL_TEXT, para_tight);
                    para.len = 0;
                    in_para = 0;
                    interrupted = 1;
                    if (rc < 0) {
                        break;
                    }
                }
            }
        }

        if (!in_para) {
            unsigned long number;

            in_para = 1;
            para_tight = interrupted;
            para_is_item = ind <= 3u && list_marker(c, cl, &number);
        } else {
            rc = shiori_buf_putc(&para, '\n');
            if (rc < 0) {
                break;
            }
        }
        rc = shiori_buf_append(&para, c, cl);
    }

    if (rc >= 0 && in_para) {
        trim_trailing_spaces(&para);
        rc = emit_block(&ic, lay, para.data, para.len, SHIORI_EL_TEXT, para_tight);
    }
    shiori_buf_free(&para);
    shiori_inline_free(&ic);
    return rc < 0 ? rc : 0;
}
