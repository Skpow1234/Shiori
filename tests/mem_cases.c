/* Allocation failures: the three functions of src/shiori_mem.c are replaced
   (the linker never pulls that archive member in, because this executable
   already defines the symbols) by counting versions that can fail the n-th
   allocation. Every failure must come back as SHIORI_ERR_NOMEM with nothing
   leaked and dst left empty. */
#include "test_util.h"

#include "shiori_internal.h"

static long g_calls = 0;
static long g_fail_at = 0; /* 0 = never fail */
static long g_live = 0;

void *shiori_mem_alloc(size_t n)
{
    void *p;

    g_calls++;
    if (g_fail_at != 0 && g_calls == g_fail_at) {
        return NULL;
    }
    p = malloc(n == 0u ? 1u : n);
    if (p != NULL) {
        g_live++;
    }
    return p;
}

void *shiori_mem_realloc(void *p, size_t n)
{
    void *q;

    g_calls++;
    if (g_fail_at != 0 && g_calls == g_fail_at) {
        return NULL; /* the original block stays valid, as with realloc */
    }
    q = realloc(p, n == 0u ? 1u : n);
    if (q != NULL && p == NULL) {
        g_live++;
    }
    return q;
}

void shiori_mem_free(void *p)
{
    if (p != NULL) {
        g_live--;
        free(p);
    }
}

static void reset(long fail_at)
{
    g_calls = 0;
    g_fail_at = fail_at;
    g_live = 0;
}

/* Render `md`; return the number of allocation calls of a clean run and check
   that failing each one of them in turn gives NOMEM without leaks. */
static void every_allocation_failure_with_flags(const char *md, int width, uint32_t flags)
{
    ShioriOptions o = shiori_options_default();
    char buf[8192];
    long total;
    long k;
    int rc;

    o.width = width;
    o.flags = flags;
    reset(0);
    rc = shiori_render(buf, sizeof buf, md, strlen(md), &o);
    CHECK(rc > 0);
    CHECK_INT(g_live, 0);
    total = g_calls;
    CHECK(total > 3);

    for (k = 1; k <= total; k++) {
        memset(buf, 'x', sizeof buf);
        reset(k);
        rc = shiori_render(buf, sizeof buf, md, strlen(md), &o);
        if (rc != SHIORI_ERR_NOMEM) {
            T_FAIL("failing allocation %ld of %ld gave %d", k, total, rc);
        }
        CHECK(buf[0] == '\0');
        if (g_live != 0) {
            T_FAIL("allocation %ld of %ld leaked %ld block(s)", k, total, g_live);
        }
        t_checks++;
    }
    reset(0);
}

static void every_allocation_failure_is_reported(const char *md, int width)
{
    every_allocation_failure_with_flags(md, width, 0u);
}

/* The same for shiori_doc_open: NOMEM, *out == NULL, nothing leaked; and a
   document that opened is freed completely by shiori_doc_close. */
static void every_doc_allocation_failure_is_reported(const char *md, int width, uint32_t flags)
{
    ShioriOptions o = shiori_options_default();
    ShioriDoc *d = NULL;
    long total;
    long k;
    int rc;

    o.width = width;
    o.flags = flags;
    reset(0);
    rc = shiori_doc_open(&d, md, strlen(md), &o);
    CHECK_INT(rc, 0);
    CHECK(d != NULL);
    CHECK(g_live > 0);
    shiori_doc_close(d);
    CHECK_INT(g_live, 0);
    total = g_calls;
    CHECK(total > 3);
    for (k = 1; k <= total; k++) {
        d = (ShioriDoc *)1;
        reset(k);
        rc = shiori_doc_open(&d, md, strlen(md), &o);
        if (rc != SHIORI_ERR_NOMEM) {
            T_FAIL("failing allocation %ld of %ld gave %d", k, total, rc);
        }
        CHECK(d == NULL);
        if (g_live != 0) {
            T_FAIL("allocation %ld of %ld leaked %ld block(s)", k, total, g_live);
        }
        t_checks++;
    }
    reset(0);
}

static void headings_emphasis_and_wrapping(void)
{
    every_allocation_failure_is_reported(
        "# Title here\n\nSome *emph* and `code` text that wraps over lines.\n\nsecond **para**", 12);
}

static void long_word_split_uses_scratch_buffers(void)
{
    every_allocation_failure_is_reported("abcdefghijklmnopqrstuvwxyz **abcdefghijklmnopqrstuvwxyz**",
                                         5);
}

static void many_tokens_grow_the_token_array(void)
{
    char md[2048];
    size_t n = 0;
    int i;

    for (i = 0; i < 150 && n + 8u < sizeof md; i++) {
        memcpy(md + n, "*a* b ", 6);
        n += 6;
    }
    md[n] = '\0';
    every_allocation_failure_is_reported(md, 40);
}

