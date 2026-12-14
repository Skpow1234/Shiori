/*
 * Themes: one Irodori style per element. Shiori ships the built-in default
 * theme and an all-plain theme; the style of a run of text is composed from its
 * block base and the inline flags that apply.
 */
#include "shiori_internal.h"

#include <string.h>

ShioriTheme shiori_theme_plain(void)
{
    ShioriTheme t;

    memset(&t, 0, sizeof t);
    return t;
}

ShioriTheme shiori_theme_default(void)
{
    ShioriTheme t = shiori_theme_plain();
    IrodoriStyle s;

    s = irodori_style_with_attrs(irodori_style_with_fg(irodori_style_plain(),
                                                       irodori_color_rgb(255u, 215u, 95u)),
                                 (uint16_t)(IRODORI_ATTR_BOLD | IRODORI_ATTR_UNDERLINE));
    t.style[SHIORI_EL_H1] = s;
    t.style[SHIORI_EL_H2] = irodori_style_with_attrs(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(95u, 215u, 255u)),
        IRODORI_ATTR_BOLD);
    t.style[SHIORI_EL_H3] = irodori_style_with_attrs(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(0u, 215u, 95u)),
        IRODORI_ATTR_BOLD);
    t.style[SHIORI_EL_H4] = irodori_style_with_attrs(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(175u, 135u, 255u)),
        IRODORI_ATTR_BOLD);
    t.style[SHIORI_EL_H5] = irodori_style_with_attrs(irodori_style_plain(), IRODORI_ATTR_BOLD);
    t.style[SHIORI_EL_H6] = irodori_style_with_attrs(irodori_style_plain(), IRODORI_ATTR_DIM);
    t.style[SHIORI_EL_EMPHASIS] =
        irodori_style_with_attrs(irodori_style_plain(), IRODORI_ATTR_ITALIC);
    t.style[SHIORI_EL_STRONG] = irodori_style_with_attrs(irodori_style_plain(), IRODORI_ATTR_BOLD);
    t.style[SHIORI_EL_CODE_SPAN] = irodori_style_with_bg(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(255u, 175u, 95u)),
        irodori_color_rgb(48u, 48u, 48u));
    t.style[SHIORI_EL_CODE_BLOCK] = irodori_style_with_bg(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(215u, 215u, 175u)),
        irodori_color_rgb(38u, 38u, 38u));
    t.style[SHIORI_EL_QUOTE] =
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(95u, 135u, 175u));
    t.style[SHIORI_EL_LIST_MARKER] =
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(175u, 215u, 95u));
    t.style[SHIORI_EL_RULE] =
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(118u, 118u, 118u));
    t.style[SHIORI_EL_LINK] = irodori_style_with_attrs(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(95u, 175u, 255u)),
        IRODORI_ATTR_UNDERLINE);
    t.style[SHIORI_EL_LINK_URL] = irodori_style_with_attrs(
        irodori_style_with_fg(irodori_style_plain(), irodori_color_rgb(138u, 138u, 138u)),
        IRODORI_ATTR_DIM);
    return t;
}

static IrodoriStyle overlay(IrodoriStyle base, IrodoriStyle top)
{
    if (top.fg != IRODORI_COLOR_DEFAULT) {
        base.fg = top.fg;
    }
    if (top.bg != IRODORI_COLOR_DEFAULT) {
        base.bg = top.bg;
    }
    base.attrs = (uint16_t)(base.attrs | top.attrs);
    return base;
}

IrodoriStyle shiori_theme_compose(const ShioriTheme *theme, unsigned style_id)
{
    unsigned base = style_id / 32u;
    unsigned flags = style_id % 32u;
    IrodoriStyle s;

    if (base == SHIORI_BASE_CODE_BLOCK) {
        base = (unsigned)SHIORI_EL_CODE_BLOCK;
    } else if (base == SHIORI_BASE_RULE) {
        base = (unsigned)SHIORI_EL_RULE;
    } else if (base > (unsigned)SHIORI_EL_H6) {
        base = (unsigned)SHIORI_EL_TEXT;
    }
    s = theme->style[base];
    if ((flags & SHIORI_ST_EM) != 0u) {
        s = overlay(s, theme->style[SHIORI_EL_EMPHASIS]);
    }
    if ((flags & SHIORI_ST_STRONG) != 0u) {
        s = overlay(s, theme->style[SHIORI_EL_STRONG]);
    }
    if ((flags & SHIORI_ST_CODE) != 0u) {
        s = overlay(s, theme->style[SHIORI_EL_CODE_SPAN]);
    }
    if ((flags & SHIORI_ST_LINK) != 0u) {
        s = overlay(s, theme->style[SHIORI_EL_LINK]);
    }
    if ((flags & SHIORI_ST_URL) != 0u) {
        s = overlay(s, theme->style[SHIORI_EL_LINK_URL]);
    }
    return s;
}
