/*
 * Growable byte buffer with a hard length limit. Used for the sanitized text,
 * the paragraph being parsed, the word / run being laid out and the output.
 */
#include "shiori_internal.h"

#include <string.h>

void shiori_buf_init(ShioriBuf *b, size_t limit)
{
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->limit = limit;
}

void shiori_buf_free(ShioriBuf *b)
{
    shiori_mem_free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

int shiori_buf_reserve(ShioriBuf *b, size_t extra)
{
    size_t need;
    size_t new_cap;
    char *p;

    if (b->len > b->limit || extra > b->limit - b->len) {
        return SHIORI_ERR_TOO_LONG;
    }
    need = b->len + extra + 1u; /* limit is far below SIZE_MAX, no overflow */
    if (b->data != NULL && need <= b->cap) {
        return 0;
    }
    new_cap = b->cap == 0u ? 256u : b->cap;
    while (new_cap < need) {
        new_cap *= 2u;
    }
    if (new_cap > b->limit + 1u) {
        new_cap = b->limit + 1u;
    }
    if (new_cap < need) {
        new_cap = need;
    }
    p = (char *)shiori_mem_realloc(b->data, new_cap);
    if (p == NULL) {
        return SHIORI_ERR_NOMEM;
    }
    b->data = p;
    b->cap = new_cap;
    b->data[b->len] = '\0';
    return 0;
}

int shiori_buf_append(ShioriBuf *b, const char *s, size_t n)
{
    int rc = shiori_buf_reserve(b, n);

    if (rc < 0) {
        return rc;
    }
    if (n > 0u) {
        memcpy(b->data + b->len, s, n);
    }
    b->len += n;
    b->data[b->len] = '\0';
    return 0;
}

int shiori_buf_putc(ShioriBuf *b, char c)
{
    return shiori_buf_append(b, &c, 1u);
}
