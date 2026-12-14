/*
 * The only allocation seam of the library. Every working buffer goes through
 * these three functions, so a test can replace them (by defining the same
 * three symbols in the test executable) to inject allocation failures.
 */
#include "shiori_internal.h"

#include <stdlib.h>

void *shiori_mem_alloc(size_t n)
{
    return malloc(n == 0u ? 1u : n);
}

void *shiori_mem_realloc(void *p, size_t n)
{
    return realloc(p, n == 0u ? 1u : n);
}

void shiori_mem_free(void *p)
{
    free(p);
}
