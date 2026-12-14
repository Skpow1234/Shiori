/* Hostile-input corpus, table driven. Every entry is rendered at several
   widths and color levels and must produce either valid output (only SGR
   escapes, valid UTF-8, lines within the width, every line self-contained, the
   size query equal to the written length, deterministic) or a documented
   TOO_LONG error - never anything else. Run under the ASan/UBSan build to
   catch out-of-bounds access and undefined behavior. */
#include "check_output.h"
#include "test_util.h"

typedef struct {
    const char *name;
    const char *bytes;
    size_t len;
} Literal;

#define LIT(name, s) {name, s, sizeof(s) - 1u}

static const Literal literals[] = {
    LIT("csi clear screen", "before \x1b[2J\x1b[H after"),
    LIT("osc title bel", "\x1b]0;pwned\x07 text"),
    LIT("osc title st", "\x1b]0;pwned\x1b\\ text"),
    LIT("osc 52 clipboard", "\x1b]52;c;SGVsbG8=\x07"),
    LIT("osc 8 hyperlink", "\x1b]8;;http://evil.example/\x07link\x1b]8;;\x07"),
    LIT("dcs and apc", "\x1bP1$r0m\x1b\\ \x1b_Gi=31;OK\x1b\\ \x1bX sos \x1b\\"),
    LIT("c1 csi as code point", "x \xC2\x9B" "2J y \xC2\x9D" "0;t\xC2\x9C z"),
    LIT("c1 csi as raw byte", "x \x9b" "2J y \x9d" "0;t\x9c z"),
    LIT("esc in heading", "# head \x1b[31mred\x1b[0m"),
    LIT("esc in emphasis", "*em \x1b[31m* **st\x1b[1m**"),
    LIT("esc in code span", "`code \x1b[2J` and ``a\x1b]0;x\x07``"),
    LIT("esc after backslash", "\\\x1b[31m and \\\x1b"),
    LIT("esc in setext", "title \x1b[1m\n=====\x1b"),
    LIT("c0 controls", "a\x01\x02\x03\x04\x05\x06\x07\x08\x0b\x0c\x0e\x0f" "b\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1c\x1d\x1e\x1f" "c"),
    LIT("backspace overwrite", "good\b\b\b\bevil"),
    LIT("cr overwrite", "good\rEVIL\r\nnext"),
    LIT("form feed and vt", "a\x0c" "b\x0b" "c"),
    LIT("del", "a\x7f\x7f" "b"),
    LIT("nul bytes", "a\0b\0\0c"),
    LIT("bidi override", "user\xE2\x80\xAE" "gpj.exe \xE2\x81\xA6 iso \xE2\x81\xA9 x"),
    LIT("invalid utf8 mix", "\xC0\xAF \xE0\x80\xAF \xF0\x80\x80\xAF \xED\xA0\x80 \xF4\x90\x80\x80 \xFF\xFE"),
    LIT("truncated utf8 at end", "text \xE2\x82"),
    LIT("lone continuation bytes", "\x80\x81\x82\x83\xBF"),
    LIT("empty heading and rules", "#\n##\n###\n---\n***\n___\n===\n"),
    LIT("setext without text", "===\n---\n==\n--"),
    LIT("unbalanced delimiters", "*_*_*_ __**__ ** _ * `` ` ``` ` *"),
    LIT("many escapes", "\\\\\\\\\\\\\\*\\_\\`\\\\\n\\\n\\"),
    LIT("crlf soup", "\r\n\r\r\n\n\r a\r\n\r\n"),
    LIT("only spaces and tabs", " \t \t  \n\t\t\t\n"),
    LIT("backtick runs 1 2 3", "` `` ``` `` ` ``` ````"),
    LIT("zero width and variation", "a\xE2\x80\x8B" "b\xE2\x80\x8D" "c\xEF\xB8\x8F" "d\xEF\xBB\xBF" "e"),
    LIT("osc8 escape in link target", "[x](http://a.b/\x1b]8;;http://evil/\x1b\\ y)"),
    LIT("osc8 escape in angle target", "[x](<http://a.b/\x1b]8;;evil\x07 z>) [y](<http://q\x1b\\>)"),
    LIT("esc in link text", "[te\x1b[31mxt\x1b]0;t\x07](http://a.b) [\x9b" "2J](https://x.y)"),
    LIT("control bytes in target", "[a](http://x/\x01\x7f\xC2\x9B\xE2\x80\xAE\xFF/\xE2\x82) [b](mailto:a\x00" "b@c.d)"),
    LIT("esc in autolink", "<http://a\x1b[2Jb> <https://q/\x1b]8;;x\x07z> <a\x1b@b.c>"),
    LIT("esc in image alt", "![al\x1b[31mt\x1b]52;c;QQ==\x07](http://i/\x1b.png) ![](x)"),
    LIT("esc in fence info", "```c\x1b[31m \x1b]0;t\x07\nbody \x1b[2J\n```\x1b[0m"),
    LIT("esc in quote and list", "> q\x1b[31m\n- it\x1b]0;x\x07em\n  1. n\x1b[2J"),
    LIT("scheme tricks", "[a](JaVaScRiPt:alert(1)) [b](data:text/html,x) [c](file:///etc/passwd) [d](HTTP://X.Y) [e](Mailto:a@b.c) [f](ht\ttp://x) [g](http ://x)"),
    LIT("link edge cases", "[](http://x) [ ](http://x) [a]() [a](<>) [a](<) [a](<a) [a](a b) [a](a \"t\") [a](a 't') [a](a (t))"),
    LIT("link nesting", "[a [b](u) c](v) [[a](b)](c) [![a](b)](c) ![[a](b)](c) [a](b)(c) [a]((b)) [a](b(c)d)"),
    LIT("autolink edge cases", "<> <a> <a:> <ab:c> <http://> <http://a b> <a@b> <a@> <@b> <a\\@b.c> <<http://x>>"),
    LIT("empty and marker-only blocks", ">\n>>\n- \n-\n1.\n1) \n* \n+\n```\n~~~\n    \n"),
    LIT("lists mixed with everything", "- a\n  > b\n  - c\n    ```\n    d\n    ```\n1. e\n   # f\n   ---\n"),
    LIT("fences unterminated and odd", "```\nabc\n~~~\n``` x\n````\n``\n~~~ a`b\n"),
    LIT("indent ladder", "    a\n  b\n      c\n\t\td\n   - e\n\t- f\n"),
    LIT("loose tight edge", "- a\n\n  b\n- c\n\n\n- d\n  - e\n\n  - f\n"),
    LIT("lazy continuation", "> a\nb\n> - c\nd\n>> e\nf\n- g\nh\n  > i\nj\n"),
    LIT("wide and emoji", "\xE6\x97\xA5\xE6\x9C\xAC\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9 \xF0\x9F\x87\xAF\xF0\x9F\x87\xB5"),
};

