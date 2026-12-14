/* Block quotes: the quote bar, nesting, lazy continuation, contents. */
#include "check_output.h"
#include "test_util.h"

#define BAR "\xE2\x94\x82"
#define B0 "\xE2\x80\xA2"

static void a_quote_gets_a_bar(void)
{
    CHECK_STR(R("> a", 80), BAR " a");
    CHECK_STR(R(">a", 80), BAR " a");
    CHECK_STR(R("   > a", 80), BAR " a");
    CHECK_STR(R("> a\n> b", 80), BAR " a b");
    CHECK_STR(R("> a  \n> b", 80), BAR " a\n" BAR " b");
}

static void quotes_nest(void)
{
    CHECK_STR(R(">> b", 80), BAR " " BAR " b");
    CHECK_STR(R("> a\n>\n> > b", 80), BAR " a\n" BAR "\n" BAR " " BAR " b");
    CHECK_STR(R("> > > c", 80), BAR " " BAR " " BAR " c");
    CHECK_STR(R("> a\n> > b\n> c", 80), BAR " a\n" BAR "\n" BAR " " BAR " b c");
}

static void lazy_continuation_joins_the_paragraph(void)
{
    CHECK_STR(R("> a\nb", 80), BAR " a b");
    CHECK_STR(R("> a\nb\nc", 80), BAR " a b c");
    CHECK_STR(R("> > a\nb", 80), BAR " " BAR " a b");
    CHECK_STR(R("> a\n\nb", 80), BAR " a\n\nb"); /* a blank line ends it */
    CHECK_STR(R("> a\n# H", 80), BAR " a\n\nH");
}

static void quote_content_wraps_inside_the_bar(void)
{
    CHECK_STR(R("> one two three", 8), BAR " one\n" BAR " two\n" BAR " three");
    CHECK_STR(R("> > aa bb cc", 8), BAR " " BAR " aa\n" BAR " " BAR " bb\n" BAR " " BAR " cc");
    CHECK_STR(R("> \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", 6), BAR " \xE6\x97\xA5\xE6\x9C\xAC\n" BAR " \xE8\xAA\x9E");
}

static void quotes_separate_by_blank_lines(void)
{
    CHECK_STR(R("> a\n\n> b", 80), BAR " a\n\n" BAR " b");
    CHECK_STR(R("a\n> b", 80), "a\n\n" BAR " b");
    CHECK_STR(R("> a\n\nb", 80), BAR " a\n\nb");
    CHECK_STR(R("> a\n> b\n\n\n> c", 80), BAR " a b\n\n" BAR " c");
}

static void quotes_hold_blocks(void)
{
    CHECK_STR(R("> # H\n> text", 80), BAR " H\n" BAR "\n" BAR " text");
    CHECK_STR(R("> - x\n> - y", 80), BAR " " B0 " x\n" BAR " " B0 " y");
    CHECK_STR(R("> ```\n> code\n> ```", 80), BAR "   code");
    CHECK_STR(R(">     code", 80), BAR "   code");
    CHECK_STR(R("> a\n>\n> b", 80), BAR " a\n" BAR "\n" BAR " b");
}

static void empty_quotes_produce_nothing(void)
{
    CHECK_STR(R(">", 80), "");
    CHECK_STR(R(">\n>\n>", 80), "");
    CHECK_STR(R("a\n\n>\n\nb", 80), "a\n\nb");
    CHECK_STR(R("> \n> a", 80), BAR " a");
}

static void quote_bar_uses_its_theme_element(void)
{
    ShioriTheme t = shiori_theme_plain();

    t.style[SHIORI_EL_QUOTE].attrs = IRODORI_ATTR_DIM;
    CHECK_STR(RT("> a", 80, &t, 0u), "[2]" BAR "[/] a");
    CHECK_STR(RT("> > a", 80, &t, 0u), "[2]" BAR "[/] [2]" BAR "[/] a");
    CHECK_STR(RT("> a\n>\n> b", 80, &t, 0u), "[2]" BAR "[/] a\n[2]" BAR "[/]\n[2]" BAR "[/] b");
}

static void quote_depth_is_capped_and_shown_literally_beyond(void)
{
    char md[128];
    const char *out;
    size_t n = 0;
    int i;

    for (i = 0; i < SHIORI_MAX_BLOCK_DEPTH + 4; i++) {
        md[n++] = '>';
    }
    md[n++] = 'x';
    md[n] = '\0';
    out = R(md, 200);
    CHECK(out[0] != '<' || out[1] != 'E');
    CHECK(strstr(out, ">>>> x") != NULL || strstr(out, ">>>>x") != NULL);
    CHECK(out_check(out, strlen(out), 200) == NULL);
}

static void narrow_widths_drop_the_margin_instead_of_failing(void)
{
    CHECK_STR(R("> abc", 3), "abc");
    CHECK_STR(R("> abc", 4), BAR " ab\n" BAR " c");
    CHECK_STR(R("> > a", 3), "a");
}

int main(void)
{
    RUN(a_quote_gets_a_bar);
    RUN(quotes_nest);
    RUN(lazy_continuation_joins_the_paragraph);
    RUN(quote_content_wraps_inside_the_bar);
    RUN(quotes_separate_by_blank_lines);
    RUN(quotes_hold_blocks);
    RUN(empty_quotes_produce_nothing);
    RUN(quote_bar_uses_its_theme_element);
    RUN(quote_depth_is_capped_and_shown_literally_beyond);
    RUN(narrow_widths_drop_the_margin_instead_of_failing);
    return t_finish();
}
