/* Tiny self-written test helper (no external framework). Each test file is one
   executable; it defines `static void` test cases, runs them with RUN(...) and
   ends with `return t_finish();`. A test case is one named function. */
#ifndef SHIORI_TEST_UTIL_H
#define SHIORI_TEST_UTIL_H

#include "shiori/shiori.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int t_checks = 0;
static int t_failures = 0;
static int t_cases = 0;
static const char *t_case = "";

#define T_FAIL(...)                                                              \
    do {                                                                         \
        t_failures++;                                                            \
        fprintf(stderr, "FAIL [%s] %s:%d: ", t_case, __FILE__, __LINE__);        \
        fprintf(stderr, __VA_ARGS__);                                            \
        fputc('\n', stderr);                                                     \
    } while (0)

#define RUN(fn)                                                                  \
    do {                                                                         \
        t_case = #fn;                                                            \
        t_cases++;                                                               \
        fn();                                                                    \
    } while (0)

#define CHECK(cond)                                                              \
    do {                                                                         \
        t_checks++;                                                              \
        if (!(cond)) {                                                           \
            T_FAIL("check failed: %s", #cond);                                   \
        }                                                                        \
    } while (0)

#define CHECK_INT(actual, expected)                                              \
    do {                                                                         \
        long t_a_ = (long)(actual);                                              \
        long t_e_ = (long)(expected);                                            \
        t_checks++;                                                              \
        if (t_a_ != t_e_) {                                                      \
            T_FAIL("%s: got %ld, expected %ld", #actual, t_a_, t_e_);            \
        }                                                                        \
    } while (0)

/* Copy s with non-printables escaped (ESC as \e, newline as \n). */
static inline void t_escape(const char *s, char *out, size_t out_sz)
{
    size_t n = 0;

    for (; *s != '\0' && n + 6u < out_sz; s++) {
        unsigned char c = (unsigned char)*s;

        if (c == 0x1Bu) {
            out[n++] = '\\';
            out[n++] = 'e';
        } else if (c == '\n') {
            out[n++] = '\\';
            out[n++] = 'n';
        } else if (c >= 0x20u && c < 0x7Fu) {
            out[n++] = (char)c;
        } else {
            n += (size_t)snprintf(out + n, out_sz - n, "\\x%02X", (unsigned)c);
        }
    }
    out[n] = '\0';
}

#define CHECK_STR(actual, expected)                                              \
    do {                                                                         \
        const char *t_a_ = (actual);                                             \
        const char *t_e_ = (expected);                                           \
        t_checks++;                                                              \
        if (strcmp(t_a_, t_e_) != 0) {                                           \
            char t_ea_[512];                                                     \
            char t_ee_[512];                                                     \
            t_escape(t_a_, t_ea_, sizeof t_ea_);                                 \
            t_escape(t_e_, t_ee_, sizeof t_ee_);                                 \
            T_FAIL("%s:\n  got      \"%s\"\n  expected \"%s\"", #actual, t_ea_,  \
                   t_ee_);                                                       \
        }                                                                        \
    } while (0)

static inline int t_finish(void)
{
    if (t_failures != 0) {
        fprintf(stderr, "%d of %d checks FAILED (%d cases)\n", t_failures, t_checks, t_cases);
        return 1;
    }
    printf("%d cases, %d checks passed\n", t_cases, t_checks);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Rendering helpers                                                   */
/* ------------------------------------------------------------------ */

#define T_BUF_SIZE ((size_t)(1u << 16))

static char t_buf[T_BUF_SIZE];

/* Render `md` (NUL-terminated) with the default theme. Returns t_buf, or the
   text "<ERR n>" when shiori_render fails. */
static inline const char *t_render_level(const char *md, int width, irodori_color_level level)
{
    ShioriOptions o = shiori_options_default();
    int rc;

    o.width = width;
    o.color_level = level;
    rc = shiori_render(t_buf, sizeof t_buf, md, strlen(md), &o);
    if (rc < 0) {
        snprintf(t_buf, sizeof t_buf, "<ERR %d>", rc);
    }
    return t_buf;
}

/* Plain text rendering (no color): structure only. */
static inline const char *R(const char *md, int width)
{
    return t_render_level(md, width, IRODORI_COLOR_NONE);
}

/* A theme whose styles are one SGR parameter each, so tests can read them:
   emphasis = 3, strong = 1, code span = 2, H1 = 4 (underline), others plain. */
static inline ShioriTheme t_marker_theme(void)
{
    ShioriTheme t = shiori_theme_plain();

    t.style[SHIORI_EL_EMPHASIS].attrs = IRODORI_ATTR_ITALIC;
    t.style[SHIORI_EL_STRONG].attrs = IRODORI_ATTR_BOLD;
    t.style[SHIORI_EL_CODE_SPAN].attrs = IRODORI_ATTR_DIM;
    t.style[SHIORI_EL_H1].attrs = IRODORI_ATTR_UNDERLINE;
    return t;
}

/* Render with the marker theme at 16 colors and rewrite every SGR sequence as
   "[params]" (ESC[0m as "[/]"), e.g. "[3]a[/]" is italic a. */
static inline const char *RT(const char *md, int width, const ShioriTheme *theme_in,
                             uint32_t flags)
{
    static char marked[T_BUF_SIZE];
    ShioriTheme theme = *theme_in;
    ShioriOptions o = shiori_options_default();
    size_t i;
    size_t n = 0;
    int rc;

    o.width = width;
    o.theme = &theme;
    o.color_level = IRODORI_COLOR_16;
    o.flags = flags;
    rc = shiori_render(t_buf, sizeof t_buf, md, strlen(md), &o);
    if (rc < 0) {
        snprintf(marked, sizeof marked, "<ERR %d>", rc);
        return marked;
    }
    for (i = 0; t_buf[i] != '\0' && n + 8u < sizeof marked; i++) {
        if (t_buf[i] == '\x1b' && t_buf[i + 1u] == '[') {
            size_t j = i + 2u;

            marked[n++] = '[';
            if (t_buf[j] == '0' && t_buf[j + 1u] == 'm') {
                marked[n++] = '/';
                j++;
            } else {
                while (t_buf[j] != 'm' && t_buf[j] != '\0' && n + 8u < sizeof marked) {
                    marked[n++] = t_buf[j++];
                }
            }
            marked[n++] = ']';
            i = j; /* at the 'm' */
        } else {
            marked[n++] = t_buf[i];
        }
    }
    marked[n] = '\0';
    return marked;
}

static inline const char *RM(const char *md, int width)
{
    ShioriTheme theme = t_marker_theme();

    return RT(md, width, &theme, 0u);
}

/* Render at the given color level with flags (default theme). */
static inline const char *RF(const char *md, int width, irodori_color_level level, uint32_t flags)
{
    ShioriOptions o = shiori_options_default();
    int rc;

    o.width = width;
    o.color_level = level;
    o.flags = flags;
    rc = shiori_render(t_buf, sizeof t_buf, md, strlen(md), &o);
    if (rc < 0) {
        snprintf(t_buf, sizeof t_buf, "<ERR %d>", rc);
    }
    return t_buf;
}

#endif /* SHIORI_TEST_UTIL_H */