typedef struct {
    const char *name;
    const char *pattern;
    size_t pattern_len;
    size_t repeat;
} Repeated;

#define REP(name, s, n) {name, s, sizeof(s) - 1u, n}

static const Repeated repeated[] = {
    REP("many stars", "*", 200000u),
    REP("many underscores", "_", 200000u),
    REP("star a space", "*a ", 70000u),
    REP("star pairs", "*a* ", 50000u),
    REP("mixed delimiters", "*_`", 60000u),
    REP("backticks", "`", 200000u),
    REP("backtick pairs", "`a` ", 50000u),
    REP("brackets", "[", 200000u),
    REP("image openers", "![", 100000u),
    REP("link tails", "](", 100000u),
    REP("block quotes", "> ", 100000u),
    REP("bullets", "- ", 100000u),
    REP("numbered items", "1. ", 70000u),
    REP("atx hashes", "# ", 100000u),
    REP("hash run", "#", 100000u),
    REP("backslashes", "\\", 200000u),
    REP("backslash newline", "a\\\n", 60000u),
    REP("hard breaks", "a  \n", 50000u),
    REP("blank lines", "\n", 99000u),
    REP("blank lines over cap", "\n", 100001u),
    REP("spaces", " ", 300000u),
    REP("tabs", "\t", 200000u),
    REP("one long word", "a", 300000u),
    REP("short words", "a ", 150000u),
    REP("cjk word", "\xE6\x97\xA5", 90000u),
    REP("emoji word", "\xF0\x9F\x98\x80", 70000u),
    REP("zwj family chain", "\xF0\x9F\x91\xA8\xE2\x80\x8D", 40000u),
    REP("regional indicators", "\xF0\x9F\x87\xAF", 70000u),
    REP("combining marks", "e\xCC\x81", 100000u),
    REP("only combining marks", "\xCC\x81", 150000u),
    REP("truncated sequences", "\xE2\x82", 150000u),
    REP("escape bytes", "\x1b", 300000u),
    REP("csi soup", "\x1b[1;", 60000u),
    REP("nul bytes repeated", "\0", 200000u),
    REP("setext underlines", "a\n=\n", 50000u),
    REP("dash underlines", "a\n---\n", 40000u),
    REP("fences", "```\n", 70000u),
    REP("thematic breaks", "- - -\n", 40000u),
    REP("all bytes", "\x01\x02\x7f\x80\x9b\xc2\xff\n", 30000u),
    REP("link openers with tails", "[a](", 70000u),
    REP("angle link openers", "[a](<", 60000u),
    REP("image in link openers", "![[a](", 50000u),
    REP("autolink openers", "<a", 150000u),
    REP("scheme autolink openers", "<http://a", 70000u),
    REP("valid links", "[a](http://x/y) ", 40000u),
    REP("autolinks", "<https://a.b/c> <a@b.c> ", 30000u),
    REP("open parens", "(", 250000u),
    REP("link then parens", "[a](((((((((((((((((((((((((((((((((((((((((((", 6000u),
    REP("deep quotes", ">", 250000u),
    REP("quote line pairs", "> a\n>> b\n> c\n", 30000u),
    REP("quote list alternation", "> - ", 70000u),
    REP("list quote alternation", "- > ", 70000u),
    REP("ordered nesting", "1. 1) ", 60000u),
    REP("indented code lines", "    a\n", 90000u),
    REP("code line with blank", "    a\n\n", 40000u),
    REP("tilde fences", "~~~\nx\n", 40000u),
    REP("fence and quote", "> ```\n> a\n", 40000u),
    REP("rules", "***\n", 90000u),
    REP("list items", "- a\n", 90000u),
    REP("loose items", "- a\n\n", 40000u),
    REP("item with continuation", "- a\n  b\n  > c\n", 30000u),
    REP("setext in list", "- a\n  ===\n", 40000u),
    REP("empty items", "-\n", 90000u),
    REP("empty quotes", ">\n", 90000u),
    REP("bracket close runs", "]]]]", 70000u),
    REP("backslash brackets", "\\[a\\](b) ", 40000u),
    REP("entities and amps", "&amp; &#35; &", 40000u),
};

