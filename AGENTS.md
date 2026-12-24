# kmark

A Kova port of [md4c](https://github.com/mity/md4c) at `f9e5eb232b95`: Markdown to HTML or to events, as a library and a command. `tools/fetch-md4c.sh` puts md4c in `upstream/md4c/`, a read-only reference that git ignores, and builds it.

## Build and test

- `tools/kova` runs `$KOVA`, else `.kova/bin/kova`, else the `kova` on the `PATH`. It must be the Kova release in `kova-version`.
- Learn Kova from `tools/kova doc` (start there; also `doc <topic>`, `doc --search <words>`), `tools/kova --help` and the compiler's errors.
- Run `tools/kova check`, `tools/kova test` and `tools/kova test --release` from the root. `tools/kova build --release` gives no warnings; it builds the command and the C library, `tools/kova build --release cmd/kmark` the command alone.
- After a change to the parser or the renderer, build the release program and run `tools/conformance`, then `tools/differential`. Both compare `kova-out/release/kmark` with `md2html`, md4c's command.
- The library is `src/`, the command is `cmd/kmark/`, the library for C is `src/c_api/`: after a change to it run `c/test/run`. `PORTING.md` says which part of md4c each module comes from.
- Commits follow Conventional Commits (`fix(inlines): …`), with the why in the body.

## Porting rules

- Behave as md4c does: the same bytes for the same input and options, broken UTF-8 included. When a test's expected output is in doubt, run `md2html`; don't work it out by hand.
- Keep md4c's algorithms and the order of its functions, so the two read side by side. Its guards against slow input (horizons, limits, disabled marks) are part of the algorithm; `tools/slow_inputs.py` has an input for each.
- Keep its design: no tree, offsets instead of copies, buffers used again. An allocation for each node, paragraph or span is a bug unless md4c has it too.
- No special case for a test's input.
- When a C shape doesn't fit Kova, write it the Kova way and add a line to `PORTING.md`.
- `std` only: no dependencies, no `import c`, and `ptr` in `src/c_api/` alone.
- `tools/make-tables` writes `entity_table.kova` and `unicode_table.kova`. Run it only when the md4c commit changes; `--check` compares.

## Code

- The document's text is never stored: it is a parameter, `text`. A block's lines come as `lines`.
- Only code that sends events is on `Parser<H>`. The rest is on `Context` or a smaller struct, so it isn't generic.
- Classify characters past ASCII through `decode_unicode`, never by a lone byte.
- `scan_…` returns where something ends, `is_…` a bool.

## Comments

- A public item gets a doc comment only if it says more than its name and signature.
- Private code gets one where md4c's reasoning or a difference from md4c isn't plain from the code. A guard against slow input says what it is for.

## Licence

MIT, as md4c. Keep upstream notices in LICENSE for source and NOTICES for linked components.
