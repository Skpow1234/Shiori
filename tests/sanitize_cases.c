/* Sanitizer: invalid UTF-8, control characters, escapes, bidi, tabs, limits. */
#include "check_output.h"
#include "test_util.h"

#define FFFD "\xEF\xBF\xBD"

/* Sanitize `len` bytes of `in` into a static buffer (NUL-terminated copy). */
static const char *S(const char *in, size_t len)
{
    static char out[8192];
    char *clean = NULL;
    size_t clean_len = 0;
    int rc = shiori_sanitize(in, len, &clean, &clean_len);

    if (rc < 0) {
        snprintf(out, sizeof out, "<ERR %d>", rc);
        return out;
    }
    if (clean_len >= sizeof out) {
        shiori_mem_free(clean);
        return "<too big>";
    }
    memcpy(out, clean, clean_len + 1u);
    shiori_mem_free(clean);
    return out;
}

#define SS(lit) S((lit), sizeof(lit) - 1u)

static void ascii_and_valid_utf8_pass_through(void)
{
    CHECK_STR(SS("plain text\nsecond"), "plain text\nsecond");
    CHECK_STR(SS("caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80"),
              "caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80");
    CHECK_STR(SS(""), "");
    CHECK_STR(SS("\n\n"), "\n\n");
}

static void esc_and_csi_are_neutralized(void)
{
    CHECK_STR(SS("a\x1b[2Jb"), "a" FFFD "[2Jb");
    CHECK_STR(SS("\x1b[31mred\x1b[0m"), FFFD "[31mred" FFFD "[0m");
    CHECK_STR(SS("\x1b"), FFFD);
    CHECK(strchr(SS("\x1b\x1b\x1b[H"), '\x1b') == NULL);
}

static void osc_dcs_apc_strings_lose_their_introducer(void)
{
    CHECK(strchr(SS("\x1b]0;title\x07 text"), '\x1b') == NULL);
    CHECK(strchr(SS("\x1b]0;title\x07 text"), '\x07') == NULL);
    CHECK(strchr(SS("\x1b]52;c;SGVsbG8=\x1b\\"), '\x1b') == NULL);
    CHECK(strchr(SS("\x1bP1$r\x1b\\"), '\x1b') == NULL);
    CHECK(strchr(SS("\x1b_Gi=1;\x1b\\"), '\x1b') == NULL);
}

static void every_c0_except_lf_cr_tab_is_replaced(void)
{
    int c;

    for (c = 0; c < 0x20; c++) {
        char in[3];
        const char *r;

        if (c == '\n' || c == '\r' || c == '\t') {
            continue;
        }
        in[0] = 'a';
        in[1] = (char)c;
        in[2] = 'b';
        r = S(in, 3u);
        if (strcmp(r, "a" FFFD "b") != 0) {
            T_FAIL("C0 0x%02X not replaced", c);
        }
        t_checks++;
    }
}

static void del_is_replaced(void)
{
    CHECK_STR(SS("a\x7f" "b"), "a" FFFD "b");
}

static void c1_code_points_and_raw_bytes_are_replaced(void)
{
    uint32_t cp;

    /* U+0080 .. U+009F as proper UTF-8 (C2 80 .. C2 9F), including CSI U+009B */
    for (cp = 0x80u; cp <= 0x9Fu; cp++) {
        char in[4];
        const char *r;

        in[0] = 'a';
        in[1] = (char)0xC2;
        in[2] = (char)cp;
        in[3] = 'b';
        r = S(in, 4u);
        if (strcmp(r, "a" FFFD "b") != 0) {
            T_FAIL("C1 U+%04X not replaced", (unsigned)cp);
        }
        t_checks++;
    }
    /* the same bytes as lone 8-bit controls are invalid UTF-8 */
    CHECK_STR(SS("a\x9b" "31mb"), "a" FFFD "31mb");
    CHECK_STR(SS("a\x9d" "0;x\x9c"), "a" FFFD "0;x" FFFD);
    /* U+00A0 and U+00A1 are not C1 */
    CHECK_STR(SS("\xC2\xA0\xC2\xA1"), "\xC2\xA0\xC2\xA1");
}