static const unsigned widths_small[] = {2u, 3u, 5u, 17u, 80u, 4096u};
static const irodori_color_level levels[] = {IRODORI_COLOR_NONE, IRODORI_COLOR_16,
                                             IRODORI_COLOR_256, IRODORI_COLOR_TRUE};

/* Render, check, and render again into an exact-size buffer. */
static void check_one_flags(const char *name, const char *md, size_t len, int width,
                           irodori_color_level level, uint32_t flags)
{
    ShioriOptions o = shiori_options_default();
    int need;
    char *out;
    char *again;
    int rc;
    int rc2;
    const char *why;

    o.width = width;
    o.color_level = level;
    o.flags = flags;
    need = shiori_render(NULL, 0, md, len, &o);
    if (need == SHIORI_ERR_TOO_LONG) {
        char probe[4] = {'x', 'x', 'x', 'x'};

        rc = shiori_render(probe, sizeof probe, md, len, &o);
        CHECK_INT(rc, SHIORI_ERR_TOO_LONG);
        CHECK(probe[0] == '\0');
        return;
    }
    if (need < 0) {
        T_FAIL("%s (width %d, level %d): unexpected error %d", name, width, (int)level, need);
        return;
    }
    out = (char *)malloc((size_t)need + 1u);
    again = (char *)malloc((size_t)need + 1u);
    CHECK(out != NULL && again != NULL);
    if (out == NULL || again == NULL) {
        free(out);
        free(again);
        return;
    }
    rc = shiori_render(out, (size_t)need + 1u, md, len, &o);
    CHECK_INT(rc, need);
    rc2 = shiori_render(again, (size_t)need + 1u, md, len, &o);
    CHECK_INT(rc2, need);
    CHECK(memcmp(out, again, (size_t)need + 1u) == 0);
    why = out_check_osc(out, (size_t)need, width, (flags & SHIORI_OSC8) != 0u);
    if (why != NULL) {
        T_FAIL("%s (width %d, level %d): %s", name, width, (int)level, why);
    }
    if (level == IRODORI_COLOR_NONE && (flags & SHIORI_OSC8) == 0u &&
        memchr(out, 0x1B, (size_t)need) != NULL) {
        T_FAIL("%s: ESC in uncolored output", name);
    }
    free(out);
    free(again);
}

