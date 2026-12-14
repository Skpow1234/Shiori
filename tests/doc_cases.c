/* The document-structure API: rendered lines, heading outline, link table,
   ownership and limits. Line offsets are verified against the rendered text. */
#include "check_output.h"
#include "test_util.h"

static ShioriOptions plain_opts(int width)
{
    ShioriOptions o = shiori_options_default();

    o.width = width;
    o.color_level = IRODORI_COLOR_NONE;
    return o;
}

/* The line i of the document as a NUL-terminated copy in a static buffer. */
static const char *line_of(const ShioriDoc *d, size_t i)
{
    static char buf[T_BUF_SIZE];
    size_t n = 0;
    const char *p = shiori_doc_line(d, i, &n);

    if (p == NULL || n >= sizeof buf) {
        return "<none>";
    }
    memcpy(buf, p, n);
    buf[n] = '\0';
    return buf;
}

static void open_and_close_a_document(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(40);
    const char *md = "# Title\n\nSome *text*.\n";
    size_t len = 0;
    const char *text;
    char expect[256];
    int rc;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK(d != NULL);
    rc = shiori_render(expect, sizeof expect, md, strlen(md), &o);
    CHECK(rc > 0);
    text = shiori_doc_text(d, &len);
    CHECK(text != NULL);
    CHECK_INT(len, rc);
    CHECK_STR(text, expect);
    CHECK_STR(text, "Title\n\nSome text.");
    CHECK_INT(shiori_doc_line_count(d), 3);
    shiori_doc_close(d);
    shiori_doc_close(NULL); /* a no-op */
}

static void lines_are_pointers_into_the_text_with_lengths(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(10);
    const char *md = "aaa bbb ccc ddd\n\n- x\n- y\n\n> q";
    size_t i;
    size_t total = 0;
    size_t len = 0;
    const char *text;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    text = shiori_doc_text(d, &len);
    CHECK_STR(text, "aaa bbb\nccc ddd\n\n\xE2\x80\xA2 x\n\xE2\x80\xA2 y\n\n\xE2\x94\x82 q");
    CHECK_INT(shiori_doc_line_count(d), 7);
    for (i = 0; i < shiori_doc_line_count(d); i++) {
        size_t n = 0;
        const char *p = shiori_doc_line(d, i, &n);

        CHECK(p != NULL);
        CHECK(p >= text && p + n <= text + len);
        CHECK(p[n] == '\n' || p[n] == '\0');
        CHECK(memchr(p, '\n', n) == NULL);
        total += n + 1u;
    }
    CHECK_INT(total, len + 1u); /* lines + separators account for every byte */
    CHECK_STR(line_of(d, 0), "aaa bbb");
    CHECK_STR(line_of(d, 2), "");
    CHECK_STR(line_of(d, 6), "\xE2\x94\x82 q");
    shiori_doc_close(d);
}

static void empty_documents_have_no_lines(void)
{
    ShioriDoc *d = NULL;
    size_t len = 99;
    const char *text;

    CHECK_INT(shiori_doc_open(&d, "", 0, NULL), 0);
    CHECK(d != NULL);
    text = shiori_doc_text(d, &len);
    CHECK(text != NULL);
    CHECK_INT(len, 0);
    CHECK_STR(text, "");
    CHECK_INT(shiori_doc_line_count(d), 0);
    CHECK(shiori_doc_line(d, 0, &len) == NULL);
    CHECK_INT(len, 0);
    CHECK_INT(shiori_doc_heading_count(d), 0);
    CHECK_INT(shiori_doc_link_count(d), 0);
    shiori_doc_close(d);

    CHECK_INT(shiori_doc_open(&d, NULL, 0, NULL), 0);
    CHECK_INT(shiori_doc_line_count(d), 0);
    shiori_doc_close(d);
    CHECK_INT(shiori_doc_open(&d, "\n\n  \n", 5, NULL), 0);
    CHECK_INT(shiori_doc_line_count(d), 0);
    shiori_doc_close(d);
}

