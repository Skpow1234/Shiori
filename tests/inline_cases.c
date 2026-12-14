/* Inline pass: emphasis, strong, code spans, breaks, backslash escapes.
   RM() shows styles as markers: [3] italic, [1] bold, [1;3] both, [2] code,
   [/] reset. R() is plain text. */
#include "check_output.h"
#include "test_util.h"

static void emphasis_with_stars_and_underscores(void)
{
    CHECK_STR(RM("*a*", 80), "[3]a[/]");
    CHECK_STR(RM("_a_", 80), "[3]a[/]");
    CHECK_STR(RM("x *a* y", 80), "x [3]a[/] y");
    CHECK_STR(RM("*two words*", 80), "[3]two words[/]");
    CHECK_STR(R("*a*", 80), "a");
}

static void strong_with_stars_and_underscores(void)
{
    CHECK_STR(RM("**a**", 80), "[1]a[/]");
    CHECK_STR(RM("__a__", 80), "[1]a[/]");
    CHECK_STR(RM("a **b c** d", 80), "a [1]b c[/] d");
}

static void nested_and_combined_emphasis(void)
{
    CHECK_STR(RM("***a***", 80), "[1;3]a[/]");
    CHECK_STR(RM("*a **b** c*", 80), "[3]a [/][1;3]b[/][3] c[/]");
    CHECK_STR(RM("**a *b* c**", 80), "[1]a [/][1;3]b[/][1] c[/]");
    CHECK_STR(RM("_a __b__ c_", 80), "[3]a [/][1;3]b[/][3] c[/]");
}

static void intraword_rules_for_stars_and_underscores(void)
{
    CHECK_STR(RM("a*b*c", 80), "a[3]b[/]c");
    CHECK_STR(R("snake_case_word", 80), "snake_case_word");
    CHECK_STR(RM("_foo_bar_", 80), "[3]foo_bar[/]");
    CHECK_STR(R("foo_bar_", 80), "foo_bar_");
}

static void unmatched_or_space_flanked_delimiters_stay_literal(void)
{
    CHECK_STR(R("*a", 80), "*a");
    CHECK_STR(R("a*", 80), "a*");
    CHECK_STR(R("**a", 80), "**a");
    CHECK_STR(R("* a *", 80), "* a *");
    CHECK_STR(R("a * b", 80), "a * b");
    CHECK_STR(R("_ a _", 80), "_ a _");
}

static void rule_of_three(void)
{
    CHECK_STR(RM("*foo**bar**baz*", 80), "[3]foo[/][1;3]bar[/][3]baz[/]");
    CHECK_STR(RM("*foo**bar*", 80), "[3]foo**bar[/]");
}

static void punctuation_flanking_ascii_and_unicode(void)
{
    CHECK_STR(RM("**\"hi\"**", 80), "[1]\"hi\"[/]");
    CHECK_STR(RM("*\xE2\x80\x9Chi\xE2\x80\x9D*", 80), "[3]\xE2\x80\x9Chi\xE2\x80\x9D[/]");
    /* a no-break space after the delimiter is Unicode whitespace: not flanking */
    CHECK_STR(R("*\xC2\xA0" "a*", 80), "*\xC2\xA0" "a*");
    CHECK_STR(RM("*\xE6\x97\xA5\xE6\x9C\xAC*", 80), "[3]\xE6\x97\xA5\xE6\x9C\xAC[/]");
}

static void code_spans_basic_and_with_backticks_inside(void)
{
    CHECK_STR(RM("`a`", 80), "[2]a[/]");
    CHECK_STR(RM("`` a`b ``", 80), "[2]a`b[/]");
    CHECK_STR(RM("x `y z` w", 80), "x [2]y z[/] w");
    CHECK_STR(RM("`a\nb`", 80), "[2]a b[/]");
}

static void code_span_strips_one_space_on_each_side(void)
{
    CHECK_STR(RM("x` a `y", 80), "x[2]a[/]y");
    CHECK_STR(RM("x`  a  `y", 80), "x[2] a [/]y"); /* only one space per side is stripped */
    CHECK_STR(RM("x` `y", 80), "x[2] [/]y");        /* all-space content is kept */
}

static void unmatched_backticks_are_literal(void)
{
    CHECK_STR(R("`a", 80), "`a");
    CHECK_STR(R("``a`", 80), "``a`");
    CHECK_STR(R("a ``` b", 80), "a ``` b");
    CHECK_STR(R("`a``", 80), "`a``");
}

