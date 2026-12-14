/* Output validator shared by the tests: "only these escapes appear".
 *
 * out_check() accepts exactly what Shiori is allowed to emit and nothing else:
 *   - valid UTF-8 with no C0 control (except '\n' between lines), no DEL, no C1
 *     code point and no bidi control;
 *   - the only escape sequences are SGR: ESC '[' digits and ';' 'm';
 *   - every line is self-contained: its SGR state is closed (ESC[0m) before the
 *     line ends;
 *   - every line is at most `width` columns wide (irodori_width).
 * Returns NULL when the output is acceptable, otherwise a short reason.
 */
#ifndef SHIORI_CHECK_OUTPUT_H
#define SHIORI_CHECK_OUTPUT_H

#include "irodori/irodori.h"
#include "shiori_internal.h"

#include <stddef.h>

static inline const char *out_check(const char *s, size_t n, int width)
{
    size_t i = 0;
    size_t line_start = 0;
    int open = 0;

    while (i <= n) {
        unsigned char c = i < n ? (unsigned char)s[i] : (unsigned char)'\n';
        int at_end = (i == n);

        if (c == '\n') {
            int w;

            if (open) {
                return "line ends with an open style";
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

#endif /* SHIORI_CHECK_OUTPUT_H */