static void headings_list_level_line_and_text(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(40);
    const char *md =
        "# One\n\ntext\n\n## Two *em* `c`\n\n### Three\n\nSetext\n======\n\nSub\n---\n\n###### Six\n";
    static const struct {
        int level;
        const char *text;
    } want[] = {{1, "One"}, {2, "Two em c"}, {3, "Three"}, {1, "Setext"}, {2, "Sub"}, {6, "Six"}};
    size_t i;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_heading_count(d), 6);
    for (i = 0; i < 6u; i++) {
        const ShioriHeading *h = shiori_doc_heading(d, i);

        CHECK(h != NULL);
        if (h == NULL) {
            continue;
        }
        CHECK_INT(h->level, want[i].level);
        CHECK_STR(h->text, want[i].text);
        CHECK_INT(h->text_len, strlen(want[i].text));
        /* the rendered line at the reported index is the heading's line */
        CHECK_STR(line_of(d, h->line), want[i].text);
    }
    shiori_doc_close(d);
}

static void heading_line_indexes_follow_the_rendered_text(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(12);
    const char *md =
        "intro text that wraps over lines\n\n# A heading that wraps\n\nbody\n\n## Next\n";
    const ShioriHeading *h;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_heading_count(d), 2);
    h = shiori_doc_heading(d, 0);
    CHECK(h != NULL);
    if (h != NULL) {
        CHECK_STR(line_of(d, h->line), "A heading");
        CHECK_STR(line_of(d, h->line + 1u), "that wraps");
        CHECK_STR(h->text, "A heading that wraps");
    }
    h = shiori_doc_heading(d, 1);
    CHECK(h != NULL);
    if (h != NULL) {
        CHECK_STR(line_of(d, h->line), "Next");
        CHECK_STR(line_of(d, h->line - 1u), "");
        CHECK_STR(line_of(d, h->line - 2u), "body");
    }
    shiori_doc_close(d);
}

static void headings_inside_containers_have_their_own_lines(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(30);
    const char *md = "para\n\n> # Quoted\n\n- # Listed\n  text\n\n1. ## Numbered\n";
    size_t i;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_heading_count(d), 3);
    for (i = 0; i < 3u; i++) {
        const ShioriHeading *h = shiori_doc_heading(d, i);
        const char *line;
        size_t ll;

        CHECK(h != NULL);
        if (h == NULL) {
            continue;
        }
        line = line_of(d, h->line);
        ll = strlen(line);
        CHECK(ll >= h->text_len);
        CHECK(ll >= h->text_len && strcmp(line + ll - h->text_len, h->text) == 0);
    }
    CHECK_STR(shiori_doc_heading(d, 0)->text, "Quoted");
    CHECK_STR(shiori_doc_heading(d, 1)->text, "Listed");
    CHECK_STR(shiori_doc_heading(d, 2)->text, "Numbered");
    shiori_doc_close(d);
}

static void heading_source_lines_are_reported(void)
{
    ShioriDoc *d = NULL;
    const char *md = "# a\r\n\r\ntext\r\ntext\r\n\r\nb\r\n===\r\n\r\n```\r\n# not\r\n```\r\n## c";
    ShioriOptions o = plain_opts(40);
    const ShioriHeading *h;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_heading_count(d), 3);
    h = shiori_doc_heading(d, 0);
    CHECK(h != NULL && h->src_line == 0u);
    h = shiori_doc_heading(d, 1);
    CHECK(h != NULL && h->src_line == 5u); /* a setext heading: its first text line */
    h = shiori_doc_heading(d, 2);
    CHECK(h != NULL && h->src_line == 11u);
    shiori_doc_close(d);
}

static void heading_text_is_plain_and_whitespace_collapsed(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = shiori_options_default(); /* truecolor: the lines carry SGR */
    const char *md = "#   a   **b**\t`c`  [d](http://x) ![e](f)  #\n\ntwo\nlines\n---\n";
    const ShioriHeading *h;

    o.width = 60;
    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_heading_count(d), 2);
    h = shiori_doc_heading(d, 0);
    CHECK(h != NULL);
    if (h != NULL) {
        CHECK_STR(h->text, "a b c d e");
        CHECK(strchr(h->text, 0x1b) == NULL);
    }
    h = shiori_doc_heading(d, 1);
    CHECK(h != NULL);
    if (h != NULL) {
        CHECK_STR(h->text, "two lines");
    }
    CHECK(strchr(shiori_doc_text(d, NULL), 0x1b) != NULL);
    shiori_doc_close(d);
}

