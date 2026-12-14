/* Links: inline, autolinks, images as alt text, OSC 8 hyperlinks, link list
   mode, limits and hostile targets. */
#include "check_output.h"
#include "test_util.h"

#define ESC "\x1b"
#define OPEN(url) ESC "]8;;" url ESC "\\"
#define CLOSE ESC "]8;;" ESC "\\"

static ShioriTheme link_theme(void)
{
    ShioriTheme t = shiori_theme_plain();

    t.style[SHIORI_EL_EMPHASIS].attrs = IRODORI_ATTR_ITALIC;
    t.style[SHIORI_EL_STRONG].attrs = IRODORI_ATTR_BOLD;
    t.style[SHIORI_EL_LINK].attrs = IRODORI_ATTR_UNDERLINE;
    t.style[SHIORI_EL_LINK_URL].attrs = IRODORI_ATTR_DIM;
    return t;
}

static void inline_links_show_their_text_in_the_link_style(void)
{
    ShioriTheme t = link_theme();

    CHECK_STR(RT("[a](http://x)", 80, &t, 0u), "[4]a[/]");
    CHECK_STR(RT("see [the docs](http://x) now", 80, &t, 0u), "see [4]the docs[/] now");
    CHECK_STR(RT("[*a* **b**](u)", 80, &t, 0u), "[3;4]a[/][4] [/][1;4]b[/]");
    CHECK_STR(RT("*[a](u)*", 80, &t, 0u), "[3;4]a[/]");
    CHECK_STR(RT("[`c`](u)", 80, &t, 0u), "[4]c[/]");
    CHECK_STR(RT("# [h](u)", 80, &t, 0u), "[4]h[/]");
    CHECK_STR(R("[a](http://x)", 80), "a");
}

static void destinations_and_titles(void)
{
    CHECK_STR(R("[a](b(c))", 80), "a");
    CHECK_STR(R("[a](b\\)c)", 80), "a");
    CHECK_STR(R("[a](<b c>)", 80), "a");
    CHECK_STR(R("[a](  b  )", 80), "a");
    CHECK_STR(R("[a](b \"t\")", 80), "a");
    CHECK_STR(R("[a](b 't')", 80), "a");
    CHECK_STR(R("[a](b (t))", 80), "a");
    CHECK_STR(R("[a](\n  b\n  \"t\"\n)", 80), "a");
    CHECK_STR(R("[a]()", 80), "a");
    CHECK_STR(R("[a](<>)", 80), "a");
    CHECK_STR(R("[a](b) c", 80), "a c");
}

static void malformed_links_stay_literal(void)
{
    CHECK_STR(R("[a]", 80), "[a]");
    CHECK_STR(R("[a] (b)", 80), "[a] (b)");
    CHECK_STR(R("[a][b]", 80), "[a][b]");
    CHECK_STR(R("[a](b", 80), "[a](b");
    CHECK_STR(R("[a](b c)", 80), "[a](b c)");
    CHECK_STR(R("[a](<b)", 80), "[a](<b)");
    CHECK_STR(R("[a](b \"t)", 80), "[a](b \"t)");
    CHECK_STR(R("a](b)", 80), "a](b)");
    CHECK_STR(R("\\[a](b)", 80), "[a](b)");
    CHECK_STR(R("[a\\](b)", 80), "[a](b)");
    CHECK_STR(R("[a](b))", 80), "a)");
}

static void links_do_not_nest(void)
{
    CHECK_STR(R("[a [b](c) d](e)", 80), "[a b d](e)");
    CHECK_STR(R("[[a](b)](c)", 80), "[a](c)");
    CHECK_STR(R("[a](b)[c](d)", 80), "ac");
    CHECK_STR(R("[![a](b)](c)", 80), "a");
}

static void images_become_their_alt_text(void)
{
    ShioriTheme t = link_theme();

    CHECK_STR(R("![alt](u.png)", 80), "alt");
    CHECK_STR(R("![*a* **b**](u)", 80), "a b");
    CHECK_STR(R("![a ![b](c)](d)", 80), "a b");
    CHECK_STR(R("![](u)", 80), "");
    CHECK_STR(R("x ![alt](u) y", 80), "x alt y");
    CHECK_STR(RT("![alt](u)", 80, &t, 0u), "alt");  /* not styled as a link */
    CHECK_STR(R("!\\[a](b)", 80), "![a](b)");
}

