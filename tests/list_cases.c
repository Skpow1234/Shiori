/* Lists: unordered, ordered, nested, hanging indents, tight and loose. */
#include "check_output.h"
#include "test_util.h"

#define B0 "\xE2\x80\xA2" /* bullet, depth 0 */
#define B1 "\xE2\x97\xA6" /* white bullet, depth 1 */
#define B2 "\xE2\x96\xAA" /* small square, depth 2 */

static void bullets_make_unordered_items(void)
{
    CHECK_STR(R("- a\n- b", 80), B0 " a\n" B0 " b");
    CHECK_STR(R("* a\n* b", 80), B0 " a\n" B0 " b");
    CHECK_STR(R("+ a\n+ b", 80), B0 " a\n" B0 " b");
    CHECK_STR(R("- only", 80), B0 " only");
    CHECK_STR(R("   - three spaces of indent", 80), B0 " three spaces of indent");
    CHECK_STR(R("-   wide gap", 80), B0 " wide gap");
}

static void ordered_items_are_numbered_and_aligned(void)
{
    CHECK_STR(R("1. a\n2. b\n3. c", 80), "1. a\n2. b\n3. c");
    CHECK_STR(R("1) a\n2) b", 80), "1. a\n2. b");
    CHECK_STR(R("3. a\n4. b", 80), "3. a\n4. b");
    CHECK_STR(R("9. a\n10. b", 80), " 9. a\n10. b");
    CHECK_STR(R("98. a\n99. b\n100. c", 80), " 98. a\n 99. b\n100. c");
    CHECK_STR(R("0. zero\n1. one", 80), "0. zero\n1. one");
}

static void numbering_follows_the_first_number(void)
{
    CHECK_STR(R("5. a\n1. b\n1. c", 80), "5. a\n6. b\n7. c");
    CHECK_STR(R("1. a\n1. b\n1. c", 80), "1. a\n2. b\n3. c");
    CHECK_STR(R("7. only", 80), "7. only");
    CHECK_STR(R("999999999. a\n1. b", 80), " 999999999. a\n1000000000. b");
}

static void items_wrap_with_a_hanging_indent(void)
{
    CHECK_STR(R("- one two three four", 10), B0 " one two\n  three\n  four");
    CHECK_STR(R("1. aaa bbb ccc", 7), "1. aaa\n   bbb\n   ccc");
    CHECK_STR(R("10. aaa bbb\n11. ccc", 9), "10. aaa\n    bbb\n11. ccc");
    CHECK_STR(R("- a\n  b\n  c", 80), B0 " a b c");
    CHECK_STR(R("- a  \n  b", 80), B0 " a\n  b"); /* a hard break keeps the indent */
}

static void nested_lists_indent_and_change_bullets(void)
{
    CHECK_STR(R("- a\n  - b\n    - c", 80), B0 " a\n  " B1 " b\n    " B2 " c");
    CHECK_STR(R("- a\n  - b\n    - c\n      - d", 80),
              B0 " a\n  " B1 " b\n    " B2 " c\n      " B0 " d");
    CHECK_STR(R("1. a\n   1. b\n   2. c\n2. d", 80), "1. a\n   1. b\n   2. c\n2. d");
    CHECK_STR(R("- a\n  1. b\n  2. c", 80), B0 " a\n  1. b\n  2. c");
    CHECK_STR(R("- a\n    - b", 80), B0 " a\n  " B1 " b"); /* extra indent still nests */
    CHECK_STR(R("- a\n  - b\n- c", 80), B0 " a\n  " B1 " b\n" B0 " c");
}

static void tight_lists_have_no_empty_lines(void)
{
    CHECK_STR(R("- a\n- b\n- c", 80), B0 " a\n" B0 " b\n" B0 " c");
    CHECK_STR(R("- a\n  - b\n- c", 80), B0 " a\n  " B1 " b\n" B0 " c");
    CHECK_STR(R("- a\n  # h\n  text", 80), B0 " a\n  h\n  text");
}

static void loose_lists_separate_items_and_blocks(void)
{
    CHECK_STR(R("- a\n\n- b", 80), B0 " a\n\n" B0 " b");
    CHECK_STR(R("- a\n- b\n\n- c", 80), B0 " a\n\n" B0 " b\n\n" B0 " c");
    CHECK_STR(R("- a\n\n  b\n- c", 80), B0 " a\n\n  b\n\n" B0 " c");
    CHECK_STR(R("1. a\n\n2. b", 80), "1. a\n\n2. b");
    /* a blank line inside a nested list loosens only that list */
    CHECK_STR(R("- a\n  - b\n\n  - c\n- d", 80), B0 " a\n  " B1 " b\n\n  " B1 " c\n" B0 " d");
}

