# Shiori

**栞** — *bookmark*  
Markdown-to-terminal rendering library for the Chakai Stack. C17 static library.

**Shiori** parses a Markdown subset with its own small parser and renders it into styled
terminal text: an ANSI string written to a caller buffer, wrapped to a given width with
hanging indents, with every column count measured as display width (not bytes). It also
reports the structure of a document (heading outline, link table, rendered line offsets)
so a reader application can scroll and jump. It does not open a terminal, does not do
I/O and does not run an app loop.

---

## What we are building

A **Markdown -> styled text** layer that:

1. Parses a Markdown subset (CommonMark core first; GFM tables / strikethrough / task lists later) with its own parser, no external dependency
2. Renders blocks and inlines (headings, paragraphs, emphasis / strong / code spans, code blocks, block quotes, lists, rules, links, images as alt text, tables) to ANSI text
3. Wraps to a given width with hanging indents (list markers, quote bars), measuring with Irodori's display width
4. Styles every element through a theme built on Irodori styles, and degrades colors through Irodori for the requested `irodori_color_level` (the caller maps Kuchi's capability level to it)
5. Reports document structure (outline with line offsets, link table) and renders to an array of line offsets so a viewport can scroll
6. Treats the Markdown as **untrusted**: control characters, escape sequences and hostile URLs in the input never reach the output as live terminal sequences; nesting depth, input size and running time are bounded (see [security.md](security.md))

Shiori is independent: it requires only Irodori (see [relations.md](relations.md#requires))
and is consumed by git tag.

### In scope (MVP -> v1)

| Area | Details |
|------|---------|
| Blocks | Headings (ATX, setext), paragraphs, fenced and indented code blocks, block quotes, ordered / unordered / nested lists, horizontal rules |
| Inlines | Emphasis, strong, code spans, links (text + optional OSC 8 hyperlink, or link list mode), images as alt text, hard / soft breaks |
| GFM (later milestone) | Tables, strikethrough, task lists |
| Layout | Word wrap to a width, hanging indents, wide-character and combining-mark correct (via Irodori) |
| Style | Themes: one style per element, built on Irodori styles; color-level degrade through Irodori |
| Code | Optional caller-provided syntax-highlight callback hook |
| Structure | Document API: heading outline / TOC with line offsets, link table; render-to-lines API (array of line offsets) |
| Safety | Sanitized output, bounded nesting depth, input size cap, linear-time parsing, fuzzing |
| Quality metric | Percentage of the CommonMark spec examples (within the supported subset) that parse as expected, tracked per release |

### Out of scope (early)

- HTML rendering (raw HTML in Markdown is not interpreted)
- Image rendering (images appear as alt text only)
- Full CommonMark conformance on day one (tracked as a metric instead)
- Network access of any kind (links are never fetched)
- Opening / restoring the tty (**Kuchi**) and widgets (**Ishidatami**)
- Interpreting terminal sequences found in the input
- Streaming / incremental render (an idea, see [roadmap.md](roadmap.md))

---

## Summary

| Question | Answer |
|----------|--------|
| What is Shiori? | **Markdown subset -> wrapped, styled terminal text** + document structure |
| MVP? | Paragraphs, emphasis, code spans, headings, word wrap, golden tests at every color level |
| Hardest part? | Wrapping with correct widths while keeping styles self-contained per line; safe, linear-time parsing of hostile input |
| Must not? | Open the terminal, do I/O, or let input text become a terminal escape |