static void the_link_table_lists_links_in_order(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(60);
    const char *md =
        "A [first](http://a.example/x) and <https://b.example> then <u@h.example> and "
        "![img](pic.png) [ftp](ftp://f.example/) [rel](docs/a.md \"t\") [mail](mailto:m@h.c)";
    static const struct {
        const char *text;
        const char *url;
        int allowed;
    } want[] = {
        {"first", "http://a.example/x", 1},
        {"https://b.example", "https://b.example", 1},
        {"u@h.example", "mailto:u@h.example", 1},
        {"ftp", "ftp://f.example/", 0},
        {"rel", "docs/a.md", 0},
        {"mail", "mailto:m@h.c", 1},
    };
    size_t i;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_link_count(d), 6); /* the image is not in the table */
    for (i = 0; i < 6u; i++) {
        const ShioriLink *l = shiori_doc_link(d, i);

        CHECK(l != NULL);
        if (l == NULL) {
            continue;
        }
        CHECK_STR(l->text, want[i].text);
        CHECK_INT(l->text_len, strlen(want[i].text));
        CHECK_STR(l->url, want[i].url);
        CHECK_INT(l->url_len, strlen(want[i].url));
        CHECK_INT(l->allowed, want[i].allowed);
        CHECK(l->line < shiori_doc_line_count(d));
    }
    shiori_doc_close(d);
}

static void link_lines_are_where_the_text_starts(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(14);
    const char *md =
        "one two three [alpha](http://a) four five six [beta gamma](http://b) end\n\n"
        "> [quoted](http://q)\n\n- item [listed](http://l)\n\n# H [head](http://h)\n";
    size_t i;
    size_t count;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    count = shiori_doc_link_count(d);
    CHECK_INT(count, 5);
    for (i = 0; i < count; i++) {
        const ShioriLink *l = shiori_doc_link(d, i);
        const char *line;
        char first[64];
        size_t k = 0;

        CHECK(l != NULL);
        if (l == NULL) {
            continue;
        }
        line = line_of(d, l->line);
        /* the first word of the link text is on the reported line */
        while (l->text[k] != '\0' && l->text[k] != ' ' && k < sizeof first - 1u) {
            first[k] = l->text[k];
            k++;
        }
        first[k] = '\0';
        CHECK(strstr(line, first) != NULL);
        if (l->line > 0u) {
            /* ... and it was not already on the line before */
            CHECK(strstr(line_of(d, l->line - 1u), l->text) == NULL);
        }
    }
    CHECK_STR(line_of(d, shiori_doc_link(d, 0)->line), "alpha four");
    CHECK_STR(line_of(d, shiori_doc_link(d, 1)->line), "five six beta");
    CHECK_STR(shiori_doc_link(d, 1)->text, "beta gamma");
    shiori_doc_close(d);
}

static void link_text_is_plain_and_urls_are_unescaped(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = shiori_options_default();
    const char *md = "[*a*  **b**\n`c`](<http://x/y z> \"title\") [d](http://x/\\(q\\))"
                     " [e]() [\xE6\x97\xA5](http://x/\xC3\xA9)";
    const ShioriLink *l;

    o.width = 60;
    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK_INT(shiori_doc_link_count(d), 4);
    l = shiori_doc_link(d, 0);
    CHECK(l != NULL);
    if (l != NULL) {
        CHECK_STR(l->text, "a b c");
        CHECK_STR(l->url, "http://x/y z"); /* the table keeps the real target, not the OSC 8 form */
        CHECK_INT(l->allowed, 1);
    }
    l = shiori_doc_link(d, 1);
    CHECK(l != NULL);
    if (l != NULL) {
        CHECK_STR(l->url, "http://x/(q)");
    }
    l = shiori_doc_link(d, 2);
    CHECK(l != NULL);
    if (l != NULL) {
        CHECK_STR(l->url, "");
        CHECK_INT(l->allowed, 0);
    }
    l = shiori_doc_link(d, 3);
    CHECK(l != NULL);
    if (l != NULL) {
        CHECK_STR(l->text, "\xE6\x97\xA5");
        CHECK_STR(l->url, "http://x/\xC3\xA9");
    }
    shiori_doc_close(d);
}

