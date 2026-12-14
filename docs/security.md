# Shiori - Security notes

Shiori's input is **untrusted**: README files, chat output, pasted text, files of unknown
origin. Its output goes to a terminal, which interprets escape sequences. The two big risks
are therefore (1) the input smuggling terminal control into the output and (2) the input
exhausting time or memory. The table below is the design; the
[Status in v0.1.0](#status-in-v010) section says which defenses exist today and how they are
verified.

## Threat model

| Threat | Example | Defense |
|--------|---------|-----------------|
| Escape injection | `ESC[2J`, `ESC]0;title BEL`, OSC 52 (clipboard), DCS / APC strings, 8-bit C1 controls (`0x9B` CSI) inside text, link text, code blocks, image alt text, URLs, table cells | The sanitizer removes or replaces C0 controls (except newline; tab is expanded), DEL, C1 controls (as code points U+0080..U+009F and as raw 8-bit bytes) and ESC **before** parsing and measuring. The only escape sequences in the output are the ones Shiori emits itself |
| Terminal-state side effects | Cursor movement, screen clear, bell, alternate screen, title change, clipboard write | Same: no input byte can become a control sequence. Output contains only SGR and (optional) OSC 8 |
| Invalid UTF-8 | Overlongs, surrogates, truncated sequences, stray continuation bytes | Replaced by U+FFFD (the output is valid UTF-8 whenever it is produced) |
| Bidirectional / invisible text | Bidi override / isolate controls (U+202A..U+202E, U+2066..U+2069), zero-width characters used to disguise text or links | Bidi controls are removed or replaced; policy for other format characters is an open item |
| Hostile URLs in OSC 8 | `javascript:`-style schemes, control characters or `ESC \` (string terminator) inside the URL, overlong URLs, a link text that shows a different address than the target | Scheme allowlist (default: `http`, `https`, `mailto`), reject any byte outside printable ASCII (non-ASCII is percent-encoded), URL length cap; a rejected URL leaves the link text only. OSC 8 is **off by default**; link list mode prints the real target next to the text so a reader can see where a link goes |
| Style / hyperlink bleed | An unclosed style or hyperlink from one line coloring the rest of the screen | Every output line is self-contained: styles and hyperlinks are closed at the line end and reopened on the next line |
| Output overflow | Writing past the caller buffer | All-or-nothing into the caller buffer; never writes past `dst_sz`; size query with `dst == NULL`; no partial escape sequence left on failure |
| Stack exhaustion | `> > > > ...` or `- - - - ...` or `[[[[...` repeated a million times | Bounded nesting depth (default cap fixed in the contract); the parser is iterative or depth-limited; deeper nesting is rendered as plain text |
| Algorithmic complexity | Many unmatched `*`, `_`, `[`, backticks; long runs of delimiters; huge tables | Linear-time design (bounded-lookback delimiter and bracket handling, no regex, no backtracking), per-construct caps, tested with generated pathological inputs |
| Memory exhaustion | A huge document, a table with enormous column counts, deep nesting multiplying indent | Input size cap (`SHIORI_ERR_TOO_LONG`), output size cap, column and cell caps; no unbounded allocation |
| Highlight hook abuse | A callback that returns escape strings | The hook returns style spans (offsets and element classes), never strings; offsets are range-checked |
| Information leak through links | A reader app that auto-opens links | Shiori never fetches or opens anything (no network, no I/O); it only reports the link table |

## Rules

- Text from the input is sanitized **once, up front**; code after the sanitizer can assume it
  holds no control characters other than the newline separators.
- Irodori copies text verbatim and only *skips* escapes when measuring, so Shiori never relies
  on Irodori for sanitization.
- Shiori generates escape sequences only through `irodori_render` (SGR) and its own OSC 8
  writer; both receive values (styles, validated URLs), never raw input text.
- Raw HTML in Markdown is never interpreted; it is shown as text (or dropped by a later
  policy, see [roadmap.md](roadmap.md)).
- Limits (input size, depth, output size, table columns, URL length) are named constants
  documented in [contract.md](contract.md); exceeding one is an error or a documented
  degradation, never undefined behavior.
- Hardening is a milestone, not a final step: fuzzing, ASan / UBSan soak, pathological-input
  timing tests (M3, see [milestones.md](milestones.md)), but the sanitizer ships with M0.

## Status in v0.1.0

Implemented and verified in M0 (the tests named are CTest executables, see
[development.md](development.md)):

| Defense | Where | Verified by |
|---------|-------|-------------|
| ESC, C0 (except LF; CR / CRLF become LF; tab expands to a multiple of 4 columns), DEL and C1 (U+0080..U+009F, and raw 0x80..0x9F bytes) are replaced by U+FFFD before parsing | `src/shiori_sanitize.c` | `sanitize_cases`, `hostile_cases`, `shiori_fuzz` |
| Invalid UTF-8 (overlongs, surrogates, truncation, stray continuation bytes): every bad byte becomes U+FFFD | same | `sanitize_cases` |
| Bidi controls (U+061C, U+200E / U+200F, U+202A..U+202E, U+2066..U+2069) and a leading BOM are removed; U+2028 / U+2029 become spaces | same | `sanitize_cases` |
| Output has only SGR escapes generated through `irodori_render`; lines are self-contained and within the width | `src/shiori_wrap.c`, `tests/check_output.h` | every render test, `hostile_cases`, `shiori_fuzz` |
| Input size, line count and output size caps; nesting depth cap; backtick-run cap | `include/shiori/shiori.h` | `api_cases`, `inline_cases`, `hostile_cases` |
| Bounded internal allocation, every failure reported as `SHIORI_ERR_NOMEM`, nothing leaked | `src/shiori_mem.c` | `mem_cases` (failure injection at every allocation) |
| Linear-time handling of delimiter runs, backtick runs and very long words | `src/shiori_inline.c`, `src/shiori_wrap.c` | `hostile_cases`, `wrap_cases` (1 MiB inputs run under sanitizers) |
| ASan + UBSan clean over all unit tests and 600000 fuzz iterations | - | the sanitizer build in [development.md](development.md#standalone-mode) |

Not applicable yet (no such feature exists in v0.1.0): OSC 8 hyperlinks and URL validation (M1),
table caps (M2), the highlight hook (M2). The formal M3 deliverables (fixed-seed fuzz smoke in
CTest by default, scaling tests, API freeze review) remain open.

## Reporting

Security issues: open a private report with the maintainer rather than a public issue
(contact path to be added when the repo goes public).