static void check_one(const char *name, const char *md, size_t len, int width,
                      irodori_color_level level)
{
    check_one_flags(name, md, len, width, level, 0u);
}

static const uint32_t flag_sets[] = {0u, SHIORI_OSC8 | SHIORI_LINK_LIST};

static void run_small(const char *name, const char *md, size_t len)
{
    size_t w;
    size_t l;
    size_t f;

    for (f = 0; f < sizeof flag_sets / sizeof flag_sets[0]; f++) {
        for (w = 0; w < sizeof widths_small / sizeof widths_small[0]; w++) {
            for (l = 0; l < sizeof levels / sizeof levels[0]; l++) {
                check_one_flags(name, md, len, (int)widths_small[w], levels[l], flag_sets[f]);
            }
        }
    }
}

static void run_big(const char *name, const char *md, size_t len)
{
    check_one(name, md, len, 3, IRODORI_COLOR_TRUE);
    check_one(name, md, len, 80, IRODORI_COLOR_NONE);
    check_one_flags(name, md, len, 17, IRODORI_COLOR_256, SHIORI_OSC8 | SHIORI_LINK_LIST);
}

static char *build(const Repeated *r, size_t *len)
{
    size_t total = r->pattern_len * r->repeat;
    char *buf = (char *)malloc(total + 1u);
    size_t i;

    if (buf == NULL) {
        return NULL;
    }
    for (i = 0; i < r->repeat; i++) {
        memcpy(buf + i * r->pattern_len, r->pattern, r->pattern_len);
    }
    buf[total] = '\0';
    *len = total;
    return buf;
}

static void literal_escape_and_control_corpus(void)
{
    size_t i;

    for (i = 0; i < sizeof literals / sizeof literals[0]; i++) {
        run_small(literals[i].name, literals[i].bytes, literals[i].len);
    }
}

static void literal_corpus_has_no_live_escapes_from_the_input(void)
{
    size_t i;

    for (i = 0; i < sizeof literals / sizeof literals[0]; i++) {
        const char *out = t_render_level(literals[i].bytes, 40, IRODORI_COLOR_NONE);

        if (out[0] == '<' && out[1] == 'E' && out[2] == 'R') {
            T_FAIL("%s: render failed: %s", literals[i].name, out);
        }
        CHECK(strchr(out, '\x1b') == NULL);
        CHECK(strchr(out, '\x07') == NULL);
        CHECK(strchr(out, '\r') == NULL);
        CHECK(strchr(out, '\b') == NULL);
    }
}