static void the_link_table_never_holds_raw_control_bytes(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(40);
    const char *md = "[x\x1b[31m\x07y](http://a/\x1b]8;;b\x07\x01 c) <http://q/\x1b\x9b>"
                     " [t](<http://z/\x7f\xC2\x9B>)";
    size_t i;

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    CHECK(shiori_doc_link_count(d) >= 1u);
    for (i = 0; i < shiori_doc_link_count(d); i++) {
        const ShioriLink *l = shiori_doc_link(d, i);
        const char *s;

        CHECK(l != NULL);
        if (l == NULL) {
            continue;
        }
        for (s = l->text; *s != '\0'; s++) {
            CHECK((unsigned char)*s >= 0x20u && (unsigned char)*s != 0x7Fu);
        }
        for (s = l->url; *s != '\0'; s++) {
            CHECK((unsigned char)*s >= 0x20u && (unsigned char)*s != 0x7Fu);
        }
    }
    CHECK(out_check(shiori_doc_text(d, NULL), strlen(shiori_doc_text(d, NULL)), 40) == NULL);
    shiori_doc_close(d);
}

static void the_document_matches_shiori_render_for_every_option_set(void)
{
    static const char *const docs[] = {
        "# T\n\npara *a* [l](http://x) <http://y>\n\n- a\n  - b\n\n> q\n\n```\ncode\n```\n\n---\n",
        "text with a very long word aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n",
        "1. one\n2. two\n\n   para\n\n    code\n",
    };
    size_t i;
    int level;

    for (i = 0; i < sizeof docs / sizeof docs[0]; i++) {
        for (level = 0; level < 4; level++) {
            uint32_t flags;

            for (flags = 0; flags < 4u; flags++) {
                ShioriOptions o = shiori_options_default();
                ShioriDoc *d = NULL;
                char big[8192];
                int rc;
                size_t len = 0;

                o.width = 17;
                o.color_level = (irodori_color_level)level;
                o.flags = flags;
                rc = shiori_render(big, sizeof big, docs[i], strlen(docs[i]), &o);
                CHECK(rc >= 0);
                CHECK_INT(shiori_doc_open(&d, docs[i], strlen(docs[i]), &o), 0);
                if (d != NULL) {
                    CHECK_STR(shiori_doc_text(d, &len), big);
                    CHECK_INT(len, rc);
                    shiori_doc_close(d);
                }
            }
        }
    }
}

static void the_document_owns_everything_it_returns(void)
{
    ShioriDoc *d = NULL;
    ShioriOptions o = plain_opts(40);
    ShioriTheme theme = shiori_theme_plain();
    char md[128];
    const ShioriHeading *h;
    const ShioriLink *l;
    const char *text;

    strcpy(md, "# Head\n\n[link](http://x/y) text");
    o.theme = &theme;
    CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
    text = shiori_doc_text(d, NULL);
    h = shiori_doc_heading(d, 0);
    l = shiori_doc_link(d, 0);
    /* the input, the options and the theme can go away or change */
    memset(md, 'Z', sizeof md - 1u);
    md[sizeof md - 1u] = '\0';
    memset(&theme, 0xFF, sizeof theme);
    memset(&o, 0, sizeof o);
    CHECK_STR(text, "Head\n\nlink text");
    CHECK(h != NULL && l != NULL);
    if (h != NULL && l != NULL) {
        CHECK_STR(h->text, "Head");
        CHECK_STR(l->text, "link");
        CHECK_STR(l->url, "http://x/y");
        /* the same pointers come back every time */
        CHECK(shiori_doc_heading(d, 0) == h);
        CHECK(shiori_doc_link(d, 0) == l);
        CHECK(shiori_doc_text(d, NULL) == text);
    }
    shiori_doc_close(d);
}

