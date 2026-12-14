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

#define BUL "\xE2\x80\xA2"
#define BUL1 "\xE2\x97\xA6"
#define BAR "\xE2\x94\x82"
#define RUL "\xE2\x94\x80"

static void lists_at_every_level(void)
{
    check_levels("- bullet *em*\n  - nested\n\n3. c\n4. d", 20,
                 BUL " bullet em\n  " BUL1 " nested\n\n3. c\n4. d",
                 E "33m" BUL RESET " bullet " E "3m" "em" RESET "\n  " E "33m" BUL1 RESET " nested\n\n"
                 E "33m" "3." RESET " c\n" E "33m" "4." RESET " d",
                 E "38;5;149m" BUL RESET " bullet " E "3m" "em" RESET "\n  " E "38;5;149m" BUL1 RESET
                 " nested\n\n" E "38;5;149m" "3." RESET " c\n" E "38;5;149m" "4." RESET " d",
                 E "38;2;175;215;95m" BUL RESET " bullet " E "3m" "em" RESET "\n  "
                 E "38;2;175;215;95m" BUL1 RESET " nested\n\n"
                 E "38;2;175;215;95m" "3." RESET " c\n" E "38;2;175;215;95m" "4." RESET " d");
}

static void quotes_at_every_level(void)
{
    check_levels("> quote *em*\n> > nested", 20,
                 BAR " quote em\n" BAR "\n" BAR " " BAR " nested",
                 E "90m" BAR RESET " quote " E "3m" "em" RESET "\n" E "90m" BAR RESET "\n"
                 E "90m" BAR RESET " " E "90m" BAR RESET " nested",
                 E "38;5;67m" BAR RESET " quote " E "3m" "em" RESET "\n" E "38;5;67m" BAR RESET "\n"
                 E "38;5;67m" BAR RESET " " E "38;5;67m" BAR RESET " nested",
                 E "38;2;95;135;175m" BAR RESET " quote " E "3m" "em" RESET "\n"
                 E "38;2;95;135;175m" BAR RESET "\n"
                 E "38;2;95;135;175m" BAR RESET " " E "38;2;95;135;175m" BAR RESET " nested");
}

static void code_blocks_at_every_level(void)
{
    check_levels("```c\nint x;\n```\n\n    indented", 20,
                 "  int x;\n\n  indented",
                 "  " E "37;40m" "int x;" RESET "\n\n  " E "37;40m" "indented" RESET,
                 "  " E "38;5;187;48;5;235m" "int x;" RESET "\n\n  "
                 E "38;5;187;48;5;235m" "indented" RESET,
                 "  " E "38;2;215;215;175;48;2;38;38;38m" "int x;" RESET "\n\n  "
                 E "38;2;215;215;175;48;2;38;38;38m" "indented" RESET);
}

static void rules_at_every_level(void)
{
    check_levels("a\n\n---", 8,
                 "a\n\n" RUL RUL RUL RUL RUL RUL RUL RUL,
                 "a\n\n" E "90m" RUL RUL RUL RUL RUL RUL RUL RUL RESET,
                 "a\n\n" E "38;5;243m" RUL RUL RUL RUL RUL RUL RUL RUL RESET,
                 "a\n\n" E "38;2;118;118;118m" RUL RUL RUL RUL RUL RUL RUL RUL RESET);
}

static void links_at_every_level(void)
{
    check_levels("[a](http://x) <https://y>", 40,
                 "a https://y",
                 E "4;94m" "a" RESET " " E "4;94m" "https://y" RESET,
                 E "4;38;5;75m" "a" RESET " " E "4;38;5;75m" "https://y" RESET,
                 E "4;38;2;95;175;255m" "a" RESET " " E "4;38;2;95;175;255m" "https://y" RESET);
}

#define OSC_OPEN "\x1b]8;;http://x\x1b\\"
#define OSC_CLOSE "\x1b]8;;\x1b\\"

