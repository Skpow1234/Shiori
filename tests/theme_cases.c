/* Themes: default and plain themes, composition of block and inline styles,
   custom themes, and robustness against odd style values. */
#include "check_output.h"
#include "test_util.h"

static void default_theme_styles_the_documented_elements(void)
{
    ShioriTheme t = shiori_theme_default();

    CHECK(t.style[SHIORI_EL_TEXT].fg == 0u && t.style[SHIORI_EL_TEXT].attrs == 0u);
    CHECK((t.style[SHIORI_EL_H1].attrs & IRODORI_ATTR_BOLD) != 0u);
    CHECK((t.style[SHIORI_EL_H1].attrs & IRODORI_ATTR_UNDERLINE) != 0u);
    CHECK(t.style[SHIORI_EL_H1].fg == irodori_color_rgb(255u, 215u, 95u));
    CHECK((t.style[SHIORI_EL_EMPHASIS].attrs & IRODORI_ATTR_ITALIC) != 0u);
    CHECK((t.style[SHIORI_EL_STRONG].attrs & IRODORI_ATTR_BOLD) != 0u);
    CHECK(t.style[SHIORI_EL_CODE_SPAN].fg != 0u && t.style[SHIORI_EL_CODE_SPAN].bg != 0u);
}

static void plain_theme_is_all_zero_and_emits_no_escapes(void)
{
    ShioriTheme t = shiori_theme_plain();
    ShioriOptions o = shiori_options_default();
    char buf[256];
    size_t i;
    const char *md = "# Head\n\n**bold** *em* `code`";

    for (i = 0; i < (size_t)SHIORI_EL_COUNT; i++) {
        CHECK(t.style[i].fg == 0u && t.style[i].bg == 0u && t.style[i].attrs == 0u);
    }
    o.theme = &t;
    CHECK(shiori_render(buf, sizeof buf, md, strlen(md), &o) > 0);
    CHECK(strchr(buf, '\x1b') == NULL);
    CHECK_STR(buf, "Head\n\nbold em code");
}

static void custom_theme_is_used(void)
{
    ShioriTheme t = shiori_theme_plain();
    ShioriOptions o = shiori_options_default();
    char buf[256];

    t.style[SHIORI_EL_STRONG].fg = irodori_color_indexed(1);
    o.theme = &t;
    o.color_level = IRODORI_COLOR_16;
    CHECK(shiori_render(buf, sizeof buf, "a **b** c", 9u, &o) > 0);
    CHECK_STR(buf, "a \x1b[31mb\x1b[0m c");
}

static void compose_overlays_attrs_and_replaces_colors(void)
{
    ShioriTheme t = shiori_theme_plain();
    IrodoriStyle s;

    t.style[SHIORI_EL_H2].fg = irodori_color_indexed(2);
    t.style[SHIORI_EL_H2].attrs = IRODORI_ATTR_BOLD;
    t.style[SHIORI_EL_EMPHASIS].attrs = IRODORI_ATTR_ITALIC;
    t.style[SHIORI_EL_STRONG].fg = irodori_color_indexed(5);
    t.style[SHIORI_EL_CODE_SPAN].bg = irodori_color_indexed(8);

    s = shiori_theme_compose(&t, SHIORI_ST_MAKE(SHIORI_EL_H2, 0u));
    CHECK(s.fg == irodori_color_indexed(2) && s.attrs == IRODORI_ATTR_BOLD);
    s = shiori_theme_compose(&t, SHIORI_ST_MAKE(SHIORI_EL_H2, SHIORI_ST_EM));
    CHECK(s.fg == irodori_color_indexed(2));
    CHECK(s.attrs == (IRODORI_ATTR_BOLD | IRODORI_ATTR_ITALIC));
    s = shiori_theme_compose(&t, SHIORI_ST_MAKE(SHIORI_EL_H2, SHIORI_ST_STRONG));
    CHECK(s.fg == irodori_color_indexed(5)); /* a non-default fg replaces the block's */
    s = shiori_theme_compose(&t, SHIORI_ST_MAKE(SHIORI_EL_TEXT, SHIORI_ST_CODE | SHIORI_ST_EM));
    CHECK(s.bg == irodori_color_indexed(8) && s.attrs == IRODORI_ATTR_ITALIC);
}

static void compose_ignores_an_out_of_range_block_element(void)
{
    ShioriTheme t = shiori_theme_plain();
    IrodoriStyle s;

    t.style[SHIORI_EL_TEXT].attrs = IRODORI_ATTR_DIM;
    s = shiori_theme_compose(&t, 9999u);
    CHECK(s.attrs == IRODORI_ATTR_DIM); /* falls back to the TEXT style */
}

static void odd_style_values_do_not_break_rendering(void)
{
    ShioriTheme t = shiori_theme_plain();
    ShioriOptions o = shiori_options_default();
    char buf[256];
    int rc;

    t.style[SHIORI_EL_TEXT].fg = 0x7F000000u;           /* unknown color tag */
    t.style[SHIORI_EL_TEXT].bg = 0xFFFFFFFFu;
    t.style[SHIORI_EL_TEXT].attrs = 0xFFE0u;            /* unknown attribute bits */
    o.theme = &t;
    rc = shiori_render(buf, sizeof buf, "plain text", 10u, &o);
    CHECK(rc > 0);
    CHECK(out_check(buf, (size_t)rc, 80) == NULL);
}

static void theme_is_copied_at_the_start_of_the_call(void)
{
    ShioriTheme t = shiori_theme_plain();
    ShioriOptions o = shiori_options_default();
    char a[128];
    char b[128];

    t.style[SHIORI_EL_EMPHASIS].attrs = IRODORI_ATTR_ITALIC;
    o.theme = &t;
    o.color_level = IRODORI_COLOR_16;
    CHECK(shiori_render(a, sizeof a, "*x*", 3u, &o) > 0);
    t.style[SHIORI_EL_EMPHASIS].attrs = IRODORI_ATTR_BOLD; /* later changes do not matter */
    CHECK_STR(a, "\x1b[3mx\x1b[0m");
    CHECK(shiori_render(b, sizeof b, "*x*", 3u, &o) > 0);
    CHECK_STR(b, "\x1b[1mx\x1b[0m");
}

static void heading_style_covers_the_whole_heading_line(void)
{
    ShioriTheme t = shiori_theme_plain();
    ShioriOptions o = shiori_options_default();
    char buf[256];

    t.style[SHIORI_EL_H3].bg = irodori_color_indexed(4);
    o.theme = &t;
    o.color_level = IRODORI_COLOR_16;
    CHECK(shiori_render(buf, sizeof buf, "### a b", 7u, &o) > 0);
    CHECK_STR(buf, "\x1b[44ma b\x1b[0m"); /* one run: the space carries the style too */
}

int main(void)
{
    RUN(default_theme_styles_the_documented_elements);
    RUN(plain_theme_is_all_zero_and_emits_no_escapes);
    RUN(custom_theme_is_used);
    RUN(compose_overlays_attrs_and_replaces_colors);
    RUN(compose_ignores_an_out_of_range_block_element);
    RUN(odd_style_values_do_not_break_rendering);
    RUN(theme_is_copied_at_the_start_of_the_call);
    RUN(heading_style_covers_the_whole_heading_line);
    return t_finish();
}