static void invalid_utf8_each_bad_byte_becomes_fffd(void)
{
    CHECK_STR(SS("a\x80" "b"), "a" FFFD "b");            /* lone continuation */
    CHECK_STR(SS("a\xC0\x80" "b"), "a" FFFD FFFD "b");   /* overlong NUL */
    CHECK_STR(SS("a\xC1\xBF" "b"), "a" FFFD FFFD "b");   /* overlong */
    CHECK_STR(SS("a\xE0\x80\x80" "b"), "a" FFFD FFFD FFFD "b"); /* overlong */
    CHECK_STR(SS("a\xED\xA0\x80" "b"), "a" FFFD FFFD FFFD "b"); /* surrogate */
    CHECK_STR(SS("a\xF4\x90\x80\x80" "b"), "a" FFFD FFFD FFFD FFFD "b"); /* > U+10FFFF */
    CHECK_STR(SS("a\xF5\x80\x80\x80" "b"), "a" FFFD FFFD FFFD FFFD "b");
    CHECK_STR(SS("a\xFF\xFE" "b"), "a" FFFD FFFD "b");
    CHECK_STR(SS("a\xE2\x82"), "a" FFFD FFFD);            /* truncated at the end */
    CHECK_STR(SS("\xE2\x82" "x"), FFFD FFFD "x");         /* truncated in the middle */
    CHECK_STR(SS("\xF0\x9F\x98"), FFFD FFFD FFFD);
}

static void line_endings_are_normalized_to_lf(void)
{
    CHECK_STR(SS("a\r\nb"), "a\nb");
    CHECK_STR(SS("a\rb"), "a\nb");
    CHECK_STR(SS("a\n\rb"), "a\n\nb"); /* LF then CR: two line ends */
    CHECK_STR(SS("a\r\n\r\nb"), "a\n\nb");
    CHECK_STR(SS("\r"), "\n");
}

static void tab_expands_to_next_multiple_of_four(void)
{
    CHECK_STR(SS("\t"), "    ");
    CHECK_STR(SS("a\tb"), "a   b");
    CHECK_STR(SS("abcd\te"), "abcd    e");
    CHECK_STR(SS("ab\t\tc"), "ab      c");
    CHECK_STR(SS("a\n\tb"), "a\n    b"); /* the column restarts after a newline */
}

static void bidi_controls_are_removed(void)
{
    CHECK_STR(SS("a\xE2\x80\xAEz"), "az");                     /* U+202E RLO */
    CHECK_STR(SS("a\xE2\x80\xAAz\xE2\x80\xAB"), "az");        /* LRE RLE */
    CHECK_STR(SS("\xE2\x80\xAC\xE2\x80\xAD"), "");            /* PDF LRO */
    CHECK_STR(SS("\xE2\x81\xA6\xE2\x81\xA7\xE2\x81\xA8\xE2\x81\xA9x"), "x"); /* isolates */
    CHECK_STR(SS("a\xE2\x80\x8E" "b\xE2\x80\x8F" "c"), "abc"); /* LRM RLM */
    CHECK_STR(SS("a\xD8\x9Cz"), "az");                         /* ALM U+061C */
}

static void line_separators_and_bom(void)
{
    CHECK_STR(SS("a\xE2\x80\xA8" "b\xE2\x80\xA9" "c"), "a b c");     /* U+2028 U+2029 -> space */
    CHECK_STR(SS("\xEF\xBB\xBF" "abc"), "abc");                       /* BOM at offset 0 removed */
    CHECK_STR(SS("a\xEF\xBB\xBF" "b"), "a\xEF\xBB\xBF" "b");          /* a later one is kept */
}

static void null_bytes_are_data_not_terminators(void)
{
    CHECK_STR(SS("a\0b"), "a" FFFD "b");
    CHECK_STR(SS("\0\0"), FFFD FFFD);
}

static void argument_and_limit_errors(void)
{
    char *out = (char *)1;
    size_t out_len = 99;
    char *big = (char *)malloc(SHIORI_MAX_INPUT_LEN + 1u);

    CHECK_INT(shiori_sanitize(NULL, 1u, &out, &out_len), SHIORI_ERR_ARG);
    CHECK(out == NULL);
    CHECK_INT(out_len, 0);
    CHECK_INT(shiori_sanitize(NULL, 0u, &out, &out_len), 0); /* NULL with len 0 is "" */
    CHECK(out != NULL);
    shiori_mem_free(out);
    CHECK(big != NULL);
    if (big != NULL) {
        memset(big, 'a', SHIORI_MAX_INPUT_LEN + 1u);
        CHECK_INT(shiori_sanitize(big, SHIORI_MAX_INPUT_LEN + 1u, &out, &out_len),
                  SHIORI_ERR_TOO_LONG);
        CHECK(out == NULL);
        CHECK_INT(shiori_sanitize(big, SHIORI_MAX_INPUT_LEN, &out, &out_len), 0);
        CHECK_INT(out_len, SHIORI_MAX_INPUT_LEN);
        shiori_mem_free(out);
        free(big);
    }
}