static void repeated_patterns_first_half(void)
{
    size_t i;
    size_t half = sizeof repeated / sizeof repeated[0] / 2u;

    for (i = 0; i < half; i++) {
        size_t len = 0;
        char *md = build(&repeated[i], &len);

        CHECK(md != NULL);
        if (md != NULL) {
            run_big(repeated[i].name, md, len);
            free(md);
        }
    }
}

static void repeated_patterns_second_half(void)
{
    size_t i;
    size_t half = sizeof repeated / sizeof repeated[0] / 2u;

    for (i = half; i < sizeof repeated / sizeof repeated[0]; i++) {
        size_t len = 0;
        char *md = build(&repeated[i], &len);

        CHECK(md != NULL);
        if (md != NULL) {
            run_big(repeated[i].name, md, len);
            free(md);
        }
    }
}

static void nested_emphasis_far_beyond_the_depth_cap(void)
{
    size_t depth = 20000;
    size_t n = 0;
    size_t k;
    char *md = (char *)malloc(depth * 10u + 16u);

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    for (k = 0; k < depth; k++) {
        memcpy(md + n, "*a **", 5);
        n += 5;
    }
    memcpy(md + n, "z", 1);
    n += 1;
    for (k = 0; k < depth; k++) {
        memcpy(md + n, "** a*", 5);
        n += 5;
    }
    run_big("deep nested emphasis", md, n);
    free(md);
}

static void growing_backtick_runs_do_not_go_quadratic(void)
{
    /* runs of 1, 2, 3, ... backticks separated by letters: no run has a partner */
    size_t cap = 600000;
    char *md = (char *)malloc(cap);
    size_t n = 0;
    size_t run = 1;

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    while (n + run + 2u < cap) {
        memset(md + n, '`', run);
        n += run;
        md[n++] = 'x';
        md[n++] = ' ';
        run++;
    }
    run_big("growing backtick runs", md, n);
    free(md);
}

static void huge_link_destinations_are_literal_and_bounded(void)
{
    size_t cap = 400000;
    char *md = (char *)malloc(cap);
    size_t n = 0;
    size_t k;

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    memcpy(md, "[a](http://", 11);
    n = 11;
    memset(md + n, 'x', 300000u);
    n += 300000u;
    md[n++] = ')';
    run_big("huge destination", md, n);
    /* many half-open links each followed by a long run: each failed attempt is bounded */
    n = 0;
    for (k = 0; k < 120u && n + 3001u < cap; k++) {
        memcpy(md + n, "[a](<", 5);
        n += 5;
        memset(md + n, 'y', 2900u);
        n += 2900u;
        md[n++] = '\n';
    }
    run_big("many unterminated destinations", md, n);
    /* one huge title */
    n = 0;
    memcpy(md, "[a](b \"", 7);
    n = 7;
    memset(md + n, 't', 200000u);
    n += 200000u;
    memcpy(md + n, "\")", 2);
    n += 2;
    run_big("huge title", md, n);
    free(md);
}

static void nesting_beyond_the_block_depth_cap(void)
{
    size_t depth;

    for (depth = 15; depth <= 40; depth += 5) {
        char *md = (char *)malloc(depth * 6u + 16u);
        size_t n = 0;
        size_t k;

        CHECK(md != NULL);
        if (md == NULL) {
            return;
        }
        for (k = 0; k < depth; k++) {
            memcpy(md + n, k % 2u ? "- " : "> ", 2);
            n += 2;
        }
        memcpy(md + n, "deep\n", 5);
        n += 5;
        run_small("block depth", md, n);
        n = 0;
        for (k = 0; k < depth; k++) {
            memset(md + n, ' ', 2);
            n += 2;
            memcpy(md + n, "- ", 2);
            n += 2;
        }
        memcpy(md + n, "x\n", 2);
        n += 2;
        run_small("indent ladder depth", md, n);
        free(md);
    }
}

