/*
 * Sanitizer: the first pass over untrusted Markdown. After it, the text is
 * valid UTF-8 and holds no control character other than the '\n' line
 * separators, so nothing the later passes copy can become a terminal escape
 * sequence, and Irodori's width measuring sees no escape to skip.
 *
 * Rules (also in docs/contract.md):
 *   - invalid UTF-8 (overlong, surrogate, > U+10FFFF, truncated, stray
 *     continuation or 8-bit control byte): each offending byte -> U+FFFD
 *   - CR LF and lone CR -> LF
 *   - TAB -> spaces up to the next multiple of 4 (columns counted in code points)
 *   - other C0 controls (incl. NUL, ESC), DEL, C1 controls U+0080..U+009F -> U+FFFD
 *   - bidi controls U+061C U+200E U+200F U+202A..U+202E U+2066..U+2069 -> removed
 *   - U+2028 / U+2029 -> space; a BOM (U+FEFF) at offset 0 -> removed
 *   - everything else (including other format characters) is kept
 */
#include "shiori_internal.h"

#include <string.h>

#define SHIORI_TAB_WIDTH 4u

size_t shiori_utf8_decode(const unsigned char *s, size_t n, uint32_t *cp)
{
    unsigned char b0 = s[0];

    *cp = 0xFFFDu;
    if (b0 < 0x80u) {
        *cp = b0;
        return 1u;
    }
    if (b0 >= 0xC2u && b0 <= 0xDFu) {
        if (n >= 2u && (s[1] & 0xC0u) == 0x80u) {
            *cp = ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
            return 2u;
        }
        return 0u;
    }
    if (b0 >= 0xE0u && b0 <= 0xEFu) {
        unsigned char lo = 0x80u;
        unsigned char hi = 0xBFu;

        if (b0 == 0xE0u) {
            lo = 0xA0u; /* no overlong forms */
        } else if (b0 == 0xEDu) {
            hi = 0x9Fu; /* no surrogates */
        }
        if (n >= 3u && s[1] >= lo && s[1] <= hi && (s[2] & 0xC0u) == 0x80u) {
            *cp = ((uint32_t)(b0 & 0x0Fu) << 12) | ((uint32_t)(s[1] & 0x3Fu) << 6) |
                  (uint32_t)(s[2] & 0x3Fu);
            return 3u;
        }
        return 0u;
    }
    if (b0 >= 0xF0u && b0 <= 0xF4u) {
        unsigned char lo = 0x80u;
        unsigned char hi = 0xBFu;

        if (b0 == 0xF0u) {
            lo = 0x90u; /* no overlong forms */
        } else if (b0 == 0xF4u) {
            hi = 0x8Fu; /* nothing above U+10FFFF */
        }
        if (n >= 4u && s[1] >= lo && s[1] <= hi && (s[2] & 0xC0u) == 0x80u &&
            (s[3] & 0xC0u) == 0x80u) {
            *cp = ((uint32_t)(b0 & 0x07u) << 18) | ((uint32_t)(s[1] & 0x3Fu) << 12) |
                  ((uint32_t)(s[2] & 0x3Fu) << 6) | (uint32_t)(s[3] & 0x3Fu);
            return 4u;
        }
        return 0u;
    }
    return 0u;
}

typedef struct {
    uint32_t lo;
    uint32_t hi;
} cp_range;

static int in_ranges(uint32_t cp, const cp_range *r, size_t n)
{
    size_t lo = 0;
    size_t hi = n;

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u;

        if (cp < r[mid].lo) {
            hi = mid;
        } else if (cp > r[mid].hi) {
            lo = mid + 1u;
        } else {
            return 1;
        }
    }
    return 0;
}

int shiori_cp_is_space(uint32_t cp)
{
    static const cp_range spaces[] = {
        {0x0009u, 0x000Du}, {0x0020u, 0x0020u}, {0x00A0u, 0x00A0u}, {0x1680u, 0x1680u},
        {0x2000u, 0x200Au}, {0x202Fu, 0x202Fu}, {0x205Fu, 0x205Fu}, {0x3000u, 0x3000u},
    };

    return in_ranges(cp, spaces, sizeof spaces / sizeof spaces[0]);
}

