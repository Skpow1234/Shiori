/* Fenced and indented code blocks (and the info string, kept in the block
   records). */
#include "check_output.h"
#include "test_util.h"

#define BAR "\xE2\x94\x82"
#define B0 "\xE2\x80\xA2"

static void fenced_blocks_show_their_lines_indented(void)
{
    CHECK_STR(R("```\nint x;\n```", 80), "  int x;");
    CHECK_STR(R("~~~\nint x;\n~~~", 80), "  int x;");
    CHECK_STR(R("```\na\nb\nc\n```", 80), "  a\n  b\n  c");
    CHECK_STR(R("```\n  keep leading spaces\n```", 80), "    keep leading spaces");
    CHECK_STR(R("```\n```", 80), "");
}

static void code_is_literal_and_not_wrapped_like_text(void)
{
    CHECK_STR(R("```\n*a*  **b**  `c` # h [l](u) > q - i\n```", 80),
              "  *a*  **b**  `c` # h [l](u) > q - i");
    CHECK_STR(R("```\n\\*a\\* &amp;\n```", 80), "  \\*a\\* &amp;");
    CHECK_STR(R("```\na\tb\n```", 80), "  a   b"); /* tabs are expanded by the sanitizer */
    CHECK_STR(R("```\n    four\n```", 80), "      four");
}

static void long_code_lines_are_folded_at_the_width(void)
{
    CHECK_STR(R("```\n0123456789abcdef\n```", 10), "  01234567\n  89abcdef");
    CHECK_STR(R("```\n0123456789\n```", 8), "  012345\n  6789");
    CHECK_STR(R("```\n\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\n```", 6),
              "  \xE6\x97\xA5\xE6\x9C\xAC\n  \xE8\xAA\x9E");
    CHECK_STR(R("```\nab\n```", 3), "ab"); /* margin dropped when the content would not fit */
}

static void blank_lines_inside_a_block_are_kept(void)
{
    CHECK_STR(R("```\na\n\nb\n```", 80), "  a\n\n  b");
    CHECK_STR(R("```\na\n\n\nb\n```", 80), "  a\n\n\n  b");
    CHECK_STR(R("```\n\na\n```", 80), "\n  a");
    CHECK_STR(R("    a\n\n    b", 80), "  a\n\n  b");
}

static void fences_close_only_with_a_matching_long_enough_fence(void)
{
    CHECK_STR(R("```\na\n~~~\nb\n```", 80), "  a\n  ~~~\n  b");
    CHECK_STR(R("````\na\n```\nb\n````", 80), "  a\n  ```\n  b");
    CHECK_STR(R("```\na\n`````\nb", 80), "  a\n\nb"); /* a longer closing fence closes */
    CHECK_STR(R("~~~~\na\n~~~\n~~~~", 80), "  a\n  ~~~");
    CHECK_STR(R("```\na\n``` x\nb\n```", 80), "  a\n  ``` x\n  b");
}

static void an_unclosed_fence_runs_to_the_end(void)
{
    CHECK_STR(R("```\na\nb", 80), "  a\n  b");
    CHECK_STR(R("> ```\n> a\nlazy", 80), BAR "   a\n\nlazy");
    CHECK_STR(R("- ```\n  a\n- b", 80), B0 "   a\n" B0 " b");
    CHECK_STR(R("```", 80), "");
}

static void the_fence_indent_is_removed_from_content_lines(void)
{
    CHECK_STR(R("  ```\n  a\n   b\n c\n  ```", 80), "  a\n   b\n  c");
    CHECK_STR(R(" ```\n a\n  b\n```", 80), "  a\n   b");
    CHECK_STR(R("    ```\n    a\n    ```", 80), "  ```\n  a\n  ```"); /* four spaces: indented code */
}

static void invalid_fences_are_not_code(void)
{
    CHECK_STR(R("``\nx\n``", 80), "x"); /* a code span over three lines, not a fence */
    CHECK_STR(R("``` a`b\nx", 80), "``` a`b x");
    CHECK_STR(R("~~ x", 80), "~~ x");
    CHECK_STR(R("a ```\nb", 80), "a ``` b");
}

static void indented_blocks_need_four_spaces_and_a_blank_line_before_text(void)
{
    CHECK_STR(R("    a\n    b", 80), "  a\n  b");
    CHECK_STR(R("    a\n      b", 80), "  a\n    b");
    CHECK_STR(R("\ta\n\tb", 80), "  a\n  b");
    CHECK_STR(R("para\n    not code", 80), "para not code"); /* cannot interrupt a paragraph */
    CHECK_STR(R("para\n\n    code", 80), "para\n\n  code");
    CHECK_STR(R("    code\npara", 80), "  code\n\npara");
    CHECK_STR(R("    a\n\n\n\n    b\n\n", 80), "  a\n\n\n\n  b");
}

