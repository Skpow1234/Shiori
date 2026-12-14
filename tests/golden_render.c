/* Golden outputs of the default theme at every color level (none / 16 / 256 /
   truecolor). The expected strings are written out byte for byte: SGR sequences
   are the ones Irodori's irodori_render produces for the degraded style. */
#include "check_output.h"
#include "test_util.h"

#define E "\x1b["
#define RESET E "0m"

static const char *const doc =
    "# Title *x*\n\n## Two\n\n### Three\n\n#### Four\n\n##### Five\n\n###### Six\n\n"
    "Hello *em* **strong** ***both*** `code` plain text that wraps.\n";

#define DOC_WIDTH 24

static void check_levels(const char *md, int width, const char *none, const char *c16,
                         const char *c256, const char *ctrue)
{
    const char *expected[4];
    int lv;

    expected[0] = none;
    expected[1] = c16;
    expected[2] = c256;
    expected[3] = ctrue;
    for (lv = 0; lv < 4; lv++) {
        const char *out = t_render_level(md, width, (irodori_color_level)lv);

        CHECK_STR(out, expected[lv]);
        CHECK(out_check(out, strlen(out), width) == NULL);
    }
}

static void document_without_color(void)
{
    CHECK_STR(t_render_level(doc, DOC_WIDTH, IRODORI_COLOR_NONE),
              "Title x\n\nTwo\n\nThree\n\nFour\n\nFive\n\nSix\n\n"
              "Hello em strong both\ncode plain text that\nwraps.");
}

static void document_at_16_colors(void)
{
    CHECK_STR(t_render_level(doc, DOC_WIDTH, IRODORI_COLOR_16),
              E "1;4;93m" "Title " RESET E "1;3;4;93m" "x" RESET "\n\n"
              E "1;96m" "Two" RESET "\n\n"
              E "1;32m" "Three" RESET "\n\n"
              E "1;94m" "Four" RESET "\n\n"
              E "1m" "Five" RESET "\n\n"
              E "2m" "Six" RESET "\n\n"
              "Hello " E "3m" "em" RESET " " E "1m" "strong" RESET " " E "1;3m" "both" RESET "\n"
              E "33;40m" "code" RESET " plain text that\n"
              "wraps.");
}

static void document_at_256_colors(void)
{
    CHECK_STR(t_render_level(doc, DOC_WIDTH, IRODORI_COLOR_256),
              E "1;4;38;5;221m" "Title " RESET E "1;3;4;38;5;221m" "x" RESET "\n\n"
              E "1;38;5;81m" "Two" RESET "\n\n"
              E "1;38;5;41m" "Three" RESET "\n\n"
              E "1;38;5;141m" "Four" RESET "\n\n"
              E "1m" "Five" RESET "\n\n"
              E "2m" "Six" RESET "\n\n"
              "Hello " E "3m" "em" RESET " " E "1m" "strong" RESET " " E "1;3m" "both" RESET "\n"
              E "38;5;215;48;5;236m" "code" RESET " plain text that\n"
              "wraps.");
}

static void document_at_truecolor(void)
{
    CHECK_STR(t_render_level(doc, DOC_WIDTH, IRODORI_COLOR_TRUE),
              E "1;4;38;2;255;215;95m" "Title " RESET E "1;3;4;38;2;255;215;95m" "x" RESET "\n\n"
              E "1;38;2;95;215;255m" "Two" RESET "\n\n"
              E "1;38;2;0;215;95m" "Three" RESET "\n\n"
              E "1;38;2;175;135;255m" "Four" RESET "\n\n"
              E "1m" "Five" RESET "\n\n"
              E "2m" "Six" RESET "\n\n"
              "Hello " E "3m" "em" RESET " " E "1m" "strong" RESET " " E "1;3m" "both" RESET "\n"
              E "38;2;255;175;95;48;2;48;48;48m" "code" RESET " plain text that\n"
              "wraps.");
}

static void inline_styles_at_every_level(void)
{
    check_levels("a *b* **c** `d`", 80,
                 "a b c d",
                 "a " E "3m" "b" RESET " " E "1m" "c" RESET " " E "33;40m" "d" RESET,
                 "a " E "3m" "b" RESET " " E "1m" "c" RESET " " E "38;5;215;48;5;236m" "d" RESET,
                 "a " E "3m" "b" RESET " " E "1m" "c" RESET " "
                 E "38;2;255;175;95;48;2;48;48;48m" "d" RESET);
}

static void code_span_degrades_at_every_level(void)
{
    check_levels("`d`", 80,
                 "d",
                 E "33;40m" "d" RESET,
                 E "38;5;215;48;5;236m" "d" RESET,
                 E "38;2;255;175;95;48;2;48;48;48m" "d" RESET);
}

static void wrapped_heading_closes_its_style_on_every_line(void)
{
    check_levels("# one two three four", 9,
                 "one two\nthree\nfour",
                 E "1;4;93m" "one two" RESET "\n" E "1;4;93m" "three" RESET "\n"
                 E "1;4;93m" "four" RESET,
                 E "1;4;38;5;221m" "one two" RESET "\n" E "1;4;38;5;221m" "three" RESET "\n"
                 E "1;4;38;5;221m" "four" RESET,
                 E "1;4;38;2;255;215;95m" "one two" RESET "\n"
                 E "1;4;38;2;255;215;95m" "three" RESET "\n"
                 E "1;4;38;2;255;215;95m" "four" RESET);
}

static void heading_with_emphasis_overlay_at_every_level(void)
{
    check_levels("## *a*", 80,
                 "a",
                 E "1;3;96m" "a" RESET,
                 E "1;3;38;5;81m" "a" RESET,
                 E "1;3;38;2;95;215;255m" "a" RESET);
}

static void wide_characters_in_a_styled_span_wrap_per_line(void)
{
    check_levels("**\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E**", 7,
                 "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\n\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E",
                 E "1m" "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" RESET "\n"
                 E "1m" "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" RESET,
                 E "1m" "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" RESET "\n"
                 E "1m" "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" RESET,
                 E "1m" "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" RESET "\n"
                 E "1m" "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" RESET);
}

static void every_golden_line_stands_on_its_own(void)
{
    int lv;

    for (lv = 0; lv < 4; lv++) {
        const char *out = t_render_level(doc, DOC_WIDTH, (irodori_color_level)lv);
        const char *line = out;

        /* each line, cut out and printed alone, leaves no style open */
        while (*line != '\0') {
            const char *nl = strchr(line, '\n');
            size_t n = nl != NULL ? (size_t)(nl - line) : strlen(line);

            CHECK(out_check(line, n, DOC_WIDTH) == NULL);
            line += n;
            if (*line == '\n') {
                line++;
            }
        }
    }
}

int main(void)
{
    RUN(document_without_color);
    RUN(document_at_16_colors);
    RUN(document_at_256_colors);
    RUN(document_at_truecolor);
    RUN(inline_styles_at_every_level);
    RUN(code_span_degrades_at_every_level);
    RUN(wrapped_heading_closes_its_style_on_every_line);
    RUN(heading_with_emphasis_overlay_at_every_level);
    RUN(wide_characters_in_a_styled_span_wrap_per_line);
    RUN(every_golden_line_stands_on_its_own);
    return t_finish();
}
