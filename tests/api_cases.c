/* Public API: version macros, options, buffer rules, errors, limits. */
#include "check_output.h"
#include "test_util.h"

#include <limits.h>

#define CANARY 0xA5u

static void version_macros_match_cmake(void)
{
    CHECK_INT(SHIORI_VERSION_MAJOR, SHIORI_EXPECTED_VERSION_MAJOR);
    CHECK_INT(SHIORI_VERSION_MINOR, SHIORI_EXPECTED_VERSION_MINOR);
    CHECK_INT(SHIORI_VERSION_PATCH, SHIORI_EXPECTED_VERSION_PATCH);
}

static void status_values_match_irodori(void)
{
    CHECK_INT(SHIORI_ERR_ARG, IRODORI_ERR_ARG);
    CHECK_INT(SHIORI_ERR_BUFFER, IRODORI_ERR_BUFFER);
    CHECK_INT(SHIORI_ERR_TOO_LONG, IRODORI_ERR_TOO_LONG);
    CHECK(SHIORI_ERR_NOMEM < 0);
    CHECK_INT(SHIORI_OK, 0);
}

static void default_options_values(void)
{
    ShioriOptions o = shiori_options_default();

    CHECK_INT(o.width, 80);
    CHECK_INT(o.width, SHIORI_DEFAULT_WIDTH);
    CHECK(o.theme == NULL);
    CHECK_INT(o.color_level, IRODORI_COLOR_TRUE);
    CHECK(o.flags == 0u);
}

static void null_opts_equals_default_options(void)
{
    char a[512];
    char b[512];
    ShioriOptions o = shiori_options_default();
    const char *md = "# Title\n\nSome *text* with `code` that is long enough to wrap around "
                     "the default width of eighty columns, it really is.";

    CHECK(shiori_render(a, sizeof a, md, strlen(md), NULL) > 0);
    CHECK(shiori_render(b, sizeof b, md, strlen(md), &o) > 0);
    CHECK_STR(a, b);
}

static void null_theme_equals_default_theme(void)
{
    char a[512];
    char b[512];
    ShioriTheme theme = shiori_theme_default();
    ShioriOptions o = shiori_options_default();
    const char *md = "# Title\n\n**bold** and *em* and `code`";

    o.width = 30;
    CHECK(shiori_render(a, sizeof a, md, strlen(md), &o) > 0);
    o.theme = &theme;
    CHECK(shiori_render(b, sizeof b, md, strlen(md), &o) > 0);
    CHECK_STR(a, b);
}

static void size_query_matches_written_length(void)
{
    ShioriOptions o = shiori_options_default();
    const char *md = "one *two* three\n\nfour";
    char buf[256];
    int need;
    int wrote;

    o.width = 10;
    need = shiori_render(NULL, 0, md, strlen(md), &o);
    CHECK(need > 0);
    wrote = shiori_render(buf, sizeof buf, md, strlen(md), &o);
    CHECK_INT(wrote, need);
    CHECK_INT(strlen(buf), (size_t)need);
}

static void exact_buffer_succeeds_one_less_fails_all_or_nothing(void)
{
    ShioriOptions o = shiori_options_default();
    const char *md = "# Head\n\nBody with **strong** text.";
    unsigned char guarded[256];
    int need;
    size_t sz;

    o.width = 12;
    need = shiori_render(NULL, 0, md, strlen(md), &o);
    CHECK(need > 0);
    for (sz = 1; sz <= (size_t)need + 1u; sz++) {
        int rc;
        size_t k;

        memset(guarded, (int)CANARY, sizeof guarded);
        rc = shiori_render((char *)guarded, sz, md, strlen(md), &o);
        if (sz < (size_t)need + 1u) {
            CHECK_INT(rc, SHIORI_ERR_BUFFER);
            CHECK(guarded[0] == 0u); /* nothing partial is left */
        } else {
            CHECK_INT(rc, need);
            CHECK(guarded[need] == 0u);
        }
        for (k = sz; k < sizeof guarded; k++) { /* never written past dst_sz */
            if (guarded[k] != CANARY) {
                T_FAIL("byte %zu past dst_sz=%zu was written", k, sz);
                break;
            }
        }
    }
}