static void code_blocks_nest_in_containers(void)
{
    CHECK_STR(R("- a\n\n      code", 80), B0 " a\n\n    code");
    CHECK_STR(R("1. a\n\n       code", 80), "1. a\n\n     code");
    CHECK_STR(R(">     code", 80), BAR "   code");
    CHECK_STR(R("> ```\n> a\n> ```\n> b", 80), BAR "   a\n" BAR "\n" BAR " b");
}

static void code_blocks_are_separated_like_other_blocks(void)
{
    CHECK_STR(R("a\n\n```\nc\n```\n\nb", 80), "a\n\n  c\n\nb");
    CHECK_STR(R("a\n```\nc\n```\nb", 80), "a\n\n  c\n\nb");
    CHECK_STR(R("# H\n```\nc\n```", 80), "H\n\n  c");
    CHECK_STR(R("```\na\n```\n```\nb\n```", 80), "  a\n\n  b");
}

static void code_blocks_use_their_theme_element_for_the_text_only(void)
{
    ShioriTheme t = shiori_theme_plain();

    t.style[SHIORI_EL_CODE_BLOCK].attrs = IRODORI_ATTR_UNDERLINE;
    CHECK_STR(RT("```\nab\n\ncd\n```", 80, &t, 0u), "  [4]ab[/]\n\n  [4]cd[/]");
    CHECK_STR(RT("    ab", 80, &t, 0u), "  [4]ab[/]");
    CHECK_STR(RT("```\n0123456789\n```", 8, &t, 0u), "  [4]012345[/]\n  [4]6789[/]");
}

static void the_info_string_is_kept_in_the_block_record(void)
{
    static const struct {
        const char *md;
        const char *info;
        unsigned fenced;
    } cases[] = {
        {"```c\nx\n```", "c", 1u},
        {"``` rust extra words \nx\n```", "rust extra words", 1u},
        {"~~~ tilde `ok`\nx\n~~~", "tilde `ok`", 1u},
        {"```\nx\n```", "", 1u},
        {"    x", "", 0u},
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        ShioriBlocks b;
        size_t k;
        int found = 0;

        CHECK_INT(shiori_blocks_parse(&b, cases[i].md, strlen(cases[i].md)), 0);
        for (k = 0; k < b.n; k++) {
            const ShioriEvent *ev = &b.ev[k];

            if (ev->kind == SHIORI_EV_CODE) {
                const char *info = b.arena.data + ev->off - ev->flags;

                found = 1;
                CHECK_INT(ev->level, cases[i].fenced);
                CHECK_INT(ev->flags, strlen(cases[i].info));
                CHECK(memcmp(info, cases[i].info, ev->flags) == 0);
            }
        }
        CHECK(found);
        shiori_blocks_free(&b);
    }
    /* the info string is never part of the rendered output */
    CHECK_STR(R("```secret\nx\n```", 80), "  x");
}

static void escapes_in_a_fence_info_string_are_harmless(void)
{
    const char *out = R("```c\x1b[31m \x1b]0;t\x07\nbody \x1b[2J\n```", 80);

    CHECK(strchr(out, '\x1b') == NULL);
    CHECK(strchr(out, '\x07') == NULL);
    CHECK(out_check(out, strlen(out), 80) == NULL);
}

int main(void)
{
    RUN(fenced_blocks_show_their_lines_indented);
    RUN(code_is_literal_and_not_wrapped_like_text);
    RUN(long_code_lines_are_folded_at_the_width);
    RUN(blank_lines_inside_a_block_are_kept);
    RUN(fences_close_only_with_a_matching_long_enough_fence);
    RUN(an_unclosed_fence_runs_to_the_end);
    RUN(the_fence_indent_is_removed_from_content_lines);
    RUN(invalid_fences_are_not_code);
    RUN(indented_blocks_need_four_spaces_and_a_blank_line_before_text);
    RUN(code_blocks_nest_in_containers);
    RUN(code_blocks_are_separated_like_other_blocks);
    RUN(code_blocks_use_their_theme_element_for_the_text_only);
    RUN(the_info_string_is_kept_in_the_block_record);
    RUN(escapes_in_a_fence_info_string_are_harmless);
    return t_finish();
}
