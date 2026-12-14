/* Word wrap: widths via Irodori (CJK, emoji, combining marks), long words,
   per-line self-contained styles, and the width property. */
#include "check_output.h"
#include "test_util.h"

static void exact_fit_and_one_column_short(void)
{
    CHECK_STR(R("aaa bbb", 7), "aaa bbb");
    CHECK_STR(R("aaa bbb", 6), "aaa\nbbb");
    CHECK_STR(R("aaa bbb", 3), "aaa\nbbb");
}

static void greedy_wrap_at_spaces(void)
{
    CHECK_STR(R("the quick brown fox jumps", 10), "the quick\nbrown fox\njumps");
    CHECK_STR(R("one two three four five six", 14), "one two three\nfour five six");
}

static void minimum_width_of_two(void)
{
    CHECK_STR(R("a b c d", 2), "a\nb\nc\nd");
    CHECK_STR(R("ab cd", 2), "ab\ncd");
    CHECK_STR(R("abc", 2), "ab\nc");
}

static void word_wider_than_the_line_is_split(void)
{
    CHECK_STR(R("abcdefghij", 4), "abcd\nefgh\nij");
    CHECK_STR(R("hi abcdefghij", 4), "hi\nabcd\nefgh\nij");
    CHECK_STR(R("ab cdefgh", 3), "ab\ncde\nfgh");
}

static void text_after_a_split_word_continues_the_last_piece(void)
{
    CHECK_STR(R("abcdefghij k", 4), "abcd\nefgh\nij k");
    CHECK_STR(R("abcdefghij kl", 4), "abcd\nefgh\nij\nkl");
}

static void no_space_at_line_edges(void)
{
    CHECK_STR(R("aaaa bbbb", 4), "aaaa\nbbbb");
    CHECK_STR(R("aaaa   bbbb", 4), "aaaa\nbbbb");
    CHECK_STR(R("a    b", 80), "a b");
}

static void cjk_characters_count_two_columns(void)
{
    const char *out = R("日本語日本語", 5);

    CHECK_STR(out, "日本\n語日\n本語");
    CHECK(out_check(out, strlen(out), 5) == NULL);
    CHECK_STR(R("日本 語", 5), "日本\n語");
    CHECK_STR(R("日日", 2), "日\n日");
    CHECK_STR(R("a日b", 2), "a\n日\nb");
}

static void emoji_and_joined_sequences_are_never_split(void)
{
    const char *family = "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7";
    const char *flag = "\xF0\x9F\x87\xAF\xF0\x9F\x87\xB5"; /* regional indicators J P */
    char md[128];

    CHECK_STR(R("\xF0\x9F\x98\x80\xF0\x9F\x98\x80\xF0\x9F\x98\x80", 4),
              "\xF0\x9F\x98\x80\xF0\x9F\x98\x80\n\xF0\x9F\x98\x80");
    /* the sequence is 6 columns wide: it stays whole when the line can hold it */
    snprintf(md, sizeof md, "%s x", family);
    {
        char expect[128];

        snprintf(expect, sizeof expect, "%s\nx", family);
        CHECK_STR(R(md, 6), expect);
    }
    /* on a 2-column line it is split after a joiner, never before one */
    {
        const char *out = R(family, 2);
        const char *p;

        CHECK_STR(out,
                  "\xF0\x9F\x91\xA8\xE2\x80\x8D\n\xF0\x9F\x91\xA9\xE2\x80\x8D\n\xF0\x9F\x91\xA7");
        CHECK(out_check(out, strlen(out), 2) == NULL);
        for (p = out; (p = strchr(p, '\n')) != NULL; p++) {
            CHECK(memcmp(p + 1, "\xE2\x80\x8D", 3) != 0); /* no line starts with a joiner */
        }
    }
    snprintf(md, sizeof md, "%s%s", flag, flag);
    {
        char expect[128];

        snprintf(expect, sizeof expect, "%s\n%s", flag, flag);
        CHECK_STR(R(md, 2), expect);
    }
}

static void combining_marks_stay_with_their_base(void)
{
    /* e + U+0301, four times: width 4, split into two lines of two */
    const char *md = "e\xCC\x81" "e\xCC\x81" "e\xCC\x81" "e\xCC\x81";
    const char *out = R(md, 2);

    CHECK_STR(out, "e\xCC\x81" "e\xCC\x81\n" "e\xCC\x81" "e\xCC\x81");
    CHECK(out_check(out, strlen(out), 2) == NULL);
}

static void no_break_space_does_not_break(void)
{
    CHECK_STR(R("a\xC2\xA0" "b c", 3), "a\xC2\xA0" "b\nc");
}

static void styled_word_split_closes_and_reopens_per_line(void)
{
    CHECK_STR(RM("**abcdefghij**", 4), "[1]abcd[/]\n[1]efgh[/]\n[1]ij[/]");
    CHECK_STR(RM("ab*cd*ef", 3), "ab[3]c[/]\n[3]d[/]ef");
    CHECK_STR(RM("*one two three*", 8), "[3]one two[/]\n[3]three[/]");
}

static void hard_break_and_wrap_interact(void)
{
    CHECK_STR(R("aa bb  \ncc dd ee", 5), "aa bb\ncc dd\nee");
}

static void widest_supported_line(void)
{
    char md[300];
    int rc;
    char *out = (char *)malloc(1024);
    ShioriOptions o = shiori_options_default();

    memset(md, 'x', 299);
    md[299] = '\0';
    o.width = SHIORI_MAX_WIDTH;
    o.color_level = IRODORI_COLOR_NONE;
    CHECK(out != NULL);
    if (out == NULL) {
        return;
    }
    rc = shiori_render(out, 1024, md, 299u, &o);
    CHECK_INT(rc, 299);
    free(out);
}

