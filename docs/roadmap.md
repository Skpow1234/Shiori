# Shiori - Roadmap

Backlog of features beyond M3 (see [milestones.md](milestones.md)). This is a list of ideas,
not a commitment: nothing here has a release tag, an order or a date. Every item must respect the
rules in [security.md](security.md) (sanitized output, bounded resources) and the layering rules in
[relations.md](relations.md).

Status: none of these is started. Where v0.1.0 or v0.2.0 already fixed a default, the row says so.

| Idea | Notes |
|------|-------|
| Streaming / incremental render | Feed Markdown in chunks and emit finished lines as they become stable (useful for text that arrives gradually); needs a resumable parser state with a fixed memory bound |
| Reference-style links | Not in v0.2.0 (shown as literal text). `[text][label]` and link reference definitions; needs a bounded definition table and care for linear time |
| Footnotes | Footnote markers and a footnote section rendered at the end |
| Definition lists | Term / definition layout with hanging indents |
| Math as text | Show `$...$` / `$$...$$` spans as styled literal text (no typesetting) |
| Emoji shortcodes | `:name:` to a small built-in table of characters (width via Irodori); opt-in |
| HTML subset strip | v0.1.0 shows raw HTML as literal text (never interpreted). A small, safe policy for raw HTML: drop tags and keep text, or show as literal text (never interpreted) |
| Front matter skip | Detect and skip a leading metadata block (optionally report it as raw text) |
| Built-in syntax highlight | A few languages (for example C, shell, JSON) implemented as span producers behind the same hook as the caller callback |
| Auto-links | v0.2.0 recognizes only the `<...>` autolink form. Bare URLs and e-mail addresses recognized as links (GFM extended autolinks) |
| Image alt policies | v0.2.0 shows the alt text only (no marker, no link list entry). Options for images: alt text only, `[image: alt]` marker, alt text plus link list entry |
| RTL notes | Document how right-to-left and mixed-direction text behaves; decide a policy for alignment of wrapped lines |
| Accessibility plain mode | Output without color or decoration where meaning is carried by words or punctuation (extends `SHIORI_PLAIN`). v0.1.0 already has `shiori_theme_plain()` (no styling); the `SHIORI_PLAIN` flag is M2 |
| Wide-table fallback layouts | When a table does not fit: stack cells as `header: value` blocks, or truncate with ellipsis, or horizontal scroll windows via line offsets |
| Per-element wrap policy | Code block wrap vs clip vs fold, per-theme (v0.2.0 folds long code lines at the width) |
| Tab-width and soft-break policies | v0.1.0 fixes the defaults (tab = next multiple of 4 columns, soft break = space). This item is about making them configurable |
| Cell-attribute output | Emit a grid of cells instead of ANSI (depends on the Irodori open item) |
| Larger conformance scope | Raise the supported subset step by step; publish the list of known deviations |