static void lists_interact_with_paragraphs(void)
{
    CHECK_STR(R("para\n- x", 80), "para\n\n" B0 " x");
    CHECK_STR(R("para\n1. x", 80), "para\n\n1. x");
    CHECK_STR(R("para\n2. x", 80), "para 2. x");  /* only 1 can interrupt */
    CHECK_STR(R("para\n*", 80), "para *");        /* an empty item cannot */
    CHECK_STR(R("- a\n\npara", 80), B0 " a\n\npara");
    CHECK_STR(R("- a\npara", 80), B0 " a para"); /* lazy continuation */
    CHECK_STR(R("1. a\nb\n   c", 80), "1. a b c");
}

static void items_hold_other_blocks(void)
{
    CHECK_STR(R("- # H\n  text", 80), B0 " H\n  text");
    CHECK_STR(R("- a\n  > q", 80), B0 " a\n  \xE2\x94\x82 q");
    CHECK_STR(R("- ```\n  code\n  ```", 80), B0 "   code");
    CHECK_STR(R("- a\n\n      code", 80), B0 " a\n\n    code");
    CHECK_STR(R("1. a\n   ***\n   b", 20),
              "1. a\n   \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n   b");
}

static void empty_items_show_only_their_marker(void)
{
    CHECK_STR(R("-\n- a", 80), B0 "\n" B0 " a");
    CHECK_STR(R("- \n- \n- a", 80), B0 "\n" B0 "\n" B0 " a");
    CHECK_STR(R("1.\n2. b", 80), "1.\n2. b");
    CHECK_STR(R("-\n  a", 80), B0 " a"); /* content on the next line belongs to the item */
}

static void markers_need_a_following_space(void)
{
    CHECK_STR(R("-a", 80), "-a");
    CHECK_STR(R("+a", 80), "+a");
    CHECK_STR(R("1.a", 80), "1.a");
    CHECK_STR(R("1 a", 80), "1 a");
    CHECK_STR(R("1234567890. too many digits", 80), "1234567890. too many digits");
    CHECK_STR(R("    - four spaces is code", 80), "  - four spaces is code");
}

static void a_new_marker_type_starts_a_new_list(void)
{
    CHECK_STR(R("- a\n* b", 80), B0 " a\n\n" B0 " b");
    CHECK_STR(R("1. a\n1) b", 80), "1. a\n\n1. b");
    CHECK_STR(R("- a\n1. b", 80), B0 " a\n\n1. b");
}

static void list_depth_is_capped_and_shown_literally_beyond(void)
{
    char md[128];
    const char *out;
    size_t n = 0;
    int i;

    for (i = 0; i < SHIORI_MAX_BLOCK_DEPTH + 4; i++) {
        md[n++] = '-';
        md[n++] = ' ';
    }
    md[n++] = 'x';
    md[n] = '\0';
    out = R(md, 200);
    CHECK(out[0] != '<');
    CHECK(strstr(out, "- - - - x") != NULL); /* the markers past the cap stay text */
    CHECK(out_check(out, strlen(out), 200) == NULL);
}

static void list_markers_use_their_theme_element(void)
{
    ShioriTheme t = shiori_theme_plain();

    t.style[SHIORI_EL_LIST_MARKER].attrs = IRODORI_ATTR_BOLD;
    CHECK_STR(RT("- a\n1. b", 80, &t, 0u), "[1]" B0 "[/] a\n\n[1]1.[/] b");
    CHECK_STR(RT("- a\n  - b", 80, &t, 0u), "[1]" B0 "[/] a\n  [1]" B1 "[/] b");
}

static void narrow_widths_drop_the_margin_instead_of_failing(void)
{
    CHECK_STR(R("- abc", 3), "abc");
    CHECK_STR(R("- abc", 4), B0 " ab\n  c");
    CHECK_STR(R("- a\n  - b\n    - c", 2), "a\nb\nc");
}

int main(void)
{
    RUN(bullets_make_unordered_items);
    RUN(ordered_items_are_numbered_and_aligned);
    RUN(numbering_follows_the_first_number);
    RUN(items_wrap_with_a_hanging_indent);
    RUN(nested_lists_indent_and_change_bullets);
    RUN(tight_lists_have_no_empty_lines);
    RUN(loose_lists_separate_items_and_blocks);
    RUN(lists_interact_with_paragraphs);
    RUN(items_hold_other_blocks);
    RUN(empty_items_show_only_their_marker);
    RUN(markers_need_a_following_space);
    RUN(a_new_marker_type_starts_a_new_list);
    RUN(list_depth_is_capped_and_shown_literally_beyond);
    RUN(list_markers_use_their_theme_element);
    RUN(narrow_widths_drop_the_margin_instead_of_failing);
    return t_finish();
}
