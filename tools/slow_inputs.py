#!/usr/bin/env python3
"""Large repetitive inputs, one for each of md4c's guards against slow input or huge output.

tools/conformance gives them to the program. Run by itself, this file proves that they work: for each guard it builds
md4c without it, and the input must then take too long or change the output (needs tools/fetch-md4c.sh and a C compiler).
Exit status: 0 every guard is missed, 1 some input doesn't notice, 2 can't run.
"""

import sys
sys.dont_write_bytecode = True

import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from typing import NamedTuple
import md4c_oracle as oracle

TIMEOUT = 3  # seconds of processor time; md4c needs a tenth of one at most


class Guard(NamedTuple):
    name: str
    options: list
    markdown: bytes
    removal: list  # (pattern in md4c.c, replacement), each found exactly `count` times
    count: int = 1


def horizon(kind):
    return [(rf"&ctx->{kind}_horizon\)", "&(OFF){0})")]


LOOKAHEAD = (r"max_lookahead = 2048", "max_lookahead = 0xffffffff")


def guards():
    n = 60000
    return [
        Guard("length of a code span's backticks", [], "".join("e" + "`" * i for i in range(1, 5000)).encode(),
              [(r"if\(mark_len > CODESPAN_MARK_MAXLEN\)\s*return false;", ""),
               (r"if\(last_potential_closers\[mark_len-1\] >=", "if(mark_len > 32) {} else \\g<0>")]),
        Guard("code span closers already looked for", [], b"\\``" * n,
              [(r"if\(last_potential_closers\[mark_len-1\] >=.*?return false;", "")]),
        Guard("code span closers already looked for, over lines", [], b"\\``\n" * n,
              [(r"if\(last_potential_closers\[mark_len-1\] >=.*?return false;", "")]),
        # kmark keeps what the paragraph has shown when it goes on to the footnote.
        Guard("code span closers already looked for, in a footnote", ["--ffootnotes"],
              b"[^a]\n\n[^a]: " + b"\\```" * n + b"\n\n` x `` y",
              [(r"if\(last_potential_closers\[mark_len-1\] >=.*?return false;", "")]),
        Guard("horizon of HTML comments", [], b"x" + b"<!--" * n, horizon("html_comment")),
        Guard("horizon of HTML processing instructions", [], b"x" + b"<?" * n, horizon("html_proc_instr")),
        Guard("horizon of HTML processing instructions, over lines", [], b"x<?a\n" * n, horizon("html_proc_instr")),
        Guard("horizon of HTML declarations", [], b"x" + b"<!A" * n, horizon("html_decl")),
        Guard("horizon of HTML CDATA", [], b"x" + b"<![CDATA[" * n, horizon("html_cdata")),
        Guard("horizon of thematic breaks", [], b"* " * 2 * n + b"a", [(r"&&  off >= hr_killer\)", ")")]),
        Guard("nesting of parentheses in a link destination", [], b"[x](" * n,
              [(r"if\(parenthesis_level > 32\)", "if(0)")]),
        Guard("output of references, by the input's size", [], b"[x]: " + b"x" * 5000 + b"\n[x]" * 5000,
              [(r"ctx\.max_ref_def_output = .*?;", "ctx.max_ref_def_output = 0xffffffff;")]),
        Guard("output of references, at most", [], b"[x]: " + b"x" * 10000 + b"\n[x]" * 300 + b"\n\n" + b"a " * 200000,
              [(r"MIN\(size, \(MD_SIZE\)\(1024 \* 1024 / 16\)\)", "size")]),
        Guard("density of a table", ["--ftables"], b"th|" * 1000 + b"\n" + b"-|" * 1000 + b"\n" + b"td\n" * 1000,
              [(r"if\(table_input_size / n_cols < n_rows / 4\)", "if(0)")]),
        Guard("horizon of permissive autolinks", ["--fpermissive-autolinks"], b"www.xx.xx#(" * n + b"[x]()",
              [(r"if\(end < ctx->permissive_autolink_tail_horizon\)\s*return;", "")]),
        Guard("cursor in the marks an autolink passes", ["--fpermissive-autolinks"], b"http://a.b/" + b"&gt;" * 4 * n,
              [(r"for\(mark = mark_from; mark < ", "for(mark = ctx->marks; mark < ")]),
        Guard("shortcut past openers without use", [],
              b"[" * n + b"![img](/url" + b"[" * n + b")](/outer)" + b"]" * (n - 1),
              [(r"while\(opener_index != index\) \{.*?\n    \}", "")]),
        Guard("a label has no brackets in it", [], b"[" * n + b"]" * n + b"\n\n[a]: /b",
              [(r"if\(!\((next_)?opener->flags & MD_MARK_BRACKET_HASNESTED\)\)", "if(1)")], 3),
        Guard("length of a wiki link's target", ["--fwiki-links"], b"[" * n + b"a\na" + b"]" * n,
              [(r"if\(m->beg - opener->end > 100\)", "if(0)")]),
        Guard("spoilers skip links", ["--fspoilers"], b"![" * n + b"a" + b"](b)" * n,
              [(r"\(noskip_mark_chars == NULL \|\| !\(ISANYOF_\(mark->ch, noskip_mark_chars\)\)\)", "0")]),
        Guard("lists that a blank line stays in", [], b"- " * n + b"x\n" + b"\n" * 5 * n,
              [(r"if\(ctx->last_n_implicit_parents_beg <= n_parents", "if(0")]),
        Guard("lists that a blank line stays in, every second line", [], b"- " * n + b"x\n" + b"\n  \n" * 3 * n,
              [(r"if\(ctx->last_n_implicit_parents_beg <= n_parents", "if(0")]),
        Guard("horizon of carriage returns", [], b"a\n" * 20 * n,
              [(r"if\(ctx->cr_horizon <= off  &&  ctx->cr_horizon < ctx->size\)", "if(1)"),
               (r"MAX\(off, ctx->cr_horizon\)", "off"), LOOKAHEAD]),
        Guard("horizon of line feeds", [], b"a\r" * 20 * n,
              [(r"if\(ctx->lf_horizon <= off  &&  ctx->lf_horizon < ctx->size\)", "if(1)"),
               (r"MAX\(off, ctx->lf_horizon\)", "off"), LOOKAHEAD]),
        Guard("search for the line of an offset", [], b"[a]\n" * 3 * n + b"\n[b]: /b",
              [(r"pivot = \(lo \+ hi\) / 2;", "pivot = lo;")]),
        Guard("search for a definition", [], b"".join(b"[%d]: u\n" % i for i in range(1, n)) + b"[0] " * n,
              [(r"(static const MD_LABEL_HASH_ENTRY\*\s*md_lookup_label_hashtable\(.*?\n\{)",
                r"\1 for(unsigned k = 0; k < table->n_defs; k++) { MD_LABEL_HASH_ENTRY* e = (MD_LABEL_HASH_ENTRY*)"
                r"((char*)table->defs + k * table->def_size); if(md_label_cmp(e->label, e->label_size, label, label_size)"
                r" == 0) return e; } return NULL;")]),
    ]


