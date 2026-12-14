/* Opt-in deterministic mutation fuzzer (build with -DSHIORI_BUILD_FUZZ=ON,
   CTest label `fuzz`). Starts from a seed corpus of Markdown, applies random
   mutations (byte flips, "interesting" bytes, deletions, duplications,
   splices) and renders every result at a random width and color level.
   Every output must pass the validator (only SGR escapes, valid UTF-8, lines
   within the width, self-contained lines), the size query must equal the
   written length, and a too-small buffer must fail all-or-nothing.
   Meant to run under the ASan/UBSan build.
   Environment: SHIORI_FUZZ_ITERATIONS (default 2000), SHIORI_FUZZ_SEED (default 1). */
#include "check_output.h"
#include "test_util.h"

#define MAX_INPUT 4096u

static uint32_t rng_state = 1u;

static uint32_t rnd(void)
{
    /* xorshift32 */
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static const char *const corpus[] = {
    "# Title\n\nSome *emphasis*, **strong**, `code` and a very long word: "
    "supercalifragilisticexpialidocious.\n\nSecond paragraph\nwith a soft break  \nand a hard one.",
    "Setext\n======\n\ntext\n---\n\n###### six ######\n",
    "***bold italic*** _a_b_ __x__ *a **b** c* `` `x` `` \\*escaped\\* \\\n",
    "- item\n- item\n\n1. one\n2. two\n\n> quote\n> more\n\n```\ncode\n```\n---\n",
    "- a [link](http://x/y \"t\") <https://z> ![img](p.png)\n  - nested *em*\n    1. deep\n    2. deeper\n\n"
    "10. ten\n11. eleven\n\n> quote [q](mailto:a@b.c)\n> > nested\nlazy\n\n- loose\n\n  para\n- item\n",
    "```c info\n#  not a heading\n*x* [y](z)\n```\n\n    indented code\n\n~~~~\nx\n~~~\n~~~~\n\n***\n- - -\n___\n\n"
    "# [h](http://h) **b**\n\n[a](<b c>) [d](e(f)) [g](h \"i\") <a:b> <u@h> [x](javascript:y) \\[no](l)\n",
    "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xF0\x9F\x98\x80 e\xCC\x81 \xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9 "
    "\xF0\x9F\x87\xAF\xF0\x9F\x87\xB5 *\xE2\x80\x9Cq\xE2\x80\x9D*",
    "\x1b[31mred\x1b[0m \x1b]0;t\x07 \xC2\x9B" "2J \x9b" "31m \r\n\t tab \x7f del \xE2\x80\xAE rlo",
};

static const char interesting[] = "*_`\\#=-> \n\t[]()!<&1.~|:/@\"+";

static size_t mutate(char *buf, size_t len)
{
    unsigned rounds = 1u + (rnd() % 6u);
    unsigned r;

    for (r = 0; r < rounds; r++) {
        switch (rnd() % 7u) {
        case 0: /* flip a random byte */
            if (len > 0u) {
                buf[rnd() % len] = (char)(rnd() & 0xFFu);
            }
            break;
        case 1: /* insert an interesting ASCII byte */
            if (len + 1u < MAX_INPUT) {
                size_t at = len > 0u ? rnd() % (len + 1u) : 0u;

                memmove(buf + at + 1u, buf + at, len - at);
                buf[at] = interesting[rnd() % (sizeof interesting - 1u)];
                len++;
            }
            break;
        case 2: /* insert an ESC, a C1 lead byte or a continuation byte */
            if (len + 1u < MAX_INPUT) {
                static const unsigned char specials[] = {0x1B, 0x9B, 0xC2, 0x80, 0xE2, 0xFF, 0x07, 0x00};
                size_t at = len > 0u ? rnd() % (len + 1u) : 0u;

                memmove(buf + at + 1u, buf + at, len - at);
                buf[at] = (char)specials[rnd() % sizeof specials];
                len++;
            }
            break;
        case 3: /* delete a range */
            if (len > 1u) {
                size_t at = rnd() % len;
                size_t n = 1u + rnd() % (len - at);

                memmove(buf + at, buf + at + n, len - at - n);
                len -= n;
            }
            break;
        case 4: /* duplicate a chunk */
            if (len > 0u) {
                size_t at = rnd() % len;
                size_t n = 1u + rnd() % (len - at);

                if (n > 64u) {
                    n = 64u;
                }
                if (len + n < MAX_INPUT) {
                    memmove(buf + at + n, buf + at, len - at);
                    memcpy(buf + at, buf + at + n, n);
                    len += n;
                }
            }
            break;
        case 5: /* repeat one byte many times */
            if (len + 40u < MAX_INPUT) {
                size_t at = len > 0u ? rnd() % (len + 1u) : 0u;
                size_t n = 2u + rnd() % 36u;
                char c = interesting[rnd() % (sizeof interesting - 1u)];

                memmove(buf + at + n, buf + at, len - at);
                memset(buf + at, c, n);
                len += n;
            }
            break;
        default: /* truncate */
            if (len > 0u) {
                len = rnd() % (len + 1u);
            }
            break;
        }
    }
    return len;
}

static unsigned long env_number(const char *name, unsigned long fallback)
{
    const char *v = getenv(name);

    if (v == NULL || v[0] == '\0') {
        return fallback;
    }
    return strtoul(v, NULL, 10);
}

/* The document API must agree with shiori_render and with itself. */
static void check_doc(const char *md, size_t len, const ShioriOptions *o, const char *expect,
                      size_t expect_len, unsigned long iter)
{
    ShioriDoc *d = NULL;
    size_t k;
    size_t lines;
    size_t want_lines = 0;
    size_t tl = 0;
    int rc = shiori_doc_open(&d, md, len, o);

    if (rc == SHIORI_ERR_TOO_LONG) {
        return; /* more headings or links than the document cap */
    }
    if (rc != 0 || d == NULL) {
        T_FAIL("iteration %lu: shiori_doc_open failed with %d", iter, rc);
        return;
    }
    CHECK(strcmp(shiori_doc_text(d, &tl), expect) == 0);
    CHECK_INT(tl, expect_len);
    if (expect_len > 0u) {
        want_lines = 1u;
        for (k = 0; k < expect_len; k++) {
            if (expect[k] == '\n') {
                want_lines++;
            }
        }
    }
    lines = shiori_doc_line_count(d);
    CHECK_INT(lines, want_lines);
    for (k = 0; k < shiori_doc_heading_count(d); k++) {
        const ShioriHeading *h = shiori_doc_heading(d, k);

        CHECK(h != NULL && h->line < lines && h->level >= 1 && h->level <= 6);
        CHECK(h != NULL && strlen(h->text) == h->text_len);
        CHECK(h != NULL && strchr(h->text, 0x1B) == NULL);
    }
    for (k = 0; k < shiori_doc_link_count(d); k++) {
        const ShioriLink *l = shiori_doc_link(d, k);
        const char *s;

        CHECK(l != NULL && (l->line < lines || lines == 0u));
        CHECK(l != NULL && strlen(l->text) == l->text_len && strlen(l->url) == l->url_len);
        for (s = l != NULL ? l->url : ""; *s != '\0'; s++) {
            if ((unsigned char)*s < 0x20u || *s == 0x7F) {
                T_FAIL("iteration %lu: control byte in a link target", iter);
                break;
            }
        }
    }
    shiori_doc_close(d);
}

static void fuzz_render(const char *md, size_t len, unsigned long iter)
{
    ShioriOptions o = shiori_options_default();
    static char out[1u << 20];
    int need;
    int rc;
    const char *why;

    o.width = 2 + (int)(rnd() % 100u);
    o.color_level = (irodori_color_level)(rnd() % 4u);
    o.flags = rnd() % 4u;
    need = shiori_render(NULL, 0, md, len, &o);
    if (need < 0) {
        T_FAIL("iteration %lu: size query failed with %d", iter, need);
        return;
    }
    if ((size_t)need + 1u > sizeof out) {
        return; /* output larger than the scratch buffer: skip */
    }
    rc = shiori_render(out, sizeof out, md, len, &o);
    CHECK_INT(rc, need);
    why = out_check_osc(out, (size_t)rc, o.width, (o.flags & SHIORI_OSC8) != 0u);
    if (why != NULL) {
        T_FAIL("iteration %lu (width %d, level %d): %s", iter, o.width, (int)o.color_level, why);
    }
    check_doc(md, len, &o, out, (size_t)rc, iter);
    if (need > 0) {
        char small[8];
        size_t cap = 1u + (size_t)(rnd() % 7u);

        if (cap < (size_t)need + 1u) {
            memset(small, 'x', sizeof small);
            CHECK_INT(shiori_render(small, cap, md, len, &o), SHIORI_ERR_BUFFER);
            CHECK(small[0] == '\0');
        }
    }
}

int main(void)
{
    unsigned long iterations = env_number("SHIORI_FUZZ_ITERATIONS", 2000u);
    unsigned long seed = env_number("SHIORI_FUZZ_SEED", 1u);
    static char buf[MAX_INPUT];
    unsigned long i;

    rng_state = (uint32_t)(seed == 0u ? 1u : seed);
    t_case = "fuzz";
    for (i = 0; i < iterations; i++) {
        const char *base = corpus[rnd() % (sizeof corpus / sizeof corpus[0])];
        size_t len = strlen(base);

        memcpy(buf, base, len);
        len = mutate(buf, len);
        fuzz_render(buf, len, i);
    }
    t_cases = 1;
    printf("fuzz: %lu iterations, seed %lu\n", iterations, seed);
    return t_finish();
}
