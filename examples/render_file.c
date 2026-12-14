/* Tiny demo: reads a Markdown file and writes its terminal rendering to stdout.
 *
 *   render_file FILE [WIDTH] [none|16|256|true] [FLAGS]   (defaults: 80, true)
 *   render_file -   reads the Markdown from stdin
 *
 * FLAGS is any text containing "osc8" (SHIORI_OSC8) and / or "list"
 * (SHIORI_LINK_LIST), for example "osc8,list".
 *
 * Shiori only builds strings; this example reads the file and writes the
 * result. Opening / restoring the terminal is the caller's job, so on an old
 * Windows console use a VT-capable terminal such as Windows Terminal.
 */
#include "shiori/shiori.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static irodori_color_level parse_level(const char *arg)
{
    if (strcmp(arg, "none") == 0) {
        return IRODORI_COLOR_NONE;
    }
    if (strcmp(arg, "16") == 0) {
        return IRODORI_COLOR_16;
    }
    if (strcmp(arg, "256") == 0) {
        return IRODORI_COLOR_256;
    }
    return IRODORI_COLOR_TRUE;
}

/* Read all of `in` into a malloc'd buffer of at most SHIORI_MAX_INPUT_LEN + 1
   bytes (one extra byte so an oversized file is detected, not truncated). */
static char *read_all(FILE *in, size_t *len)
{
    size_t cap = 4096;
    size_t n = 0;
    char *buf = (char *)malloc(cap);

    while (buf != NULL) {
        size_t got;

        if (n == cap) {
            char *bigger;

            if (cap > SHIORI_MAX_INPUT_LEN) {
                break;
            }
            cap *= 2u;
            bigger = (char *)realloc(buf, cap);
            if (bigger == NULL) {
                free(buf);
                return NULL;
            }
            buf = bigger;
        }
        got = fread(buf + n, 1, cap - n, in);
        if (got == 0u) {
            break;
        }
        n += got;
    }
    *len = n;
    return buf;
}

int main(int argc, char **argv)
{
    ShioriOptions opts = shiori_options_default();
    FILE *in;
    char *md;
    char *out;
    size_t md_len = 0;
    int need;
    int written;

    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE|- [WIDTH] [none|16|256|true] [osc8,list]\n", argv[0]);
        return 2;
    }
    if (argc >= 3) {
        opts.width = atoi(argv[2]);
    }
    if (argc >= 4) {
        opts.color_level = parse_level(argv[3]);
    }
    if (argc >= 5) {
        if (strstr(argv[4], "osc8") != NULL) {
            opts.flags |= SHIORI_OSC8;
        }
        if (strstr(argv[4], "list") != NULL) {
            opts.flags |= SHIORI_LINK_LIST;
        }
    }

    in = strcmp(argv[1], "-") == 0 ? stdin : fopen(argv[1], "rb");
    if (in == NULL) {
        fprintf(stderr, "cannot open %s\n", argv[1]);
        return 1;
    }
    md = read_all(in, &md_len);
    if (in != stdin) {
        fclose(in);
    }
    if (md == NULL) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }

    need = shiori_render(NULL, 0, md, md_len, &opts);
    if (need < 0) {
        fprintf(stderr, "render failed: %d\n", need);
        free(md);
        return 1;
    }
    out = (char *)malloc((size_t)need + 1u);
    if (out == NULL) {
        free(md);
        return 1;
    }
    written = shiori_render(out, (size_t)need + 1u, md, md_len, &opts);
    if (written < 0) {
        fprintf(stderr, "render failed: %d\n", written);
        free(out);
        free(md);
        return 1;
    }
    fputs(out, stdout);
    fputc('\n', stdout);
    free(out);
    free(md);
    return 0;
}
