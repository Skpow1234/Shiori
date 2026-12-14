/* Block pass: paragraphs, blank lines, and the literal degrade of constructs
   that belong to later milestones. Plain rendering (no color). */
#include "check_output.h"
#include "test_util.h"

static void single_line_paragraph(void)
{
    CHECK_STR(R("Hello world", 80), "Hello world");
    CHECK_STR(R("x", 80), "x");
}

static void consecutive_lines_join_with_a_space(void)
{
    CHECK_STR(R("line one\nline two", 80), "line one line two");
    CHECK_STR(R("a\nb\nc\nd", 80), "a b c d");
}

static void blank_line_separates_paragraphs_by_one_empty_line(void)
{
    CHECK_STR(R("a\n\nb", 80), "a\n\nb");
    CHECK_STR(R("first para\n\nsecond para\n\nthird", 80), "first para\n\nsecond para\n\nthird");
}

static void many_blank_lines_collapse_to_one(void)
{
    CHECK_STR(R("a\n\n\n\n   \n \t\nb", 80), "a\n\nb");
}

static void empty_and_blank_input_give_empty_output(void)
{
    CHECK_STR(R("", 80), "");
    CHECK_STR(R("   \n \n\n", 80), "");
    CHECK_STR(R("\n", 80), "");
}

static void leading_and_trailing_blank_lines_are_ignored(void)
{
    CHECK_STR(R("\n\n\ntext\n\n\n", 80), "text");
    CHECK_STR(R("   \n  text  \n   ", 80), "text");
}

static void leading_whitespace_is_stripped_from_every_line(void)
{
    CHECK_STR(R("   indented\n      more\n x", 80), "indented more x");
    /* four spaces start an indented code block; inside a paragraph they are stripped */
    CHECK_STR(R("    four spaces start code", 80), "  four spaces start code");
    CHECK_STR(R("para\n    four spaces continue it", 80), "para four spaces continue it");
}

static void two_trailing_spaces_make_a_hard_break(void)
{
    CHECK_STR(R("foo  \nbar", 80), "foo\nbar");
    CHECK_STR(R("foo     \nbar", 80), "foo\nbar");
    CHECK_STR(R("foo \nbar", 80), "foo bar"); /* one space: soft break */
    CHECK_STR(R("end of para   ", 80), "end of para"); /* no break at the very end */
}

static void tabs_expand_and_collapse_between_words(void)
{
    CHECK_STR(R("a\tb", 80), "a b");
    CHECK_STR(R("\ttext", 80), "  text"); /* a tab is an indented code block */
    CHECK_STR(R("p\n\ttext", 80), "p text");
}

static void crlf_and_cr_line_endings(void)
{
    CHECK_STR(R("a\r\nb\r\n\r\nc", 80), "a b\n\nc");
    CHECK_STR(R("a\rb\r\rc", 80), "a b\n\nc");
}

static void list_lines_become_items(void)
{
    CHECK_STR(R("- a\n- b\n- c", 80), "\xE2\x80\xA2 a\n\xE2\x80\xA2 b\n\xE2\x80\xA2 c");
    CHECK_STR(R("* a\n* b", 80), "\xE2\x80\xA2 a\n\xE2\x80\xA2 b");
    CHECK_STR(R("1. a\n2. b\n3. c", 80), "1. a\n2. b\n3. c");
    CHECK_STR(R("intro\n- a\n- b", 80), "intro\n\n\xE2\x80\xA2 a\n\xE2\x80\xA2 b");
}

static void numbers_in_prose_do_not_break_the_paragraph(void)
{
    CHECK_STR(R("it was\n2019. a good year", 80), "it was 2019. a good year");
    CHECK_STR(R("it was\n1. a good year", 80), "it was\n\n1. a good year"); /* "1." may interrupt */
}

static void quotes_and_fences_are_blocks(void)
{
    CHECK_STR(R("> quote\n> more", 80), "\xE2\x94\x82 quote more");
    CHECK_STR(R("```\ncode\n```", 80), "  code");
    CHECK_STR(R("~~~ c\nint x;\n~~~", 80), "  int x;");
}

static void thematic_break_lines_are_rules(void)
{
    CHECK_STR(R("---", 5), "\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80");
    CHECK_STR(R("***", 3), "\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80");
    CHECK_STR(R("___", 2), "\xE2\x94\x80\xE2\x94\x80");
    CHECK_STR(R("a\n\n- - -\n\nb", 4), "a\n\n\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n\nb");
}

static void paragraph_after_heading_starts_new_block(void)
{
    CHECK_STR(R("# T\ntext", 80), "T\n\ntext");
    CHECK_STR(R("text\n# T", 80), "text\n\nT");
}

static void paragraphs_keep_utf8_and_stay_valid(void)
{
    const char *out = R("caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80\n\nnext", 80);

    CHECK_STR(out, "caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80\n\nnext");
    CHECK(out_check(out, strlen(out), 80) == NULL);
}

int main(void)
{
    RUN(single_line_paragraph);
    RUN(consecutive_lines_join_with_a_space);
    RUN(blank_line_separates_paragraphs_by_one_empty_line);
    RUN(many_blank_lines_collapse_to_one);
    RUN(empty_and_blank_input_give_empty_output);
    RUN(leading_and_trailing_blank_lines_are_ignored);
    RUN(leading_whitespace_is_stripped_from_every_line);
    RUN(two_trailing_spaces_make_a_hard_break);
    RUN(tabs_expand_and_collapse_between_words);
    RUN(crlf_and_cr_line_endings);
    RUN(list_lines_become_items);
    RUN(numbers_in_prose_do_not_break_the_paragraph);
    RUN(quotes_and_fences_are_blocks);
    RUN(thematic_break_lines_are_rules);
    RUN(paragraph_after_heading_starts_new_block);
    RUN(paragraphs_keep_utf8_and_stay_valid);
    return t_finish();
}
