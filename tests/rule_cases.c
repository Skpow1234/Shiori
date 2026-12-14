/* Thematic breaks: a rule as wide as the content area. */
#include "check_output.h"
#include "test_util.h"

#define R1 "\xE2\x94\x80" /* one rule character */
#define BAR "\xE2\x94\x82"
#define B0 "\xE2\x80\xA2"

static void every_break_form_becomes_a_rule(void)
{
    const char *forms[] = {"---", "***", "___", "- - -", "* * *", "_ _ _", "-----", "*****",
                           "   ---", "  * * * *", "---   ", "-  -  -"};
    size_t i;

    for (i = 0; i < sizeof forms / sizeof forms[0]; i++) {
        CHECK_STR(R(forms[i], 4), R1 R1 R1 R1);
    }
}

static void the_rule_is_as_wide_as_the_width(void)
{
    CHECK_STR(R("---", 2), R1 R1);
    CHECK_STR(R("---", 3), R1 R1 R1);
    CHECK_STR(R("---", 10), R1 R1 R1 R1 R1 R1 R1 R1 R1 R1);
    CHECK_INT(irodori_width(R("---", 80), strlen(R("---", 80))), 80);
    CHECK_INT(irodori_width(R("---", 200), strlen(R("---", 200))), 200);
    CHECK_INT(irodori_width(R("---", SHIORI_MAX_WIDTH), strlen(R("---", SHIORI_MAX_WIDTH))),
              SHIORI_MAX_WIDTH);
}

static void things_that_are_not_breaks(void)
{
    CHECK_STR(R("--", 80), "--");
    CHECK_STR(R("**", 80), "**");
    CHECK_STR(R("__", 80), "__");
    CHECK_STR(R("---a", 80), "---a");
    CHECK_STR(R("-*-", 80), "-*-");
    CHECK_STR(R("    ---", 80), "  ---"); /* four spaces: indented code */
}

static void rules_separate_blocks_with_empty_lines(void)
{
    CHECK_STR(R("a\n\n---\n\nb", 3), "a\n\n" R1 R1 R1 "\n\nb");
    CHECK_STR(R("a\n***\nb", 3), "a\n\n" R1 R1 R1 "\n\nb");
    CHECK_STR(R("---\n---", 3), R1 R1 R1 "\n\n" R1 R1 R1);
    CHECK_STR(R("# H\n---", 3), "H\n\n" R1 R1 R1); /* an ATX heading cannot be underlined */
}

static void a_dash_underline_is_a_heading_not_a_rule(void)
{
    CHECK_STR(R("a\n---", 5), "a");
    CHECK_STR(R("a\n***", 5), "a\n\n" R1 R1 R1 R1 R1);
    CHECK_STR(R("a\n\n---", 5), "a\n\n" R1 R1 R1 R1 R1);
}

static void rules_fit_inside_containers(void)
{
    CHECK_STR(R("> ---", 6), BAR " " R1 R1 R1 R1);
    CHECK_STR(R("* ---", 6), B0 " " R1 R1 R1 R1);
    CHECK_STR(R("- a\n  ***", 6), B0 " a\n  " R1 R1 R1 R1);
    CHECK_STR(R("> > ---", 8), BAR " " BAR " " R1 R1 R1 R1);
}

static void a_rule_interrupts_a_paragraph_and_a_list(void)
{
    CHECK_STR(R("a\n- - -\nb", 3), "a\n\n" R1 R1 R1 "\n\nb");
    CHECK_STR(R("- a\n***\n- b", 5), B0 " a\n\n" R1 R1 R1 R1 R1 "\n\n" B0 " b");
    CHECK_STR(R("> a\n***", 5), BAR " a\n\n" R1 R1 R1 R1 R1);
}

static void rules_use_their_theme_element(void)
{
    ShioriTheme t = shiori_theme_plain();

    t.style[SHIORI_EL_RULE].attrs = IRODORI_ATTR_DIM;
    CHECK_STR(RT("---", 3, &t, 0u), "[2]" R1 R1 R1 "[/]");
    CHECK_STR(RT("a\n\n***\n\nb", 2, &t, 0u), "a\n\n[2]" R1 R1 "[/]\n\nb");
}

static void rules_in_hostile_surroundings_stay_valid(void)
{
    const char *out = R("***\x1b[31m\n---\x1b]0;x\x07\n- - -\x1b", 9);

    CHECK(out[0] != '<');
    CHECK(out_check(out, strlen(out), 9) == NULL);
    CHECK(strchr(out, '\x1b') == NULL);
}

int main(void)
{
    RUN(every_break_form_becomes_a_rule);
    RUN(the_rule_is_as_wide_as_the_width);
    RUN(things_that_are_not_breaks);
    RUN(rules_separate_blocks_with_empty_lines);
    RUN(a_dash_underline_is_a_heading_not_a_rule);
    RUN(rules_fit_inside_containers);
    RUN(a_rule_interrupts_a_paragraph_and_a_list);
    RUN(rules_use_their_theme_element);
    RUN(rules_in_hostile_surroundings_stay_valid);
    return t_finish();
}
