# Porting notes

How this port of [md4c](https://github.com/mity/md4c) at `f9e5eb232b95b737373ae706648cb75bd259ed1a` relates to the C. The design is md4c's: no tree, offsets into the caller's text instead of copies, flat lists of blocks, lines and marks that are cleared and used again, and events sent straight to the handler. How to build and test: `AGENTS.md`.

## Modules and lines

Non-blank lines, comments included (`grep -c .`). The names on the left are the headings in `md4c.c`.

| md4c | C | Kova module | Kova |
|---|---:|---|---:|
| `md4c.c`: Recognizing raw HTML | 213 | `raw_html` | 250 |
| Recognizing Entity | 74 | `entity_scan` | 52 |
| Attribute Management | 139 | `attributes` | 78 |
| Hashtable | 317 | `labels` | 223 |
| Footnote Definitions | 134 | `footnotes` | 97 |
| Link Reference Definitions, Recognizing Links | 479 | `links` | 368 |
| Processing Inlines | 2133 | `marks`, `inlines`, `autolinks` | 1892 |
| Processing Tables | 126 | `tables` | 98 |
| Processing Block, Grouping Lines into Blocks | 553 | `blocks` | 419 |
| Line Analysis | 1143 | `line_analysis`, `document` | 1093 |
| Public API | 43 | `kmark` | 70 |
| Unicode Support, without its tables | 253 | `unicode` | 164 |
| the rest: types, helpers | 547 | `context`, `text` | 352 |
| `md4c.h` | 417 | `events`, `options` | 210 |
| `md4c-html.c`, `md4c-html.h` | 620 | `html` | 395 |
| `entity.c`, `entity.h`, without the table | 87 | `entity` | 57 |
| `md2html.c`, `cmdline.c`, `cmdline.h` | 726 | `cmd/kmark` | 251 |
| total | 8004 | | 6069 |

The two columns don't cover quite the same ground. md4c can also be built for UTF-16 and for ASCII only, manages its own memory and repeats its licence in every file. `md2html` brings its own reader of arguments, where `kmark` uses `std::flags`.

The tables come on top. `tools/make-tables` writes them from md4c's: `entity_table` (2125 entities, 2129 lines) and `unicode_table` (1478 lines with one number on each, 154 in C).

Tests are 1916 lines.

## C shape → Kova shape

- `MD_PARSER` with its function pointers and `userdata` → the interface `Handler`. `Parser<H>` calls it directly; only the functions that send events are generic.
- A return value other than 0 → the error `Stopped`, passed on with `try`. Out of memory is a panic, as everywhere in Kova.
- `MD_BLOCKTYPE`, `MD_SPANTYPE` and the detail structs → `Block` and `Span`, enums whose cases hold their details. `MD_FLAG_…` → bools in `Options`.
- The text in `MD_CTX` → a parameter beside the context: a field can't view what the caller owns.
- `true` or `false` with out-parameters → an optional: the end, or a struct. Such functions are `scan_…` where md4c has `md_is_…`; `is_…` answers yes or no. The two that also store a definition are `take_…`.
- `block_bytes`, one buffer of blocks, each followed by its lines → two lists. A block has a range of `Context.lines`.
- `md_analyze_line`, one long function → `analyze_line`, `find_line_kind` and `find_leaf_kind`, with `LineProgress` for what they share.
- The numbered states of an HTML tag → the enum `TagState`.
- `MD_ATTRIBUTE`, built with a list of its pieces → never built: `Attribute.pieces()` finds entities, NULs and escapes in the raw text as it goes.
- The label table's buckets, each empty, an entry or a sorted list → sorted ranges of one list of indexes. Equal labels sort by index, so the first definition wins.
- Text over several lines, merged into an allocation of its own → appended to a string that is used again, `merged`, and named by a `TextRange`. A label that is only looked up is cut off after that.
- Marks: flags → bools, -1 → null, `prev` and `next` → `partner` and `chain`. A `[` keeps the bracket around it in `chain`.
- Pointers and sizes stored in dummy marks after a `[` → `Marks.details`, which says what each pair of brackets is: a link, a wiki link or a footnote reference.
- `md_resolve_links` → `resolve_brackets`, with a function for each of these. `md_analyze_permissive_autolink_segment` → `scan_user_name` and `scan_host_name`.
- md4c's `char` is signed, so a broken byte is a negative number → `broken_byte`, a number past all of Unicode.

Left out of the inlines because it has no effect: `md_pop_openers` for wiki links, pushing a split opener that is popped at once, and the first half of the test for "no closer of this length".

## Kept, against the CommonMark specification

- `[foo ]` doesn't find `[foo]: /u`.
- `[foo]: /url "title⏎more" junk` still defines `foo`, without a title.
- `[a]( ⏎/url)`, with a space before the line ending, is no link.
- Closers of 32 backticks aren't remembered, so a later code span of that size can be missed. Longer runs open none.

## Kept, in the extensions and at limits

- Two footnote labels that differ only in whitespace past ASCII at their end, such as a U+3000, are equal but have different hashes. If both are the first in one bucket of the table, the second definition is lost.
- `collapse_whitespace` drops a run of whitespace that doesn't start with a space.
- With `preserve_blank_lines`, a list after blank lines never gets loose.
- The byte after `http://` is never a mark.
- With `task_lists`, an item right after one that ends in a quote, without a blank line between, is no task: in `- a⏎  > b⏎- [x] c` the `[x]` stays text.
- A table of 65,536 columns or more has too few in the output.
- In code and HTML blocks a NUL is sent twice: as `TextKind.Nul`, and at the start of the text after it. The HTML renderer skips the second.

## Different from md4c

- `[[a|![x]([[)]]]]` with `--fwiki-links` crashes `md2html`: `md_disable_marks` clears a flag of the wiki link's own dummy mark. kmark has no such mark and converts it.
- Offsets and sizes are `usize`, where md4c's are 32 bits, so a text can be larger than 4 GiB. Lines are counted in 32 bits; more than that is a panic.
- `--full-html` writes `content="kmark"` in the generator tag, where `md2html` writes `md2html`.
- `--help`, `--version` and the error messages are kmark's own. An option's value can also be the next argument: `--output FILE`.
- `--unsafe` is accepted and changes nothing: like md4c, kmark always keeps raw HTML.
- `--stat` and `--replay-fuzz`, which don't change the HTML, and md4c's debug log are left out.

## Written another way for speed

- `ByteSearch` in `text`: md4c looks up each byte of plain text in a table, once for marks and once for escapes. kmark tests 16 at a time against four ranges that cover the set, and looks up only what falls in one. That plain text is worth finding in blocks comes from Blood's `pkg/md`; no code is taken from it.
- `Handler.text` says whether a text is `clean`, with nothing for HTML to escape. `process_inlines` searches a block for such bytes in long stretches, not text by text, and the renderer doesn't search clean text again. It looks at the text itself, not at what `collect_marks` has seen: a byte missed there would go out unescaped. That knowing it early pays comes from Blood's `pkg/md`; no code is taken from it.
- Lines of code and raw HTML that follow each other in the document go to the handler as one text, line endings included, where md4c sends each line and each `\n`.
- A block without marks skips the analyses, which would find nothing.
- `take_cell`: md4c searches a table's row for marks to find its cells, and then each cell again. kmark gives the cell what the search of the row found, unless the row has a `[`, or the cell a mark that depends on what is next to it or that the analyses still have to pair.
- `Context.has_nul`: md4c takes NUL for a mark, and looks for it in each line of code and each text. kmark looks once whether the document has one.
- `CodeSpanSearch` isn't cleared for each block, as `last_potential_closers` is. A failed search clears what an earlier block left for its size, so that there is no second one.
- The analysis of brackets is skipped if the block has no `[`, and the stacks of openers are cleared only after use.
- Labels of the same bytes are equal without folding their case.
- `take_plain_line` does the work of `md_analyze_line` for a blank line, text or code outside of containers, by its first bytes. The pivot line is in `Context`, since handing it on copied it for each line.
- `find_line_end` looks for `\r` and `\n` at once in 32 bytes, so it needs no `cr_horizon` and `lf_horizon`: it reads nothing past the block that the line ends in.
- `html_parts`: `md2html` collects the whole output and writes it once. `kmark` writes it in parts of about 64 KiB, which take the same memory one after the other. A handler can't hold an `Io`, so it doesn't write: `md_process_all_blocks` and `md_process_footnote_defs` → `send_next`, which sends some blocks and returns, with `Sending` for where it is.
- `analyze_doc` makes room for the blocks and lines before it reads the text, where md4c lets `block_bytes` grow.

## Written another way for the compiler's sake

- `labels`: a bucket is sorted by a small heap sort of its own, where md4c calls `qsort`: compiling `sort_by` for it took 5% of the build. The indexes are sorted in a local list and then moved into the table, since the comparison reads the table's other fields.
- `entity`: `ENTITY_MAP` is bound to a name once. Each mention of so long a string took 1% of the build.
- `inlines`, `blocks`, `document`: a `Block` or `Span` that holds an `Attribute` can't be bound with `let` (`view-store`), so its literal is written twice, to enter and to leave.
- A function generic over the handler alone is refused in favour of an interface parameter, which would call through a table. Code that sends events is a method of `Parser<H>` instead.