static void empty_input_renders_empty_string(void)
{
    char buf[4] = {'x', 'x', 'x', 'x'};
    ShioriOptions o = shiori_options_default();

    CHECK_INT(shiori_render(NULL, 0, "", 0, &o), 0);
    CHECK_INT(shiori_render(buf, sizeof buf, "", 0, &o), 0);
    CHECK(buf[0] == '\0');
    CHECK_INT(shiori_render(buf, 1, NULL, 0, &o), 0); /* md == NULL with len == 0 */
    CHECK_INT(shiori_render(NULL, 0, NULL, 0, NULL), 0);
}

static void null_and_buffer_argument_errors(void)
{
    char buf[16];
    ShioriOptions o = shiori_options_default();

    memset(buf, 'x', sizeof buf);
    CHECK_INT(shiori_render(buf, sizeof buf, NULL, 3, &o), SHIORI_ERR_ARG);
    CHECK(buf[0] == '\0');
    CHECK_INT(shiori_render(NULL, 5, "a", 1, &o), SHIORI_ERR_ARG);
    memset(buf, 'x', sizeof buf);
    CHECK_INT(shiori_render(buf, 0, "a", 1, &o), SHIORI_ERR_BUFFER);
    CHECK(buf[0] == 'x'); /* no room for even the NUL: untouched */
    CHECK_INT(shiori_render(NULL, 0, NULL, 1, &o), SHIORI_ERR_ARG);
}

static void width_range_is_enforced(void)
{
    ShioriOptions o = shiori_options_default();
    char buf[64];
    int w;
    const int bad[] = {INT_MIN, -1, 0, 1, SHIORI_MAX_WIDTH + 1, INT_MAX};

    for (w = 0; w < (int)(sizeof bad / sizeof bad[0]); w++) {
        o.width = bad[w];
        CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), SHIORI_ERR_ARG);
        CHECK_INT(shiori_render(NULL, 0, "x", 1, &o), SHIORI_ERR_ARG);
    }
    o.width = SHIORI_MIN_WIDTH;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), 1);
    o.width = SHIORI_MAX_WIDTH;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), 1);
}

static void color_level_and_flags_are_validated(void)
{
    ShioriOptions o = shiori_options_default();
    char buf[64];

    o.color_level = (irodori_color_level)-1;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), SHIORI_ERR_ARG);
    o.color_level = (irodori_color_level)4;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), SHIORI_ERR_ARG);
    o.color_level = IRODORI_COLOR_NONE;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), 1);
    o.flags = SHIORI_OSC8;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), 1);
    o.flags = SHIORI_LINK_LIST;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), 1);
    o.flags = SHIORI_OSC8 | SHIORI_LINK_LIST;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), 1);
    o.flags = 0x04u; /* reserved for a later milestone */
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), SHIORI_ERR_ARG);
    o.flags = 0x08u;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), SHIORI_ERR_ARG);
    o.flags = 0x80000000u;
    CHECK_INT(shiori_render(buf, sizeof buf, "x", 1, &o), SHIORI_ERR_ARG);
}

static void input_size_limit(void)
{
    ShioriOptions o = shiori_options_default();
    char *big = (char *)malloc(SHIORI_MAX_INPUT_LEN + 2u);
    int rc;

    CHECK(big != NULL);
    if (big == NULL) {
        return;
    }
    memset(big, 'a', SHIORI_MAX_INPUT_LEN + 2u);
    o.color_level = IRODORI_COLOR_NONE;
    CHECK_INT(shiori_render(NULL, 0, big, SHIORI_MAX_INPUT_LEN + 1u, &o), SHIORI_ERR_TOO_LONG);
    CHECK_INT(shiori_render(NULL, 0, big, (size_t)-1, &o), SHIORI_ERR_TOO_LONG);
    /* exactly at the limit: accepted. One 1 MiB word is split at the width. */
    rc = shiori_render(NULL, 0, big, SHIORI_MAX_INPUT_LEN, &o);
    CHECK(rc > (int)SHIORI_MAX_INPUT_LEN);
    free(big);
}