static void documents_are_independent(void)
{
    ShioriDoc *a = NULL;
    ShioriDoc *b = NULL;
    ShioriOptions o1 = plain_opts(10);
    ShioriOptions o2 = plain_opts(60);
    const char *md = "# Same heading text here\n\n[x](http://q) words words words words";

    CHECK_INT(shiori_doc_open(&a, md, strlen(md), &o1), 0);
    CHECK_INT(shiori_doc_open(&b, md, strlen(md), &o2), 0);
    CHECK(shiori_doc_line_count(a) > shiori_doc_line_count(b));
    shiori_doc_close(a);
    /* closing one leaves the other intact */
    CHECK_STR(shiori_doc_heading(b, 0)->text, "Same heading text here");
    CHECK_STR(line_of(b, 0), "Same heading text here");
    CHECK_STR(shiori_doc_link(b, 0)->url, "http://q");
    shiori_doc_close(b);
}

static void null_and_out_of_range_arguments_are_safe(void)
{
    ShioriDoc *d = NULL;
    size_t len = 77;
    const char *md = "# a\n\n[b](c)";

    CHECK(shiori_doc_text(NULL, &len) == NULL);
    CHECK_INT(len, 0);
    CHECK(shiori_doc_text(NULL, NULL) == NULL);
    CHECK_INT(shiori_doc_line_count(NULL), 0);
    len = 77;
    CHECK(shiori_doc_line(NULL, 0, &len) == NULL);
    CHECK_INT(len, 0);
    CHECK_INT(shiori_doc_heading_count(NULL), 0);
    CHECK(shiori_doc_heading(NULL, 0) == NULL);
    CHECK_INT(shiori_doc_link_count(NULL), 0);
    CHECK(shiori_doc_link(NULL, 0) == NULL);

    CHECK_INT(shiori_doc_open(&d, md, strlen(md), NULL), 0);
    len = 77;
    CHECK(shiori_doc_line(d, 3, &len) == NULL);
    CHECK_INT(len, 0);
    CHECK(shiori_doc_line(d, (size_t)-1, NULL) == NULL);
    CHECK(shiori_doc_line(d, 0, NULL) != NULL);
    CHECK(shiori_doc_heading(d, 1) == NULL);
    CHECK(shiori_doc_link(d, 1) == NULL);
    CHECK(shiori_doc_link(d, (size_t)-1) == NULL);
    shiori_doc_close(d);
}

static void open_reports_the_same_errors_as_render(void)
{
    ShioriDoc *d = (ShioriDoc *)1;
    ShioriOptions o = shiori_options_default();
    char *big;

    CHECK_INT(shiori_doc_open(NULL, "a", 1, NULL), SHIORI_ERR_ARG);
    CHECK_INT(shiori_doc_open(&d, NULL, 1, NULL), SHIORI_ERR_ARG);
    CHECK(d == NULL);
    o.width = 1;
    d = (ShioriDoc *)1;
    CHECK_INT(shiori_doc_open(&d, "a", 1, &o), SHIORI_ERR_ARG);
    CHECK(d == NULL);
    o.width = SHIORI_MAX_WIDTH + 1;
    CHECK_INT(shiori_doc_open(&d, "a", 1, &o), SHIORI_ERR_ARG);
    o = shiori_options_default();
    o.color_level = (irodori_color_level)9;
    CHECK_INT(shiori_doc_open(&d, "a", 1, &o), SHIORI_ERR_ARG);
    o = shiori_options_default();
    o.flags = 0x40u;
    CHECK_INT(shiori_doc_open(&d, "a", 1, &o), SHIORI_ERR_ARG);
    CHECK(d == NULL);
    big = (char *)malloc(SHIORI_MAX_INPUT_LEN + 2u);
    CHECK(big != NULL);
    if (big != NULL) {
        d = (ShioriDoc *)1;
        memset(big, 'a', SHIORI_MAX_INPUT_LEN + 1u);
        CHECK_INT(shiori_doc_open(&d, big, SHIORI_MAX_INPUT_LEN + 1u, NULL), SHIORI_ERR_TOO_LONG);
        CHECK(d == NULL);
        free(big);
    }
}