int shiori_cp_is_punct(uint32_t cp)
{
    /* Sorted, non-overlapping. ASCII punctuation plus a compact approximation
       of the Unicode P and S categories (the blocks that matter in prose). */
    static const cp_range punct[] = {
        {0x0021u, 0x002Fu}, {0x003Au, 0x0040u}, {0x005Bu, 0x0060u}, {0x007Bu, 0x007Eu},
        {0x00A1u, 0x00A9u}, {0x00ABu, 0x00ACu}, {0x00AEu, 0x00B1u}, {0x00B4u, 0x00B4u},
        {0x00B6u, 0x00B8u}, {0x00BBu, 0x00BBu}, {0x00BFu, 0x00BFu}, {0x00D7u, 0x00D7u},
        {0x00F7u, 0x00F7u}, {0x02C2u, 0x02C5u}, {0x02D2u, 0x02DFu}, {0x02E5u, 0x02EBu},
        {0x2010u, 0x2027u}, {0x2030u, 0x205Eu}, {0x20A0u, 0x20C0u}, {0x2190u, 0x23FFu},
        {0x2500u, 0x2775u}, {0x2794u, 0x2BFFu}, {0x2E00u, 0x2E5Du}, {0x3001u, 0x3003u},
        {0x3008u, 0x3020u}, {0x3030u, 0x3030u}, {0x303Du, 0x303Du}, {0x30FBu, 0x30FBu},
        {0xFE10u, 0xFE19u}, {0xFE30u, 0xFE52u}, {0xFE54u, 0xFE66u}, {0xFE68u, 0xFE6Bu},
        {0xFF01u, 0xFF0Fu}, {0xFF1Au, 0xFF20u}, {0xFF3Bu, 0xFF40u}, {0xFF5Bu, 0xFF65u},
        {0xFFE0u, 0xFFEEu}, {0x1F000u, 0x1FAFFu},
    };

    return in_ranges(cp, punct, sizeof punct / sizeof punct[0]);
}

static int is_bidi_control(uint32_t cp)
{
    return cp == 0x061Cu || cp == 0x200Eu || cp == 0x200Fu || (cp >= 0x202Au && cp <= 0x202Eu) ||
           (cp >= 0x2066u && cp <= 0x2069u);
}

static size_t put_replacement(char *o)
{
    o[0] = (char)0xEF;
    o[1] = (char)0xBF;
    o[2] = (char)0xBD;
    return 3u;
}

int shiori_sanitize(const char *md, size_t len, char **out, size_t *out_len)
{
    const unsigned char *s = (const unsigned char *)md;
    char *o;
    size_t n = 0;
    size_t i = 0;
    size_t col = 0;
    size_t lines = 1;

    *out = NULL;
    *out_len = 0;
    if (md == NULL && len != 0u) {
        return SHIORI_ERR_ARG;
    }
    if (len > SHIORI_MAX_INPUT_LEN) {
        return SHIORI_ERR_TOO_LONG;
    }
    /* Worst case growth is 4x (TAB -> 4 spaces); +1 for the NUL. */
    o = (char *)shiori_mem_alloc(len * 4u + 1u);
    if (o == NULL) {
        return SHIORI_ERR_NOMEM;
    }

    while (i < len) {
        unsigned char c = s[i];

        if (c < 0x80u) {
            i++;
            if (c == '\n' || c == '\r') {
                if (c == '\r' && i < len && s[i] == '\n') {
                    i++;
                }
                o[n++] = '\n';
                col = 0;
                lines++;
                if (lines > (size_t)SHIORI_MAX_LINES) {
                    shiori_mem_free(o);
                    return SHIORI_ERR_TOO_LONG;
                }
            } else if (c == '\t') {
                size_t k = SHIORI_TAB_WIDTH - (col % SHIORI_TAB_WIDTH);

                memset(o + n, ' ', k);
                n += k;
                col += k;
            } else if (c < 0x20u || c == 0x7Fu) {
                n += put_replacement(o + n);
                col++;
            } else {
                o[n++] = (char)c;
                col++;
            }
        } else {
            uint32_t cp;
            size_t k = shiori_utf8_decode(s + i, len - i, &cp);

            if (k == 0u) {
                n += put_replacement(o + n);
                col++;
                i++;
                continue;
            }
            i += k;
            if (cp >= 0x80u && cp <= 0x9Fu) {
                n += put_replacement(o + n);
                col++;
            } else if (is_bidi_control(cp) || (cp == 0xFEFFu && i == k)) {
                /* removed: no output, no column */
            } else if (cp == 0x2028u || cp == 0x2029u) {
                o[n++] = ' ';
                col++;
            } else {
                memcpy(o + n, s + (i - k), k);
                n += k;
                col++;
            }
        }
    }
    o[n] = '\0';
    *out = o;
    *out_len = n;
    return 0;
}