static void lists_quotes_code_and_rules(void)
{
    every_allocation_failure_is_reported(
        "- a\n  - b *c*\n\n1. x\n2. y\n\n> q\n> > r\n\n```c\ncode line\n```\n\n    ind\n\n---\n", 14);
}

static void links_images_and_flags(void)
{
    const char *md = "[a *b*](http://x/y) ![i](p) <https://z> <u@h.c> [d](<q r>) text text text";

    every_allocation_failure_is_reported(md, 12);
    every_allocation_failure_with_flags(md, 12, SHIORI_OSC8);
    every_allocation_failure_with_flags(md, 12, SHIORI_LINK_LIST);
    every_allocation_failure_with_flags(md, 12, SHIORI_OSC8 | SHIORI_LINK_LIST);
}

static void many_blocks_and_links_grow_the_arrays(void)
{
    char md[4096];
    size_t n = 0;
    int i;

    for (i = 0; i < 60 && n + 40u < sizeof md; i++) {
        n += (size_t)sprintf(md + n, "- [l%d](http://x/%d)\n\n> q\n\n", i, i);
    }
    every_allocation_failure_is_reported(md, 30);
}

static void doc_open_survives_every_allocation_failure(void)
{
    every_doc_allocation_failure_is_reported(
        "# Head *one*\n\npara [a](http://x) and <https://y> text\n\n- item\n\n> ## Quoted [q](r)\n",
        16, 0u);
    every_doc_allocation_failure_is_reported("[a](http://x) b", 20, SHIORI_OSC8 | SHIORI_LINK_LIST);
    every_doc_allocation_failure_is_reported("", 20, 0u);
}

static void failing_size_query_reports_nomem_too(void)
{
    ShioriOptions o = shiori_options_default();
    long total;
    long k;

    reset(0);
    CHECK(shiori_render(NULL, 0, "# a *b*\n\nc", 10u, &o) > 0);
    total = g_calls;
    for (k = 1; k <= total; k++) {
        reset(k);
        CHECK_INT(shiori_render(NULL, 0, "# a *b*\n\nc", 10u, &o), SHIORI_ERR_NOMEM);
        CHECK_INT(g_live, 0);
    }
    reset(0);
}

static void argument_errors_allocate_nothing(void)
{
    ShioriOptions o = shiori_options_default();
    char buf[16];

    reset(0);
    CHECK_INT(shiori_render(NULL, 5, "a", 1u, &o), SHIORI_ERR_ARG);
    CHECK_INT(shiori_render(buf, 0, "a", 1u, &o), SHIORI_ERR_BUFFER);
    CHECK_INT(shiori_render(buf, sizeof buf, NULL, 1u, &o), SHIORI_ERR_ARG);
    o.width = 1;
    CHECK_INT(shiori_render(buf, sizeof buf, "a", 1u, &o), SHIORI_ERR_ARG);
    o.width = 80;
    o.flags = 4u;
    CHECK_INT(shiori_render(buf, sizeof buf, "a", 1u, &o), SHIORI_ERR_ARG);
    o.flags = 0u;
    CHECK_INT(shiori_render(buf, sizeof buf, "a", SHIORI_MAX_INPUT_LEN + 1u, &o),
              SHIORI_ERR_TOO_LONG);
    CHECK_INT(g_calls, 0); /* validated before any allocation */
}

static void limit_errors_free_everything(void)
{
    ShioriOptions o = shiori_options_default();
    char *nl = (char *)malloc((size_t)SHIORI_MAX_LINES + 4u);

    CHECK(nl != NULL);
    if (nl == NULL) {
        return;
    }
    memset(nl, '\n', (size_t)SHIORI_MAX_LINES + 4u);
    reset(0);
    CHECK_INT(shiori_render(NULL, 0, nl, (size_t)SHIORI_MAX_LINES + 1u, &o), SHIORI_ERR_TOO_LONG);
    CHECK_INT(g_live, 0);
    CHECK(g_calls > 0);
    free(nl);
}

static void buffer_errors_free_everything(void)
{
    ShioriOptions o = shiori_options_default();
    char small[2];

    reset(0);
    CHECK_INT(shiori_render(small, sizeof small, "# long enough heading", 21u, &o),
              SHIORI_ERR_BUFFER);
    CHECK_INT(g_live, 0);
    CHECK(small[0] == '\0');
}

int main(void)
{
    RUN(headings_emphasis_and_wrapping);
    RUN(long_word_split_uses_scratch_buffers);
    RUN(many_tokens_grow_the_token_array);
    RUN(lists_quotes_code_and_rules);
    RUN(links_images_and_flags);
    RUN(many_blocks_and_links_grow_the_arrays);
    RUN(doc_open_survives_every_allocation_failure);
    RUN(failing_size_query_reports_nomem_too);
    RUN(argument_errors_allocate_nothing);
    RUN(limit_errors_free_everything);
    RUN(buffer_errors_free_everything);
    return t_finish();
}
