# Shiori - Security notes

Shiori's input is **untrusted**: README files, chat output, pasted text, files of unknown
origin. Its output goes to a terminal, which interprets escape sequences. The two big risks
are therefore (1) the input smuggling terminal control into the output and (2) the input
exhausting time or memory. Everything below is planned design, not implemented behavior.

## Threat model

| Threat | Example | Planned defense |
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

## Reporting

Security issues: open a private report with the maintainer rather than a public issue
(contact path to be added when the repo goes public).