/* Words with ASCII, CJK, emoji and combining marks; no Markdown specials. */
static void build_random_text(uint32_t *state, char *buf, size_t cap)
{
    static const char *const pieces[] = {
        "a",  "bb",  "ccc", "word", "longerword", "x\xCC\x81", "\xE6\x97\xA5", "\xE6\x9C\xAC\xE8\xAA\x9E",
        "\xF0\x9F\x98\x80", "\xF0\x9F\x87\xAF\xF0\x9F\x87\xB5", "e\xCC\x81" "e\xCC\x81"};
    size_t n = 0;
    size_t words;
    size_t w;

    *state = *state * 1664525u + 1013904223u;
    words = 1u + ((*state >> 16) % 40u);
    for (w = 0; w < words; w++) {
        size_t parts;
        size_t p;

        *state = *state * 1664525u + 1013904223u;
        parts = 1u + ((*state >> 16) % 4u);
        for (p = 0; p < parts; p++) {
            const char *piece;

            *state = *state * 1664525u + 1013904223u;
            piece = pieces[(*state >> 16) % (sizeof pieces / sizeof pieces[0])];
            if (n + strlen(piece) + 3u >= cap) {
                break;
            }
            memcpy(buf + n, piece, strlen(piece));
            n += strlen(piece);
        }
        if (n + 3u < cap) {
            buf[n++] = (w % 7u == 6u) ? '\n' : ' ';
        }
    }
    buf[n] = '\0';
}

static void width_property_holds_for_generated_text(void)
{
    uint32_t state = 777u;
    int iter;

    for (iter = 0; iter < 400; iter++) {
        char md[1024];
        int width;
        irodori_color_level lv;
        const char *out;
        const char *why;

        build_random_text(&state, md, sizeof md);
        state = state * 1664525u + 1013904223u;
        width = 2 + (int)((state >> 16) % 30u);
        state = state * 1664525u + 1013904223u;
        lv = (irodori_color_level)((state >> 16) % 4u);
        out = t_render_level(md, width, lv);
        CHECK(out[0] != '<');
        why = out_check(out, strlen(out), width);
        if (why != NULL) {
            T_FAIL("iteration %d width %d: %s", iter, width, why);
        }
    }
}

static void wrapping_never_loses_or_adds_characters(void)
{
    uint32_t state = 4242u;
    int iter;

    for (iter = 0; iter < 200; iter++) {
        char md[1024];
        char squeezed_in[1024];
        char squeezed_out[1024];
        const char *out;
        size_t i;
        size_t a = 0;
        size_t b = 0;
        int width;

        build_random_text(&state, md, sizeof md);
        state = state * 1664525u + 1013904223u;
        width = 2 + (int)((state >> 16) % 12u);
        out = R(md, width);
        for (i = 0; md[i] != '\0'; i++) {
            if (md[i] != ' ' && md[i] != '\n') {
                squeezed_in[a++] = md[i];
            }
        }
        for (i = 0; out[i] != '\0'; i++) {
            if (out[i] != ' ' && out[i] != '\n') {
                squeezed_out[b++] = out[i];
            }
        }
        squeezed_in[a] = '\0';
        squeezed_out[b] = '\0';
        CHECK_STR(squeezed_out, squeezed_in);
    }
}

static void very_long_word_is_split_linearly_and_losslessly(void)
{
    size_t n = 200000;
    char *md = (char *)malloc(n + 1u);
    char *out = (char *)malloc(n * 2u);
    ShioriOptions o = shiori_options_default();
    size_t i;
    size_t lines = 1;
    size_t xs = 0;
    int rc;

    CHECK(md != NULL && out != NULL);
    if (md == NULL || out == NULL) {
        free(md);
        free(out);
        return;
    }
    memset(md, 'x', n);
    md[n] = '\0';
    o.width = 80;
    o.color_level = IRODORI_COLOR_NONE;
    rc = shiori_render(out, n * 2u, md, n, &o);
    CHECK(rc > 0);
    if (rc > 0) {
        size_t line_len = 0;

        CHECK(out_check(out, (size_t)rc, 80) == NULL);
        for (i = 0; i < (size_t)rc; i++) {
            if (out[i] == '\n') {
                lines++;
                line_len = 0;
            } else {
                xs++;
                line_len++;
            }
            if (line_len > 80u) {
                T_FAIL("line too long");
                break;
            }
        }
        CHECK_INT(xs, n);
        /* 200000 bytes = 3 words of 64 KiB + remainder; each piece starts a line */
        CHECK(lines >= n / 80u && lines <= n / 80u + 8u);
    }
    free(md);
    free(out);
}

int main(void)
{
    RUN(exact_fit_and_one_column_short);
    RUN(greedy_wrap_at_spaces);
    RUN(minimum_width_of_two);
    RUN(word_wider_than_the_line_is_split);
    RUN(text_after_a_split_word_continues_the_last_piece);
    RUN(no_space_at_line_edges);
    RUN(cjk_characters_count_two_columns);
    RUN(emoji_and_joined_sequences_are_never_split);
    RUN(combining_marks_stay_with_their_base);
    RUN(no_break_space_does_not_break);
    RUN(styled_word_split_closes_and_reopens_per_line);
    RUN(hard_break_and_wrap_interact);
    RUN(widest_supported_line);
    RUN(width_property_holds_for_generated_text);
    RUN(wrapping_never_loses_or_adds_characters);
    RUN(very_long_word_is_split_linearly_and_losslessly);
    return t_finish();
}