static void autolinks_show_the_address(void)
{
    ShioriTheme t = link_theme();

    CHECK_STR(RT("<http://a.b/c>", 80, &t, 0u), "[4]http://a.b/c[/]");
    CHECK_STR(R("<https://a.b/c?d=e&f#g>", 80), "https://a.b/c?d=e&f#g");
    CHECK_STR(R("<mailto:a@b.c>", 80), "mailto:a@b.c");
    CHECK_STR(R("<a@b.c>", 80), "a@b.c");
    CHECK_STR(R("<foo>", 80), "<foo>");
    CHECK_STR(R("<http://a b>", 80), "<http://a b>");
    CHECK_STR(R("<>", 80), "<>");
    CHECK_STR(R("<a:>", 80), "<a:>");
    CHECK_STR(R("x <ftp://a.b> y", 80), "x ftp://a.b y");
}

static void link_list_mode_appends_the_target(void)
{
    ShioriTheme t = link_theme();

    CHECK_STR(RF("[a](http://x)", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "a (http://x)");
    CHECK_STR(RF("[a](b \"title\")", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "a (b)");
    CHECK_STR(RF("[http://x](http://x)", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "http://x");
    CHECK_STR(RF("<http://x>", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "http://x");
    CHECK_STR(RF("![alt](u)", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "alt");
    CHECK_STR(RF("[a]()", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "a");
    CHECK_STR(RF("[a](b\\(c)", 80, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "a (b(c)");
    CHECK_STR(RT("[a](u)", 80, &t, SHIORI_LINK_LIST), "[4]a[/][2] (u)[/]");
    CHECK_STR(RF("[aa](u) b", 6, IRODORI_COLOR_NONE, SHIORI_LINK_LIST), "aa (u)\nb");
}

static void osc8_wraps_allowed_links(void)
{
    CHECK_STR(RF("[a](http://x)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8), OPEN("http://x") "a" CLOSE);
    CHECK_STR(RF("[a](https://x/y?z=1&w=2)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("https://x/y?z=1&w=2") "a" CLOSE);
    CHECK_STR(RF("[a](mailto:u@h.c)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("mailto:u@h.c") "a" CLOSE);
    CHECK_STR(RF("[a](HTTP://X.Y)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8), OPEN("HTTP://X.Y") "a" CLOSE);
    CHECK_STR(RF("<http://x>", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x") "http://x" CLOSE);
    CHECK_STR(RF("<u@h.c>", 80, IRODORI_COLOR_NONE, SHIORI_OSC8), OPEN("mailto:u@h.c") "u@h.c" CLOSE);
    CHECK_STR(RF("a [b](http://x) c", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              "a " OPEN("http://x") "b" CLOSE " c");
}

static void osc8_is_off_by_default(void)
{
    CHECK(strchr(R("[a](http://x)", 80), 0x1b) == NULL);
    CHECK(strchr(RF("[a](http://x)", 80, IRODORI_COLOR_TRUE, 0u), 0x1b + 0) != NULL); /* SGR only */
    CHECK(strstr(RF("[a](http://x)", 80, IRODORI_COLOR_TRUE, 0u), ESC "]") == NULL);
    CHECK(strstr(RF("[a](http://x)", 80, IRODORI_COLOR_TRUE, SHIORI_LINK_LIST), ESC "]") == NULL);
}

static void osc8_only_for_allowlisted_schemes(void)
{
    static const char *const bad[] = {
        "[a](javascript:alert(1))", "[a](JaVaScRiPt:x)", "[a](data:text/html,x)",
        "[a](file:///etc/passwd)",  "[a](ftp://x.y)",    "[a](x.html)",
        "[a](//x.y/z)",             "[a](#frag)",        "[a](http:/x)",
        "[a](http:)",               "[a](mailto:)",      "[a](vbscript:x)",
        "[a]()",                    "[a](ssh://h)",      "<ftp://x.y>",
        "<javascript:x>",
    };
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        const char *out = RF(bad[i], 80, IRODORI_COLOR_NONE, SHIORI_OSC8);

        if (strchr(out, 0x1b) != NULL) {
            T_FAIL("OSC 8 emitted for %s", bad[i]);
        }
        t_checks++;
    }
    CHECK_STR(RF("[a](javascript:x)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8), "a");
}

static void osc8_targets_are_percent_encoded(void)
{
    CHECK_STR(RF("[a](<http://x/y z>)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/y%20z") "a" CLOSE);
    CHECK_STR(RF("[a](http://x/\xC3\xA9)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%C3%A9") "a" CLOSE);
    CHECK_STR(RF("[a](http://x/\"q)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%22q") "a" CLOSE);
    CHECK_STR(RF("[a](<http://x/\\<q\\>>)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%3Cq%3E") "a" CLOSE);
    CHECK_STR(RF("[a](http://x/%41%zz)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%41%25zz") "a" CLOSE);
    CHECK_STR(RF("[a](http://x/\\\\q)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%5Cq") "a" CLOSE);
    /* an ESC in the target was replaced before it could reach the output */
    CHECK_STR(RF("[a](http://x/\x1b[31mq)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%EF%BF%BD[31mq") "a" CLOSE);
    /* a BEL / NUL / CR cannot end the sequence early either */
    CHECK_STR(RF("[a](http://x/\x07y)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x/%EF%BF%BDy") "a" CLOSE);
}

static void osc8_is_closed_and_reopened_on_every_line(void)
{
    CHECK_STR(RF("[aaa bbb](http://x)", 3, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x") "aaa" CLOSE "\n" OPEN("http://x") "bbb" CLOSE);
    CHECK_STR(RF("[a](http://x)\n\n- [b](http://y)", 20, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x") "a" CLOSE "\n\n\xE2\x80\xA2 " OPEN("http://y") "b" CLOSE);
    CHECK_STR(RF("[a](http://x)  \nb", 80, IRODORI_COLOR_NONE, SHIORI_OSC8),
              OPEN("http://x") "a" CLOSE "\nb");
    {
        const char *out = RF("# [one two three](http://x/y) end\n\n> [q](https://z) w", 7,
                             IRODORI_COLOR_256, SHIORI_OSC8);

        CHECK(out_check_osc(out, strlen(out), 7, 1) == NULL);
    }
}

static void osc8_and_color_work_together(void)
{
    CHECK_STR(RF("[a](http://x)", 80, IRODORI_COLOR_16, SHIORI_OSC8),
              OPEN("http://x") ESC "[4;94ma" ESC "[0m" CLOSE);
    CHECK_STR(RF("[a](ftp://x)", 80, IRODORI_COLOR_16, SHIORI_OSC8), ESC "[4;94ma" ESC "[0m");
    CHECK_STR(RF("[a](http://x)", 80, IRODORI_COLOR_NONE, SHIORI_OSC8 | SHIORI_LINK_LIST),
              OPEN("http://x") "a" CLOSE " (http://x)");
}

static void length_limits_make_a_link_literal_or_plain(void)
{
    static char md[SHIORI_MAX_URL_LEN * 4 + 64];
    size_t n;
    size_t k;
    const char *out;

    /* 7 + 2041 = 2048 bytes: a link, and an acceptable OSC 8 target */
    strcpy(md, "[a](http://");
    n = strlen(md);
    for (k = 0; k < (size_t)SHIORI_MAX_URL_LEN - 7u; k++) {
        md[n++] = 'x';
    }
    strcpy(md + n, ")");
    out = RF(md, 80, IRODORI_COLOR_NONE, SHIORI_OSC8);
    CHECK(strncmp(out, ESC "]8;;http://xxx", 14) == 0);
    CHECK(out_check_osc(out, strlen(out), 80, 1) == NULL);

    /* one byte more: not a link, the source text is shown */
    md[n++] = 'x';
    strcpy(md + n, ")");
    out = RF(md, 4000, IRODORI_COLOR_NONE, SHIORI_OSC8);
    CHECK(strncmp(out, "[a](http://xxx", 14) == 0);
    CHECK(strchr(out, 0x1b) == NULL);

    /* short as written, too long once percent-encoded: a link, but plain text */
    strcpy(md, "[a](http://");
    n = strlen(md);
    for (k = 0; k < 700u; k++) {
        md[n++] = (char)0xC3;
        md[n++] = (char)0xA9;
    }
    strcpy(md + n, ")");
    CHECK_STR(RF(md, 80, IRODORI_COLOR_NONE, SHIORI_OSC8), "a");
}

static void paren_depth_is_capped(void)
{
    char md[256];
    size_t n = 0;
    int i;

    memcpy(md, "[a](b", 5);
    n = 5;
    for (i = 0; i < SHIORI_MAX_PAREN_DEPTH; i++) {
        md[n++] = '(';
    }
    for (i = 0; i < SHIORI_MAX_PAREN_DEPTH; i++) {
        md[n++] = ')';
    }
    md[n++] = ')';
    md[n] = '\0';
    CHECK_STR(R(md, 200), "a");
    /* one level deeper is not accepted as a destination */
    n = 5;
    for (i = 0; i < SHIORI_MAX_PAREN_DEPTH + 1; i++) {
        md[n++] = '(';
    }
    for (i = 0; i < SHIORI_MAX_PAREN_DEPTH + 1; i++) {
        md[n++] = ')';
    }
    md[n++] = ')';
    md[n] = '\0';
    CHECK(R(md, 200)[0] == '[');
}

static void hostile_text_and_targets_never_reach_the_output_raw(void)
{
    static const char *const md[] = {
        "[x](http://a.b/\x1b]8;;http://evil/\x1b\\ y)",
        "[x](<http://a.b/\x1b]8;;evil\x07 z>) [y](<http://q\x1b\\>)",
        "[te\x1b[31mxt\x1b]0;t\x07](http://a.b) [\x9b" "2J](https://x.y)",
        "<http://a\x1b[2Jb> <https://q/\x1b]8;;x\x07z> <a\x1b@b.c>",
        "![al\x1b[31mt\x1b]52;c;QQ==\x07](http://i/\x1b.png)",
        "[a](http://x/\xE2\x80\xAE\xC2\x9B\x01\x7F)",
    };
    size_t i;

    for (i = 0; i < sizeof md / sizeof md[0]; i++) {
        uint32_t f;

        for (f = 0; f < 4u; f++) {
            const char *out = RF(md[i], 20, IRODORI_COLOR_16, f);

            if (out[0] == '<' && out[1] == 'E') {
                T_FAIL("case %u flags %u failed: %s", (unsigned)i, (unsigned)f, out);
            } else {
                const char *why = out_check_osc(out, strlen(out), 20, (f & SHIORI_OSC8) != 0u);

                if (why != NULL) {
                    T_FAIL("case %u flags %u: %s", (unsigned)i, (unsigned)f, why);
                }
            }
            t_checks++;
        }
    }
}

static void escapes_in_text_never_open_a_hyperlink(void)
{
    const char *out = RF("\x1b]8;;http://evil/\x07 click \x1b]8;;\x07", 80, IRODORI_COLOR_NONE,
                         SHIORI_OSC8);

    CHECK(strchr(out, 0x1b) == NULL);
    CHECK(strchr(out, 0x07) == NULL);
}

int main(void)
{
    RUN(inline_links_show_their_text_in_the_link_style);
    RUN(destinations_and_titles);
    RUN(malformed_links_stay_literal);
    RUN(links_do_not_nest);
    RUN(images_become_their_alt_text);
    RUN(autolinks_show_the_address);
    RUN(link_list_mode_appends_the_target);
    RUN(osc8_wraps_allowed_links);
    RUN(osc8_is_off_by_default);
    RUN(osc8_only_for_allowlisted_schemes);
    RUN(osc8_targets_are_percent_encoded);
    RUN(osc8_is_closed_and_reopened_on_every_line);
    RUN(osc8_and_color_work_together);
    RUN(length_limits_make_a_link_literal_or_plain);
    RUN(paren_depth_is_capped);
    RUN(hostile_text_and_targets_never_reach_the_output_raw);
    RUN(escapes_in_text_never_open_a_hyperlink);
    return t_finish();
}