static void too_many_block_records_is_a_defined_error(void)
{
    /* each cycle opens and closes SHIORI_MAX_BLOCK_DEPTH quotes: three lines,
       about 36 block records; 33000 cycles pass the record cap (and stay under
       the line cap) */
    size_t cycles = 33000;
    size_t cycle_len = (size_t)SHIORI_MAX_BLOCK_DEPTH + 6u;
    char *md = (char *)malloc(cycles * cycle_len + 1u);
    ShioriOptions o = shiori_options_default();
    size_t n = 0;
    size_t k;
    int i;

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    for (k = 0; k < cycles; k++) {
        for (i = 0; i < SHIORI_MAX_BLOCK_DEPTH; i++) {
            md[n++] = '>';
        }
        memcpy(md + n, "x\n\nz\n", 5);
        n += 5;
    }
    CHECK(n <= SHIORI_MAX_INPUT_LEN);
    o.width = 40;
    CHECK_INT(shiori_render(NULL, 0, md, n, &o), SHIORI_ERR_TOO_LONG);
    {
        char probe[8] = {'x', 'x', 'x', 'x', 'x', 'x', 'x', 'x'};

        CHECK_INT(shiori_render(probe, sizeof probe, md, n, &o), SHIORI_ERR_TOO_LONG);
        CHECK(probe[0] == '\0');
    }
    {
        ShioriDoc *d = (ShioriDoc *)1;

        CHECK_INT(shiori_doc_open(&d, md, n, &o), SHIORI_ERR_TOO_LONG);
        CHECK(d == NULL);
    }
    /* a tenth of it is fine */
    CHECK(shiori_render(NULL, 0, md, n / 10u, &o) >= 0);
    free(md);
}

static void ladder_of_indented_lists_is_linear(void)
{
    size_t lines = 4000;
    size_t cap = lines * 96u;
    char *md = (char *)malloc(cap);
    size_t n = 0;
    size_t k;

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    for (k = 0; k < lines; k++) {
        size_t sp = (k % 40u) * 2u;

        memset(md + n, ' ', sp);
        n += sp;
        memcpy(md + n, "- item\n", 7);
        n += 7;
    }
    run_big("indented list ladder", md, n);
    free(md);
}

static void all_byte_values_in_every_position(void)
{
    unsigned b;

    for (b = 0; b < 256u; b++) {
        char md[16];
        size_t n = 0;

        md[n++] = '*';
        md[n++] = 'a';
        md[n++] = (char)b;
        md[n++] = 'b';
        md[n++] = '*';
        md[n++] = ' ';
        md[n++] = '`';
        md[n++] = (char)b;
        md[n++] = '`';
        check_one("byte sweep", md, n, 7, IRODORI_COLOR_TRUE);
        check_one("byte sweep", md, n, 80, IRODORI_COLOR_NONE);
    }
}

static void limits_report_errors_not_crashes(void)
{
    char *md = (char *)malloc(SHIORI_MAX_INPUT_LEN + 1u);

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    memset(md, '*', SHIORI_MAX_INPUT_LEN + 1u);
    check_one("max input of stars", md, SHIORI_MAX_INPUT_LEN, 80, IRODORI_COLOR_NONE);
    check_one("over max input", md, SHIORI_MAX_INPUT_LEN + 1u, 80, IRODORI_COLOR_NONE);
    memset(md, '\xFF', SHIORI_MAX_INPUT_LEN);
    check_one("max input of bad bytes", md, SHIORI_MAX_INPUT_LEN, 5, IRODORI_COLOR_NONE);
    free(md);
}

int main(void)
{
    RUN(literal_escape_and_control_corpus);
    RUN(literal_corpus_has_no_live_escapes_from_the_input);
    RUN(repeated_patterns_first_half);
    RUN(repeated_patterns_second_half);
    RUN(nested_emphasis_far_beyond_the_depth_cap);
    RUN(growing_backtick_runs_do_not_go_quadratic);
    RUN(huge_link_destinations_are_literal_and_bounded);
    RUN(nesting_beyond_the_block_depth_cap);
    RUN(too_many_block_records_is_a_defined_error);
    RUN(ladder_of_indented_lists_is_linear);
    RUN(all_byte_values_in_every_position);
    RUN(limits_report_errors_not_crashes);
    return t_finish();
}