static void osc8_and_link_list_at_every_level(void)
{
    const char *exp[4];
    int lv;

    exp[0] = OSC_OPEN "a" OSC_CLOSE " (http://x) b";
    exp[1] = OSC_OPEN E "4;94m" "a" RESET OSC_CLOSE E "2;90m" " (http://x)" RESET " b";
    exp[2] = OSC_OPEN E "4;38;5;75m" "a" RESET OSC_CLOSE E "2;38;5;245m" " (http://x)" RESET " b";
    exp[3] = OSC_OPEN E "4;38;2;95;175;255m" "a" RESET OSC_CLOSE
             E "2;38;2;138;138;138m" " (http://x)" RESET " b";
    for (lv = 0; lv < 4; lv++) {
        const char *out = RF("[a](http://x) b", 40, (irodori_color_level)lv,
                             SHIORI_OSC8 | SHIORI_LINK_LIST);

        CHECK_STR(out, exp[lv]);
        CHECK(out_check_osc(out, strlen(out), 40, 1) == NULL);
    }
}

/* Remove SGR sequences from line[0..n) into out. */
static void strip_sgr(const char *line, size_t n, char *out)
{
    size_t i;
    size_t k = 0;

    for (i = 0; i < n; i++) {
        if (line[i] == '\x1b' && i + 1u < n && line[i + 1u] == '[') {
            while (i < n && line[i] != 'm') {
                i++;
            }
        } else {
            out[k++] = line[i];
        }
    }
    out[k] = '\0';
}

static void outline_line_offsets_match_the_rendered_text_at_every_level(void)
{
    const char *md = "# Alpha *one*\n\npara [x](http://x) text\n\n- item\n\n> ## Beta\n\nlast words here\n\n"
                     "Gamma\n=====\n";
    static const char *const want[] = {"Alpha one", "Beta", "Gamma"};
    int lv;

    for (lv = 0; lv < 4; lv++) {
        ShioriOptions o = shiori_options_default();
        ShioriDoc *d = NULL;
        size_t i;

        o.width = 12;
        o.color_level = (irodori_color_level)lv;
        CHECK_INT(shiori_doc_open(&d, md, strlen(md), &o), 0);
        CHECK_INT(shiori_doc_heading_count(d), 3);
        for (i = 0; i < shiori_doc_heading_count(d); i++) {
            const ShioriHeading *h = shiori_doc_heading(d, i);
            size_t n = 0;
            const char *line;
            char plain[256];

            CHECK(h != NULL);
            if (h == NULL) {
                continue;
            }
            CHECK_STR(h->text, want[i]);
            line = shiori_doc_line(d, h->line, &n);
            CHECK(line != NULL);
            if (line != NULL) {
                strip_sgr(line, n, plain);
                /* the first rendered line of the heading holds its first word */
                CHECK(strstr(plain, i == 0u ? "Alpha" : i == 1u ? "Beta" : "Gamma") != NULL);
            }
        }
        CHECK_INT(shiori_doc_link_count(d), 1);
        {
            const ShioriLink *l = shiori_doc_link(d, 0);
            size_t n = 0;
            const char *line = shiori_doc_line(d, l->line, &n);
            char plain[256];

            CHECK(line != NULL);
            if (line != NULL) {
                strip_sgr(line, n, plain);
                CHECK(strstr(plain, "x") != NULL);
                CHECK_STR(l->text, "x");
            }
        }
        shiori_doc_close(d);
    }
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
    RUN(lists_at_every_level);
    RUN(quotes_at_every_level);
    RUN(code_blocks_at_every_level);
    RUN(rules_at_every_level);
    RUN(links_at_every_level);
    RUN(osc8_and_link_list_at_every_level);
    RUN(outline_line_offsets_match_the_rendered_text_at_every_level);
    RUN(every_golden_line_stands_on_its_own);
    return t_finish();
}
