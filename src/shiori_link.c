/*
 * Link syntax helpers: the "(destination "title")" tail of an inline link,
 * autolinks, destination unescaping, the OSC 8 scheme allowlist and the
 * percent-encoding of targets.
 *
 * Every scan here is bounded: a destination or title longer than
 * SHIORI_MAX_URL_LEN, or parentheses nested deeper than SHIORI_MAX_PAREN_DEPTH,
 * make the construct "not a link" (the caller shows its source text), so a
 * failed attempt costs at most a bounded number of bytes and the whole pass
 * stays linear.
 */
#include "shiori_internal.h"

#include <string.h>

static int is_ascii_punct(unsigned char c)
{
    return (c >= 0x21u && c <= 0x2Fu) || (c >= 0x3Au && c <= 0x40u) ||
           (c >= 0x5Bu && c <= 0x60u) || (c >= 0x7Bu && c <= 0x7Eu);
}

static int is_alpha(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int is_alnum(unsigned char c)
{
    return is_alpha(c) || (c >= '0' && c <= '9');
}

static int is_ws(char c)
{
    return c == ' ' || c == '\n';
}

size_t shiori_link_tail(const char *s, size_t n, size_t i, size_t *d_off, size_t *d_len)
{
    size_t p = i + 1u;
    size_t ds;
    size_t de;
    size_t ws;

    while (p < n && is_ws(s[p])) {
        p++;
    }
    if (p < n && s[p] == '<') {
        size_t q = p + 1u;

        ds = q;
        while (q < n && s[q] != '>') {
            if (s[q] == '\n' || s[q] == '<') {
                return 0;
            }
            if (s[q] == '\\' && q + 1u < n && is_ascii_punct((unsigned char)s[q + 1u])) {
                q += 2u;
            } else {
                q++;
            }
            if (q - ds > (size_t)SHIORI_MAX_URL_LEN) {
                return 0;
            }
        }
        if (q >= n) {
            return 0;
        }
        de = q;
        p = q + 1u;
    } else {
        size_t q = p;
        unsigned depth = 0;

        ds = q;
        while (q < n) {
            unsigned char c = (unsigned char)s[q];

            if (c <= 0x20u || c == 0x7Fu) {
                break;
            }
            if (c == '\\' && q + 1u < n && is_ascii_punct((unsigned char)s[q + 1u])) {
                q += 2u;
            } else if (c == '(') {
                depth++;
                if (depth > (unsigned)SHIORI_MAX_PAREN_DEPTH) {
                    return 0;
                }
                q++;
            } else if (c == ')') {
                if (depth == 0u) {
                    break;
                }
                depth--;
                q++;
            } else {
                q++;
            }
            if (q - ds > (size_t)SHIORI_MAX_URL_LEN) {
                return 0;
            }
        }
        if (depth != 0u) {
            return 0;
        }
        de = q;
        p = q;
    }

    ws = p;
    while (p < n && is_ws(s[p])) {
        p++;
    }
    if (p >= n) {
        return 0;
    }
    if (s[p] != ')') {
        char open = s[p];
        char close;
        size_t q;
        size_t ts;

        if (p == ws || (open != '"' && open != '\'' && open != '(')) {
            return 0;
        }
        close = open == '(' ? ')' : open;
        q = p + 1u;
        ts = q;
        while (q < n && s[q] != close) {
            if (open == '(' && s[q] == '(') {
                return 0;
            }
            if (s[q] == '\\' && q + 1u < n && is_ascii_punct((unsigned char)s[q + 1u])) {
                q += 2u;
            } else {
                q++;
            }
            if (q - ts > (size_t)SHIORI_MAX_URL_LEN) {
                return 0;
            }
        }
        if (q >= n) {
            return 0;
        }
        p = q + 1u;
        while (p < n && is_ws(s[p])) {
            p++;
        }
        if (p >= n || s[p] != ')') {
            return 0;
        }
    }
    *d_off = ds;
    *d_len = de - ds;
    return p + 1u;
}

static int email_local_char(unsigned char c)
{
    return is_alnum(c) || (c != 0u && strchr(".!#$%&'*+/=?^_`{|}~-", (int)c) != NULL);
}

size_t shiori_autolink(const char *s, size_t n, size_t i, size_t *c_off, size_t *c_len,
                       int *is_email)
{
    size_t p = i + 1u;
    size_t q;

    if (p >= n) {
        return 0;
    }
    /* absolute URI: scheme (2..32 chars) ':' then anything but space, '<', '>' */
    if (is_alpha((unsigned char)s[p])) {
        q = p + 1u;
        while (q < n && q - p < 32u &&
               (is_alnum((unsigned char)s[q]) || s[q] == '+' || s[q] == '.' || s[q] == '-')) {
            q++;
        }
        if (q - p >= 2u && q < n && s[q] == ':') {
            size_t r = q + 1u;

            while (r < n && r - p <= (size_t)SHIORI_MAX_URL_LEN) {
                unsigned char c = (unsigned char)s[r];

                if (c == '>') {
                    *c_off = p;
                    *c_len = r - p;
                    *is_email = 0;
                    return r + 1u;
                }
                if (c <= 0x20u || c == 0x7Fu || c == '<') {
                    break;
                }
                r++;
            }
            return 0;
        }
    }
    /* e-mail address */
    q = p;
    while (q < n && q - p <= (size_t)SHIORI_MAX_URL_LEN && email_local_char((unsigned char)s[q])) {
        q++;
    }
    if (q > p && q < n && s[q] == '@') {
        size_t r = q + 1u;

        for (;;) {
            size_t ls = r;

            if (r >= n || !is_alnum((unsigned char)s[r])) {
                return 0;
            }
            r++;
            while (r < n && (is_alnum((unsigned char)s[r]) || s[r] == '-')) {
                r++;
            }
            if (r - ls > 63u || s[r - 1u] == '-') {
                return 0;
            }
            if (r < n && s[r] == '.') {
                r++;
                continue;
            }
            break;
        }
        if (r < n && s[r] == '>') {
            *c_off = p;
            *c_len = r - p;
            *is_email = 1;
            return r + 1u;
        }
    }
    return 0;
}

int shiori_link_unescape(ShioriBuf *b, const char *d, size_t n)
{
    size_t i = 0;

    while (i < n) {
        int rc;

        if (d[i] == '\\' && i + 1u < n && is_ascii_punct((unsigned char)d[i + 1u])) {
            i++;
        }
        rc = shiori_buf_putc(b, d[i]);
        if (rc < 0) {
            return rc;
        }
        i++;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* OSC 8 targets                                                       */
/* ------------------------------------------------------------------ */

static int ci_prefix(const char *s, size_t n, const char *prefix)
{
    size_t k = strlen(prefix);
    size_t i;

    if (n <= k) { /* something must follow the prefix */
        return 0;
    }
    for (i = 0; i < k; i++) {
        char c = s[i];

        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c != prefix[i]) {
            return 0;
        }
    }
    return 1;
}

static int is_hex(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* 1 when url[i] is copied as it is, 0 when it is written as %XX. */
static int raw_byte(const unsigned char *u, size_t n, size_t i)
{
    unsigned char c = u[i];

    if (c < 0x21u || c > 0x7Eu) {
        return 0;
    }
    if (c == '"' || c == '<' || c == '>' || c == '\\' || c == '^' || c == '`' || c == '{' ||
        c == '|' || c == '}') {
        return 0;
    }
    if (c == '%') {
        return i + 2u < n && is_hex(u[i + 1u]) && is_hex(u[i + 2u]);
    }
    return 1;
}

size_t shiori_url_encoded_len(const char *url, size_t n)
{
    const unsigned char *u = (const unsigned char *)url;
    size_t total = 0;
    size_t i;

    if (!(ci_prefix(url, n, "http://") || ci_prefix(url, n, "https://") ||
          ci_prefix(url, n, "mailto:"))) {
        return 0;
    }
    if (n > (size_t)SHIORI_MAX_URL_LEN) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        total += raw_byte(u, n, i) ? 1u : 3u;
        if (total > (size_t)SHIORI_MAX_URL_LEN) {
            return 0;
        }
    }
    return total;
}

int shiori_url_encode(ShioriBuf *b, const char *url, size_t n)
{
    static const char hex[] = "0123456789ABCDEF";
    const unsigned char *u = (const unsigned char *)url;
    size_t i;

    for (i = 0; i < n; i++) {
        int rc;

        if (raw_byte(u, n, i)) {
            rc = shiori_buf_putc(b, (char)u[i]);
        } else {
            char t[3];

            t[0] = '%';
            t[1] = hex[u[i] >> 4];
            t[2] = hex[u[i] & 0x0Fu];
            rc = shiori_buf_append(b, t, 3u);
        }
        if (rc < 0) {
            return rc;
        }
    }
    return 0;
}