static void line_count_limit(void)
{
    ShioriOptions o = shiori_options_default();
    char *nl = (char *)malloc((size_t)SHIORI_MAX_LINES + 8u);

    CHECK(nl != NULL);
    if (nl == NULL) {
        return;
    }
    memset(nl, '\n', (size_t)SHIORI_MAX_LINES + 8u);
    /* n newlines make n + 1 lines */
    CHECK_INT(shiori_render(NULL, 0, nl, (size_t)SHIORI_MAX_LINES - 1u, &o), 0);
    CHECK_INT(shiori_render(NULL, 0, nl, (size_t)SHIORI_MAX_LINES, &o), SHIORI_ERR_TOO_LONG);
    CHECK_INT(shiori_render(NULL, 0, nl, (size_t)SHIORI_MAX_LINES + 5u, &o), SHIORI_ERR_TOO_LONG);
    free(nl);
}

static void output_size_limit(void)
{
    /* A heavy style on every one-letter word at width 2: one styled line per
       word, so the output grows far beyond the input and hits the cap. */
    ShioriTheme theme = shiori_theme_plain();
    ShioriOptions o = shiori_options_default();
    size_t n = SHIORI_MAX_INPUT_LEN;
    char *md = (char *)malloc(n);
    size_t i;

    CHECK(md != NULL);
    if (md == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        md[i] = (i % 2u == 0u) ? 'a' : ' ';
    }
    theme.style[SHIORI_EL_TEXT].fg = irodori_color_rgb(255u, 255u, 255u);
    theme.style[SHIORI_EL_TEXT].bg = irodori_color_rgb(255u, 255u, 255u);
    theme.style[SHIORI_EL_TEXT].attrs = (uint16_t)(IRODORI_ATTR_BOLD | IRODORI_ATTR_DIM |
                                                   IRODORI_ATTR_ITALIC | IRODORI_ATTR_UNDERLINE |
                                                   IRODORI_ATTR_REVERSE);
    o.width = 2;
    o.theme = &theme;
    CHECK_INT(shiori_render(NULL, 0, md, n, &o), SHIORI_ERR_TOO_LONG);
    free(md);
}

static void repeated_calls_are_identical(void)
{
    char a[512];
    char b[512];
    ShioriOptions o = shiori_options_default();
    const char *md = "# T\n\nfoo *bar* baz `qux` quux corge grault garply waldo fred plugh xyzzy";
    int i;

    o.width = 17;
    CHECK(shiori_render(a, sizeof a, md, strlen(md), &o) > 0);
    for (i = 0; i < 5; i++) {
        CHECK(shiori_render(b, sizeof b, md, strlen(md), &o) > 0);
        CHECK_STR(a, b);
    }
}

static void failure_leaves_prefilled_dst_empty(void)
{
    char buf[8];
    ShioriOptions o = shiori_options_default();

    memset(buf, 'Z', sizeof buf);
    CHECK_INT(shiori_render(buf, 3, "abcdefgh", 8, &o), SHIORI_ERR_BUFFER);
    CHECK(buf[0] == '\0');
    memset(buf, 'Z', sizeof buf);
    o.width = 1;
    CHECK_INT(shiori_render(buf, sizeof buf, "abc", 3, &o), SHIORI_ERR_ARG);
    CHECK(buf[0] == '\0');
}

static void nul_not_required_and_embedded_nul_is_data(void)
{
    char buf[64];
    ShioriOptions o = shiori_options_default();
    const char md[] = {'a', '\0', 'b'};
    int rc;

    o.color_level = IRODORI_COLOR_NONE;
    rc = shiori_render(buf, sizeof buf, md, sizeof md, &o);
    CHECK_INT(rc, 5); /* a U+FFFD b */
    CHECK_STR(buf, "a\xEF\xBF\xBD" "b");
    CHECK(out_check(buf, (size_t)rc, 80) == NULL);
}

int main(void)
{
    RUN(version_macros_match_cmake);
    RUN(status_values_match_irodori);
    RUN(default_options_values);
    RUN(null_opts_equals_default_options);
    RUN(null_theme_equals_default_theme);
    RUN(size_query_matches_written_length);
    RUN(exact_buffer_succeeds_one_less_fails_all_or_nothing);
    RUN(empty_input_renders_empty_string);
    RUN(null_and_buffer_argument_errors);
    RUN(width_range_is_enforced);
    RUN(color_level_and_flags_are_validated);
    RUN(input_size_limit);
    RUN(line_count_limit);
    RUN(output_size_limit);
    RUN(repeated_calls_are_identical);
    RUN(failure_leaves_prefilled_dst_empty);
    RUN(nul_not_required_and_embedded_nul_is_data);
    return t_finish();
}
