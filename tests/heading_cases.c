/* ATX and setext headings. */
#include "check_output.h"
#include "test_util.h"

static void atx_headings_all_six_levels_render_their_text(void)
{
    CHECK_STR(R("# one", 80), "one");
    CHECK_STR(R("## two", 80), "two");
    CHECK_STR(R("### three", 80), "three");
    CHECK_STR(R("#### four", 80), "four");
    CHECK_STR(R("##### five", 80), "five");
    CHECK_STR(R("###### six", 80), "six");
}

static void each_level_uses_its_default_theme_style(void)
{
    static const char *const expected[6] = {
        "\x1b[1;4;38;2;255;215;95mx\x1b[0m",
        "\x1b[1;38;2;95;215;255mx\x1b[0m",
        "\x1b[1;38;2;0;215;95mx\x1b[0m",
        "\x1b[1;38;2;175;135;255mx\x1b[0m",
        "\x1b[1mx\x1b[0m",
        "\x1b[2mx\x1b[0m",
    };
    char md[16];
    int level;

    for (level = 1; level <= 6; level++) {
        memset(md, '#', (size_t)level);
        strcpy(md + level, " x");
        CHECK_STR(t_render_level(md, 80, IRODORI_COLOR_TRUE), expected[level - 1]);
    }
}

static void seven_hashes_or_no_space_are_not_headings(void)
{
    CHECK_STR(R("####### seven", 80), "####### seven");
    CHECK_STR(R("#hashtag", 80), "#hashtag");
    CHECK_STR(R("#5 items", 80), "#5 items");
    CHECK_STR(RM("#nospace", 80), "#nospace");
}

static void closing_sequence_is_removed_only_when_valid(void)
{
    CHECK_STR(R("## foo ##", 80), "foo");
    CHECK_STR(R("# foo #", 80), "foo");
    CHECK_STR(R("### foo ###     ", 80), "foo");
    CHECK_STR(R("### foo ### b", 80), "foo ### b");
    CHECK_STR(R("# foo#", 80), "foo#");
    CHECK_STR(R("# foo \\#", 80), "foo #");
}

static void empty_heading_produces_no_output(void)
{
    CHECK_STR(R("#", 80), "");
    CHECK_STR(R("## ##", 80), "");
    CHECK_STR(R("# \n\ntext", 80), "text");
    CHECK_STR(R("text\n#\nmore", 80), "text\n\nmore");
}

static void setext_heading_levels(void)
{
    CHECK_STR(RM("Title\n=====", 80), "[4]Title[/]");
    CHECK_STR(R("Sub\n---", 80), "Sub");
    CHECK_STR(t_render_level("Sub\n---", 80, IRODORI_COLOR_TRUE),
              "\x1b[1;38;2;95;215;255mSub\x1b[0m");
    CHECK_STR(RM("T\n=", 80), "[4]T[/]");
}

static void multi_line_setext_content_joins_lines(void)
{
    CHECK_STR(RM("one\ntwo\nthree\n===", 80), "[4]one two three[/]");
    CHECK_STR(R("a\nb\n---", 80), "a b");
}

static void non_underlines_do_not_make_setext_headings(void)
{
    CHECK_STR(R("===", 80), "===");
    CHECK_STR(R("Foo\n= =", 80), "Foo = =");
    CHECK_STR(R("text\n- - -", 6), "text\n\n\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80");
    CHECK_STR(R("Foo\n=== x", 80), "Foo === x");
}

static void inline_markup_inside_headings(void)
{
    CHECK_STR(RM("# *a* b", 80), "[3;4]a[/][4] b[/]");
    CHECK_STR(RM("# a `c`", 80), "[4]a [/][2;4]c[/]");
    CHECK_STR(RM("# **s**", 80), "[1;4]s[/]");
}

static void heading_wraps_without_indent_and_closes_style_per_line(void)
{
    CHECK_STR(R("# one two three four", 9), "one two\nthree\nfour");
    CHECK_STR(RM("# one two three four", 9), "[4]one two[/]\n[4]three[/]\n[4]four[/]");
}

static void up_to_three_spaces_of_indent_are_allowed(void)
{
    CHECK_STR(RM("   # x", 80), "[4]x[/]");
    CHECK_STR(RM("    # x", 80), "  # x"); /* four spaces: not a heading (an indented code block) */
}

static void headings_interrupt_paragraphs_and_get_empty_lines(void)
{
    CHECK_STR(R("para\n# H\nmore", 80), "para\n\nH\n\nmore");
    CHECK_STR(R("# a\n# b", 80), "a\n\nb");
    CHECK_STR(R("# a\n\n\n\npara", 80), "a\n\npara");
}

static void heading_text_is_trimmed_and_collapsed(void)
{
    CHECK_STR(R("#   spaced    out   ", 80), "spaced out");
    CHECK_STR(R("#\tTabbed", 80), "Tabbed");
}

static void wide_text_in_a_heading_stays_within_width(void)
{
    const char *out = R("# \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", 5);

    CHECK_STR(out, "\xE6\x97\xA5\xE6\x9C\xAC\n\xE8\xAA\x9E\xE6\x97\xA5\n\xE6\x9C\xAC\xE8\xAA\x9E");
    CHECK(out_check(out, strlen(out), 5) == NULL);
}

int main(void)
{
    RUN(atx_headings_all_six_levels_render_their_text);
    RUN(each_level_uses_its_default_theme_style);
    RUN(seven_hashes_or_no_space_are_not_headings);
    RUN(closing_sequence_is_removed_only_when_valid);
    RUN(empty_heading_produces_no_output);
    RUN(setext_heading_levels);
    RUN(multi_line_setext_content_joins_lines);
    RUN(non_underlines_do_not_make_setext_headings);
    RUN(inline_markup_inside_headings);
    RUN(heading_wraps_without_indent_and_closes_style_per_line);
    RUN(up_to_three_spaces_of_indent_are_allowed);
    RUN(headings_interrupt_paragraphs_and_get_empty_lines);
    RUN(heading_text_is_trimmed_and_collapsed);
    RUN(wide_text_in_a_heading_stays_within_width);
    return t_finish();
}
