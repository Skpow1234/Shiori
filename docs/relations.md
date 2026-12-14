# Shiori - Relations

## Requires

| Dependency | Kind | Min version | Linked in | Used for |
|------------|------|-------------|-----------|----------|
| Irodori | hard | v0.3.0 (Irodori M2); Shiori M0 and M1 need only v0.2.0 (Irodori M1) | core | Styles (`IrodoriStyle`, `irodori_render`), display width (`irodori_width`), width-correct cut / pad (`irodori_truncate` / `irodori_pad` / `irodori_fit`, v0.2.0 = Irodori M1), color degrade driven by `irodori_color_level`, and join / stack of multi-line blocks (`irodori_join_h` / `irodori_stack_v` / `irodori_block_size`, v0.3.0 = Irodori M2) for table cells and side-by-side layout |

Requires: Irodori >= v0.3.0 (M0 and M1 alone: >= v0.2.0).

Minimum per milestone: M0 (v0.1.0) and M1 (v0.2.0) use width, render, truncate / pad / fit
and degrade, all in Irodori v0.2.0. The join / stack helpers first appear in Irodori v0.3.0 and
are needed for GFM tables (M2, Shiori v0.3.0), so the repo-wide minimum is v0.3.0. Whether the
M0 / M1 code is also built against v0.3.0 by default is a choice for the first `cmake/Dependencies.cmake`
(see [development.md](development.md#dependencies)).

Not dependencies: Kuchi (Shiori never sees a terminal; the caller maps Kuchi's capability
level to `irodori_color_level`), Chakai, Ishidatami, Todomari, Ryouiki, Toi, Kogatana. There
is no Markdown library upstream: the parser is Shiori's own. See
[development.md](development.md#dependencies) for how the table is wired in CMake and
[contract.md](contract.md#compatibility) for the compatibility statement.

---

## Layering rules

| May depend on | Must not |
|---------------|----------|
| The one row in the Requires table: **Irodori** (styles, width, truncate / fit, degrade, join / stack); the C17 standard library | **Kuchi** or any other Foundation package; console / tty / file / network I/O; the Chakai loop; widgets; any third-party Markdown or HTML library |

Shiori never writes to a terminal and never reads a file: it takes a byte range of Markdown
and returns text in a caller buffer. Whoever drives Shiori decides what to do with that text
(print it, hand its lines to a viewport, feed it to a layout).

---

## Place in the stack

```text
Yomi / Koe / Kogatana / Ishidatami viewport / apps   (informational consumers)
                    |
                 Shiori   <- you are here
                    |  requires (see Requires table)
                 Irodori                              (upstream)

 Kuchi / Chakai: not part of this chain. The caller reads Kuchi's capability level,
 maps it to irodori_color_level and passes it in the Shiori options.
```

---

## Relation to other packages

The consumer rows are informational, not a promise.

| Package | Relationship |
|---------|----------------|
| **Irodori** | Upstream (Requires). Styles, width, truncate / fit, degrade, join / stack. Shiori sanitizes text itself before handing it to Irodori, because Irodori copies text verbatim (see [security.md](security.md)) |
| **Kuchi** | No dependency. Shiori never includes Kuchi headers; the caller maps Kuchi's capability level to `irodori_color_level` |
| **Chakai** | (informational) A `view` can call `shiori_render` and treat the result as a block of text |
| **Ishidatami** | (informational) The viewport widget can show Shiori's output: the app renders Markdown to lines (the render-to-lines API provides the line offsets) and passes the text to the viewport. Ishidatami does not link Shiori |
| **Yomi** | (informational) A Markdown reader application: uses the document-structure API (outline, link table, line offsets) to scroll and jump |
| **Koe** | (informational) An AI command-line tool: renders model responses (untrusted text) with Shiori |
| **Kogatana** | (informational) A `format` command could render Markdown through Shiori |
| **Apps** | (informational) Any application that needs to show Markdown in a terminal |