def build(source, directory):
    """md2html from the text of a changed md4c.c."""
    (directory / "md4c.c").write_text(source)
    program = directory / "md2html"
    others = [oracle.MD4C_DIR / file for file in
              ("src/md4c-html.c", "src/entity.c", "md2html/md2html.c", "md2html/cmdline.c")]
    subprocess.run(["cc", "-O2", "-w", "-DMD_VERSION_MAJOR=0", "-DMD_VERSION_MINOR=0", "-DMD_VERSION_RELEASE=0",
                    "-DMD4C_USE_UTF8", "-I", oracle.MD4C_DIR / "src", "-o", program, directory / "md4c.c", *others],
                   check=True)
    return program


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("name", nargs="?", default="", help="only the guards with this in their name")
    args = parser.parse_args()
    if not oracle.MD2HTML.exists():
        oracle.fail_usage("upstream/md4c is missing or not built; run tools/fetch-md4c.sh")
    original = (oracle.MD4C_DIR / "src/md4c.c").read_text()
    unnoticed = 0
    with tempfile.TemporaryDirectory() as directory:
        for guard in guards():
            if args.name not in guard.name:
                continue
            source = original
            for pattern, replacement in guard.removal:
                source, found = re.subn(pattern, replacement, source, flags=re.S)
                if found != guard.count:
                    oracle.fail_usage(f"{guard.name}: `{pattern}` is in md4c.c {found} times, not {guard.count}")
            expected, error = oracle.run([oracle.MD2HTML, *guard.options], guard.markdown, TIMEOUT, cpu=True)
            if error:
                oracle.fail_usage(f"{guard.name}: md2html itself: {error}")
            output, error = oracle.run([build(source, Path(directory)), *guard.options], guard.markdown, TIMEOUT, cpu=True)
            noticed = error or (f"{len(output)} bytes, not {len(expected)}" if output != expected else None)
            unnoticed += noticed is None
            print(f"{'noticed  ' if noticed else 'UNNOTICED'} {guard.name}: {noticed or 'same output in time'}", flush=True)
    sys.exit(1 if unnoticed else 0)


if __name__ == "__main__":
    main()
