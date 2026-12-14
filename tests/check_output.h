/* Output validator shared by the tests: "only these escapes appear".
 *
 * out_check() accepts exactly what Shiori is allowed to emit and nothing else:
 *   - valid UTF-8 with no C0 control (except '\n' between lines), no DEL, no C1
 *     code point and no bidi control;
 *   - the only escape sequences are SGR: ESC '[' digits and ';' 'm';
 *   - every line is self-contained: its SGR state is closed (ESC[0m) before the
 *     line ends;
 *   - every line is at most `width` columns wide (irodori_width).
 *
 * out_check_osc() additionally accepts OSC 8 hyperlinks, and only these:
 *   ESC ] 8 ; ; URL ESC \ (open) and ESC ] 8 ; ; ESC \ (close), where URL is
 *   printable ASCII without space, starts with http://, https:// or mailto:
 *   (any case) and is at most SHIORI_MAX_URL_LEN bytes; links do not nest and
 *   are closed before the end of their line.
 * Returns NULL when the output is acceptable, otherwise a short reason.
 */
#ifndef SHIORI_CHECK_OUTPUT_H
#define SHIORI_CHECK_OUTPUT_H

#include "irodori/irodori.h"
#include "shiori_internal.h"

#include <stddef.h>

static inline int out_prefix_ci(const char *s, size_t n, const char *prefix)
{
    size_t k = 0;

    for (; prefix[k] != '\0'; k++) {
        char c;

        if (k >= n) {
            return 0;
        }
        c = s[k];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c != prefix[k]) {
            return 0;
        }
    }
    return 1;
}

/* s[i] is ESC, s[i + 1] is ']'. Returns the index after the sequence, or 0
   with *why set. *osc_open is updated. */
static inline size_t out_check_osc_seq(const char *s, size_t n, size_t i, int *osc_open,
                                       const char **why)
{
    size_t j = i + 2u;
    size_t u;

    if (j + 3u > n || s[j] != '8' || s[j + 1u] != ';' || s[j + 2u] != ';') {
        *why = "OSC that is not OSC 8";
        return 0;
    }
    j += 3u;
    u = j;
    while (j < n && s[j] != 0x1B) {
        unsigned char c = (unsigned char)s[j];

        if (c < 0x21u || c > 0x7Eu) {
            *why = "non-printable byte in an OSC 8 target";
            return 0;
        }
        j++;
    }
    if (j + 1u >= n || s[j] != 0x1B || s[j + 1u] != '\\') {
        *why = "OSC 8 without ST";
        return 0;
    }
    if (j == u) {
        if (!*osc_open) {
            *why = "OSC 8 close without open";
            return 0;
        }
        *osc_open = 0;
    } else {
        if (*osc_open) {
            *why = "nested OSC 8";
            return 0;
        }
        if (j - u > (size_t)SHIORI_MAX_URL_LEN) {
            *why = "OSC 8 target too long";
            return 0;
        }
        if (!out_prefix_ci(s + u, j - u, "http://") && !out_prefix_ci(s + u, j - u, "https://") &&
            !out_prefix_ci(s + u, j - u, "mailto:")) {
            *why = "OSC 8 target with a scheme that is not allowed";
            return 0;
        }
        *osc_open = 1;
    }
    return j + 2u;
}

static inline const char *out_check_osc(const char *s, size_t n, int width, int allow_osc)
{
    size_t i = 0;
    size_t line_start = 0;
    int open = 0;
    int osc_open = 0;

    while (i <= n) {
        unsigned char c = i < n ? (unsigned char)s[i] : (unsigned char)'\n';
        int at_end = (i == n);

        if (c == '\n') {
            int w;

            if (open) {
                return "line ends with an open style";
            }
            if (osc_open) {
                return "line ends with an open hyperlink";
            }
            w = irodori_width(s + line_start, i - line_start);
            if (w < 0) {
                return "irodori_width failed";
            }
            if (width > 0 && w > width) {
                return "line wider than width";
            }
            line_start = i + 1u;
            i++;
            if (at_end) {
                break;
            }
            continue;
        }
        if (c == 0x1Bu) {
            size_t j = i + 1u;
            size_t params_start;
            int is_reset;

            if (allow_osc && j < n && s[j] == ']') {
                const char *why = NULL;
                size_t next = out_check_osc_seq(s, n, i, &osc_open, &why);

                if (next == 0u) {
                    return why;
                }
                i = next;
                continue;
            }
            if (j >= n || s[j] != '[') {
                return "escape that is not CSI";
            }
            j++;
            params_start = j;
            while (j < n && ((s[j] >= '0' && s[j] <= '9') || s[j] == ';')) {
                j++;
            }
            if (j >= n || s[j] != 'm') {
                return "CSI that is not SGR";
            }
            is_reset = (j - params_start == 1u && s[params_start] == '0');
            open = is_reset ? 0 : 1;
            i = j + 1u;
            continue;
        }
        if (c < 0x20u || c == 0x7Fu) {
            return "control character";
        }
        if (c >= 0x80u) {
            uint32_t cp;
            size_t k = shiori_utf8_decode((const unsigned char *)s + i, n - i, &cp);

            if (k == 0u) {
                return "invalid UTF-8";
            }
            if ((cp >= 0x80u && cp <= 0x9Fu) || cp == 0x061Cu || cp == 0x200Eu ||
                cp == 0x200Fu || (cp >= 0x202Au && cp <= 0x202Eu) ||
                (cp >= 0x2066u && cp <= 0x2069u) || cp == 0x2028u || cp == 0x2029u) {
                return "C1 / bidi / separator code point";
            }
            i += k;
            continue;
        }
        i++;
    }
    return NULL;
}

static inline const char *out_check(const char *s, size_t n, int width)
{
    return out_check_osc(s, n, width, 0);
}

#endif /* SHIORI_CHECK_OUTPUT_H */
