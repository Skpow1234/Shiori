/*
 * shiori_render: validate the arguments, sanitize, parse the blocks, lay them
 * out into an internal bounded buffer, then copy the result into the caller's
 * buffer (all-or-nothing). All working memory is freed before returning;
 * nothing is kept between calls. shiori_render_core is shared with
 * shiori_doc_open (shiori_doc.c).
 */
#include "shiori_internal.h"

#include <limits.h>
#include <string.h>

ShioriOptions shiori_options_default(void)
{
    ShioriOptions o;

    o.width = SHIORI_DEFAULT_WIDTH;
    o.theme = NULL;
    o.color_level = IRODORI_COLOR_TRUE;
    o.flags = 0u;
    return o;
}

int shiori_check_options(const ShioriOptions *opts, ShioriOptions *o, ShioriTheme *theme)
{
    *o = opts != NULL ? *opts : shiori_options_default();
    if (o->width < SHIORI_MIN_WIDTH || o->width > SHIORI_MAX_WIDTH) {
        return SHIORI_ERR_ARG;
    }
    if ((int)o->color_level < (int)IRODORI_COLOR_NONE ||
        (int)o->color_level > (int)IRODORI_COLOR_TRUE) {
        return SHIORI_ERR_ARG;
    }
    if ((o->flags & ~(uint32_t)SHIORI_FLAGS_KNOWN) != 0u) {
        return SHIORI_ERR_ARG;
    }
    *theme = o->theme != NULL ? *o->theme : shiori_theme_default();
    return 0;
}

int shiori_render_core(ShioriLayout *lay, const char *md, size_t len, const ShioriOptions *o,
                       const ShioriTheme *theme, ShioriCollect *col)
{
    char *clean = NULL;
    size_t clean_len = 0;
    ShioriBlocks blocks;
    ShioriInline ic;
    int rc;

    rc = shiori_sanitize(md, len, &clean, &clean_len);
    if (rc < 0) {
        return rc;
    }
    shiori_lay_init(lay, o->width, o->color_level, theme, o->flags, col);
    shiori_inline_init(&ic);
    rc = shiori_blocks_parse(&blocks, clean, clean_len);
    shiori_mem_free(clean);
    if (rc >= 0) {
        rc = shiori_flow_render(&blocks, lay, &ic);
    }
    shiori_blocks_free(&blocks);
    shiori_inline_free(&ic);
    if (rc < 0) {
        shiori_lay_free(lay);
        return rc;
    }
    return 0;
}

int shiori_render(char *dst, size_t dst_sz, const char *md, size_t len, const ShioriOptions *opts)
{
    ShioriOptions o;
    ShioriTheme theme;
    ShioriLayout lay;
    size_t total;
    int rc;

    if (dst != NULL && dst_sz > 0u) {
        dst[0] = '\0';
    }
    if (dst == NULL && dst_sz != 0u) {
        return SHIORI_ERR_ARG;
    }
    if (dst != NULL && dst_sz == 0u) {
        return SHIORI_ERR_BUFFER;
    }
    if (md == NULL && len != 0u) {
        return SHIORI_ERR_ARG;
    }
    rc = shiori_check_options(opts, &o, &theme);
    if (rc < 0) {
        return rc;
    }
    if (len > SHIORI_MAX_INPUT_LEN) {
        return SHIORI_ERR_TOO_LONG;
    }
    rc = shiori_render_core(&lay, md, len, &o, &theme, NULL);
    if (rc < 0) {
        return rc;
    }
    total = lay.out.len;
    if (total > (size_t)INT_MAX) {
        rc = SHIORI_ERR_TOO_LONG;
    } else if (dst == NULL) {
        rc = (int)total;
    } else if (total + 1u > dst_sz) {
        rc = SHIORI_ERR_BUFFER;
    } else {
        if (total > 0u) {
            memcpy(dst, lay.out.data, total);
        }
        dst[total] = '\0';
        rc = (int)total;
    }
    shiori_lay_free(&lay);
    return rc;
}