static void worst_case_growth_fits_the_allocation(void)
{
    /* 4x growth: every byte a TAB at column 0 (4 spaces) or a bad byte (3 bytes) */
    size_t n = 4096;
    char *tabs = (char *)malloc(n);
    char *bad = (char *)malloc(n);
    char *out = NULL;
    size_t out_len = 0;
    size_t i;

    CHECK(tabs != NULL && bad != NULL);
    if (tabs == NULL || bad == NULL) {
        free(tabs);
        free(bad);
        return;
    }
    for (i = 0; i < n; i++) {
        tabs[i] = '\t';
        bad[i] = (char)0xFF;
    }
    /* tabs: 4 spaces, then the column is at a multiple of 4 -> 4 spaces each */
    CHECK_INT(shiori_sanitize(tabs, n, &out, &out_len), 0);
    CHECK_INT(out_len, n * 4u);
    shiori_mem_free(out);
    CHECK_INT(shiori_sanitize(bad, n, &out, &out_len), 0);
    CHECK_INT(out_len, n * 3u);
    shiori_mem_free(out);
    free(tabs);
    free(bad);
}

static void random_bytes_always_give_clean_text(void)
{
    uint32_t state = 12345u;
    int iter;

    for (iter = 0; iter < 3000; iter++) {
        unsigned char in[96];
        char *out = NULL;
        size_t out_len = 0;
        size_t n;
        size_t i;
        const char *why;

        state = state * 1664525u + 1013904223u;
        n = (state >> 16) % sizeof in;
        for (i = 0; i < n; i++) {
            state = state * 1664525u + 1013904223u;
            in[i] = (unsigned char)(state >> 24);
        }
        CHECK_INT(shiori_sanitize((const char *)in, n, &out, &out_len), 0);
        if (out == NULL) {
            return;
        }
        why = out_check(out, out_len, 0);
        if (why != NULL) {
            T_FAIL("iteration %d: %s", iter, why);
        }
        CHECK_INT(strlen(out), out_len);
        shiori_mem_free(out);
    }
}

static void decode_and_unicode_classes(void)
{
    uint32_t cp = 0;
    const unsigned char euro[] = {0xE2, 0x82, 0xAC};
    const unsigned char bad[] = {0xE2, 0x82};

    CHECK_INT(shiori_utf8_decode(euro, 3u, &cp), 3);
    CHECK_INT(cp, 0x20AC);
    CHECK_INT(shiori_utf8_decode(bad, 2u, &cp), 0);
    CHECK_INT(cp, 0xFFFD);
    CHECK(shiori_cp_is_space(0x3000u) && shiori_cp_is_space(0xA0u) && shiori_cp_is_space(' '));
    CHECK(!shiori_cp_is_space('a') && !shiori_cp_is_space(0x4E00u));
    CHECK(shiori_cp_is_punct('*') && shiori_cp_is_punct('_') && shiori_cp_is_punct(0x201Cu));
    CHECK(shiori_cp_is_punct(0x3002u - 1u) && shiori_cp_is_punct(0xFF0Cu));
    CHECK(!shiori_cp_is_punct('a') && !shiori_cp_is_punct('7') && !shiori_cp_is_punct(0x65E5u));
}

static void rendered_text_never_contains_input_escapes(void)
{
    const char *md = "\x1b]0;pwned\x07 hello \x1b[2J *x\x1b[31m* `\x1b[H` # \x1b[1m\n\x9b" "31m end";
    int w;
    irodori_color_level lv;

    for (lv = IRODORI_COLOR_NONE; lv <= IRODORI_COLOR_TRUE; lv = (irodori_color_level)(lv + 1)) {
        for (w = 2; w <= 40; w += 7) {
            const char *out = t_render_level(md, w, lv);

            CHECK(out[0] != '<');
            CHECK(out_check(out, strlen(out), w) == NULL);
            CHECK(strchr(out, '\x07') == NULL);
        }
    }
}

int main(void)
{
    RUN(ascii_and_valid_utf8_pass_through);
    RUN(esc_and_csi_are_neutralized);
    RUN(osc_dcs_apc_strings_lose_their_introducer);
    RUN(every_c0_except_lf_cr_tab_is_replaced);
    RUN(del_is_replaced);
    RUN(c1_code_points_and_raw_bytes_are_replaced);
    RUN(invalid_utf8_each_bad_byte_becomes_fffd);
    RUN(line_endings_are_normalized_to_lf);
    RUN(tab_expands_to_next_multiple_of_four);
    RUN(bidi_controls_are_removed);
    RUN(line_separators_and_bom);
    RUN(null_bytes_are_data_not_terminators);
    RUN(argument_and_limit_errors);
    RUN(worst_case_growth_fits_the_allocation);
    RUN(random_bytes_always_give_clean_text);
    RUN(decode_and_unicode_classes);
    RUN(rendered_text_never_contains_input_escapes);
    return t_finish();
}