static void too_many_headings_or_links_is_an_error(void)
{
    size_t cap = (size_t)SHIORI_MAX_HEADINGS + 2u;
    char *md = (char *)malloc(cap * 8u);
    ShioriDoc *d = NULL;
    size_t n = 0;
    size_t i;
    ShioriOptions o = plain_opts(40);

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    for (i = 0; i < (size_t)SHIORI_MAX_HEADINGS; i++) {
        memcpy(md + n, "# h\n", 4);
        n += 4;
    }
    CHECK_INT(shiori_doc_open(&d, md, n, &o), 0); /* exactly at the cap */
    CHECK_INT(shiori_doc_heading_count(d), SHIORI_MAX_HEADINGS);
    shiori_doc_close(d);
    memcpy(md + n, "# h\n", 4);
    n += 4;
    d = (ShioriDoc *)1;
    CHECK_INT(shiori_doc_open(&d, md, n, &o), SHIORI_ERR_TOO_LONG);
    CHECK(d == NULL);
    CHECK(shiori_render(NULL, 0, md, n, &o) > 0); /* shiori_render has no such cap */

    n = 0;
    for (i = 0; i < (size_t)SHIORI_MAX_LINKS; i++) {
        memcpy(md + n, "<a@b> ", 6);
        n += 6;
    }
    o.width = 4000;
    CHECK_INT(shiori_doc_open(&d, md, n, &o), 0);
    CHECK_INT(shiori_doc_link_count(d), SHIORI_MAX_LINKS);
    shiori_doc_close(d);
    memcpy(md + n, "<a@b> ", 6);
    n += 6;
    d = (ShioriDoc *)1;
    CHECK_INT(shiori_doc_open(&d, md, n, &o), SHIORI_ERR_TOO_LONG);
    CHECK(d == NULL);
    free(md);
}

static void hostile_input_gives_a_consistent_document(void)
{
    static const char *const md[] = {
        "# \x1b[31mred\x1b[0m\n[\x1b]0;x\x07](http://a) <http://b\x1b>",
        "- [a](b)\n  - # [c](d)\n    > [e](f)\n\n```\n[g](h)\n```\n",
        "[a](<http://x\n[b](http://y)\n#\n# \n#  #\n",
    };
    size_t i;

    for (i = 0; i < sizeof md / sizeof md[0]; i++) {
        ShioriDoc *d = NULL;
        ShioriOptions o = plain_opts(9);
        size_t k;
        size_t lines;

        CHECK_INT(shiori_doc_open(&d, md[i], strlen(md[i]), &o), 0);
        if (d == NULL) {
            continue;
        }
        lines = shiori_doc_line_count(d);
        CHECK(out_check(shiori_doc_text(d, NULL), strlen(shiori_doc_text(d, NULL)), 9) == NULL);
        for (k = 0; k < shiori_doc_heading_count(d); k++) {
            CHECK(shiori_doc_heading(d, k)->line < lines);
            CHECK(shiori_doc_heading(d, k)->level >= 1 && shiori_doc_heading(d, k)->level <= 6);
        }
        for (k = 0; k < shiori_doc_link_count(d); k++) {
            CHECK(shiori_doc_link(d, k)->line < lines || lines == 0u);
        }
        shiori_doc_close(d);
    }
}

int main(void)
{
    RUN(open_and_close_a_document);
    RUN(lines_are_pointers_into_the_text_with_lengths);
    RUN(empty_documents_have_no_lines);
    RUN(headings_list_level_line_and_text);
    RUN(heading_line_indexes_follow_the_rendered_text);
    RUN(headings_inside_containers_have_their_own_lines);
    RUN(heading_source_lines_are_reported);
    RUN(heading_text_is_plain_and_whitespace_collapsed);
    RUN(the_link_table_lists_links_in_order);
    RUN(link_lines_are_where_the_text_starts);
    RUN(link_text_is_plain_and_urls_are_unescaped);
    RUN(the_link_table_never_holds_raw_control_bytes);
    RUN(the_document_matches_shiori_render_for_every_option_set);
    RUN(the_document_owns_everything_it_returns);
    RUN(documents_are_independent);
    RUN(null_and_out_of_range_arguments_are_safe);
    RUN(open_reports_the_same_errors_as_render);
    RUN(too_many_headings_or_links_is_an_error);
    RUN(hostile_input_gives_a_consistent_document);
    return t_finish();
}