static void code_span_shields_its_content(void)
{
    CHECK_STR(RM("`*a*`", 80), "[2]*a*[/]");
    CHECK_STR(RM("*a `b` c*", 80), "[3]a [/][2;3]b[/][3] c[/]");
    CHECK_STR(RM("`\\*`", 80), "[2]\\*[/]"); /* no escapes inside code */
}

static void backtick_run_length_limit(void)
{
    char md[256];
    size_t i;
    size_t n = 0;

    for (i = 0; i < 64u; i++) {
        md[n++] = '`';
    }
    md[n++] = 'x';
    for (i = 0; i < 64u; i++) {
        md[n++] = '`';
    }
    md[n] = '\0';
    CHECK_STR(RM(md, 200), "[2]x[/]"); /* 64 is the longest delimiter run */

    n = 0;
    for (i = 0; i < 65u; i++) {
        md[n++] = '`';
    }
    md[n++] = 'x';
    for (i = 0; i < 65u; i++) {
        md[n++] = '`';
    }
    md[n] = '\0';
    CHECK_STR(RM(md, 200), md); /* 65 is literal text */
}

static void backslash_escapes(void)
{
    CHECK_STR(R("\\*not em\\*", 80), "*not em*");
    CHECK_STR(R("\\\\", 80), "\\");
    CHECK_STR(R("a\\b", 80), "a\\b");
    CHECK_STR(R("\\`x\\`", 80), "`x`");
    CHECK_STR(R("\\# not a heading", 80), "# not a heading");
    CHECK_STR(R("end\\", 80), "end\\");
    CHECK_STR(RM("*a\\*b*", 80), "[3]a*b[/]");
}

static void hard_breaks_inside_styled_text_close_per_line(void)
{
    CHECK_STR(R("a\\\nb", 80), "a\nb");
    CHECK_STR(R("a  \nb", 80), "a\nb");
    CHECK_STR(RM("*a  \nb*", 80), "[3]a[/]\n[3]b[/]");
    CHECK_STR(RM("**a\\\nb**", 80), "[1]a[/]\n[1]b[/]");
}

static void soft_breaks_become_spaces(void)
{
    CHECK_STR(RM("*a\nb*", 80), "[3]a b[/]");
    CHECK_STR(R("a\nb\nc", 80), "a b c");
}

static void nesting_depth_cap_degrades_to_literal_delimiters(void)
{
    char md[1024];
    size_t n;
    int depth;

    for (depth = 32; depth <= 40; depth += 8) {
        const char *out;
        int stars = 0;
        int k;

        n = 0;
        for (k = 0; k < depth; k++) {
            memcpy(md + n, "*a ", 3);
            n += 3;
        }
        md[n++] = 'b';
        md[n++] = '*';
        for (k = 1; k < depth; k++) {
            memcpy(md + n, " x*", 3);
            n += 3;
        }
        md[n] = '\0';
        out = t_render_level(md, 2000, IRODORI_COLOR_NONE);
        CHECK(out[0] != '<');
        for (; *out != '\0'; out++) {
            if (*out == '*') {
                stars++;
            }
        }
        /* depth 32 is fully styled; depth 40: 8 pairs beyond the cap show their stars */
        CHECK_INT(stars, depth > SHIORI_MAX_DEPTH ? 2 * (depth - SHIORI_MAX_DEPTH) : 0);
    }
}

static void unsupported_inline_constructs_stay_literal(void)
{
    CHECK_STR(R("<b>x</b>", 80), "<b>x</b>");
    CHECK_STR(R("[link](http://x.y)", 80), "[link](http://x.y)");
    CHECK_STR(R("![img](u.png)", 80), "![img](u.png)");
    CHECK_STR(R("&amp; &lt;", 80), "&amp; &lt;");
}

int main(void)
{
    RUN(emphasis_with_stars_and_underscores);
    RUN(strong_with_stars_and_underscores);
    RUN(nested_and_combined_emphasis);
    RUN(intraword_rules_for_stars_and_underscores);
    RUN(unmatched_or_space_flanked_delimiters_stay_literal);
    RUN(rule_of_three);
    RUN(punctuation_flanking_ascii_and_unicode);
    RUN(code_spans_basic_and_with_backticks_inside);
    RUN(code_span_strips_one_space_on_each_side);
    RUN(unmatched_backticks_are_literal);
    RUN(code_span_shields_its_content);
    RUN(backtick_run_length_limit);
    RUN(backslash_escapes);
    RUN(hard_breaks_inside_styled_text_close_per_line);
    RUN(soft_breaks_become_spaces);
    RUN(nesting_depth_cap_degrades_to_literal_delimiters);
    RUN(unsupported_inline_constructs_stay_literal);
    return t_finish();
}
