"""What tools/conformance, tools/differential and tools/slow_inputs.py share: running a converter, md4c's suites, diffs."""

import difflib
import importlib.util
import re
import resource
import shlex
import signal
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MD4C_DIR = ROOT / "upstream/md4c"
MD2HTML = MD4C_DIR / "build/md2html/md2html"
KMARK = ROOT / "kova-out/release/kmark"

EXTENSIONS = """--fadmonitions --fcollapse-whitespace --ffootnotes --fhard-soft-breaks --fhighlight --finsert --flatex-math
    --fpermissive-atx-headers --fpermissive-email-autolinks --fpermissive-url-autolinks --fpermissive-www-autolinks
    --fpreserve-blank-lines --fspoilers --fstrikethrough --fsubscripts --fsuperscripts --ftables --ftasklists --funderline
    --fwiki-links""".split()
SUPPRESSIONS = "--fno-html-blocks --fno-html-spans --fno-indented-code".split()
RENDERING = "--fverbatim-entities --xhtml".split()


def add_program_arguments(parser):
    parser.add_argument("--program", default=shlex.quote(str(KMARK)), metavar="COMMAND",
                        help="converter to test, with any arguments (default: kova-out/release/kmark)")
    parser.add_argument("--md2html", default=shlex.quote(str(MD2HTML)), metavar="COMMAND",
                        help="converter to compare with (default: the one tools/fetch-md4c.sh builds)")


def check_programs(args):
    """Turn both commands into argument lists; exit 2 if one can't run."""
    if not MD2HTML.exists():
        fail_usage("upstream/md4c is missing or not built; run tools/fetch-md4c.sh")
    for name, hint in (("md2html", "run tools/fetch-md4c.sh"), ("program", "run tools/kova build --release cmd/kmark")):
        command = shlex.split(getattr(args, name))
        setattr(args, name, command)
        error = run(command, b"x\n", 10)[1]
        if error:
            fail_usage(f"{shlex.join(command)}: {error} on the input `x`; {hint}?")


def fail_usage(message):
    print(f"{Path(sys.argv[0]).name}: {message}", file=sys.stderr)
    sys.exit(2)


def run(command, markdown, timeout, cpu=False):
    """Return (output, error): error is None, or how the program failed.

    With `cpu`, `timeout` is seconds of processor time, so that a busy machine doesn't make a fast program slow.
    """
    limit = None
    if cpu:
        def limit():
            resource.setrlimit(resource.RLIMIT_CPU, (timeout, timeout + 1))
    try:
        done = subprocess.run(command, input=markdown, capture_output=True, preexec_fn=limit,
                              timeout=timeout * 20 if cpu else timeout)
    except subprocess.TimeoutExpired:
        return b"", f"no answer in {timeout * 20 if cpu else timeout:g} s"
    except OSError as e:
        return b"", e.strerror
    if done.returncode == 0:
        return done.stdout, None
    if done.returncode == -signal.SIGXCPU:
        return b"", f"no answer in {timeout:g} s of processor time"
    if done.returncode < 0:
        how = f"killed by {signal.Signals(-done.returncode).name}"
    else:
        how = f"exit status {done.returncode}"
    message = done.stderr.decode(errors="backslashreplace").strip()
    return done.stdout, how + (": " + message[:500] if message else "")


def md4c_module(name):
    """A script of md4c's test/. Some have a `-` in their name, and some read sys.argv when imported."""
    argv, path = sys.argv, sys.path
    sys.argv, sys.path = [name], [str(MD4C_DIR / "test"), *path]
    try:
        spec = importlib.util.spec_from_file_location(name.replace("-", "_"), MD4C_DIR / f"test/{name}.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    finally:
        sys.argv, sys.path = argv, path


def suites():
    """The names of the files with examples: spec.txt, an extension's spec-….txt, regressions.txt, coverage.txt."""
    return sorted(path.name for path in (MD4C_DIR / "test").glob("*.txt"))


def examples(name):
    """The examples of md4c's test/<name>, as its own test script reads them; `options` is a list of arguments."""
    tests = md4c_module("run-testsuite").get_tests(str(MD4C_DIR / "test" / name))
    for test in tests:
        test["options"] = test["cmdline_options"].split()
    return tests


def entities():
    return re.findall(r'\{ "(&\w+;)", \{', (MD4C_DIR / "src/entity.c").read_text())


def visible(data):
    """Bytes as one line of text. A byte that isn't UTF-8 is `\\xff`, a character that doesn't show `\\u00a0`."""
    def show(c):
        if c.isprintable():
            return c
        return {"\n": "\\n", "\r": "\\r", "\t": "\\t"}.get(c, f"\\u{ord(c):04x}" if c < "\U00010000" else f"\\U{ord(c):08x}")
    return "".join(map(show, data.replace(b"\\", b"\\\\").decode("utf-8", "backslashreplace")))


def command_line(command, markdown):
    """A line for a shell that gives `markdown` to `command`."""
    text = "".join(chr(b) if 0x20 <= b < 0x7F and chr(b) not in "'\\%" else {0x25: "%%", 0x0A: "\\n"}.get(b, f"\\{b:03o}")
                   for b in markdown)
    return f"printf -- '{text}' | {shlex.join(command)}"


def diff(expected, actual, names=("expected", "actual"), context=2, limit=16, width=160):
    """A unified diff around the first difference, cut to `limit` lines a side and `width` characters a line."""
    old, new = expected.split(b"\n"), actual.split(b"\n")
    first = next((i for i, (a, b) in enumerate(zip(old, new)) if a != b), min(len(old), len(new)))
    column = 0
    if first < len(old) and first < len(new):
        a, b = old[first], new[first]
        column = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    # A long line (some inputs give one of 100 KB) is shown from shortly before the first difference.
    skip = max(0, column - width // 2) if column > width * 2 // 3 else 0

    def window(lines):
        shown = []
        for line in lines[max(0, first - context):first + limit]:
            text = visible(line[skip:skip + width])
            shown.append(("…" if skip else "") + text + ("…" if len(line) > skip + width else ""))
        return shown

    out = [f"first difference: line {first + 1}, byte {column + 1}; "
           f"{len(expected)} bytes {names[0]}, {len(actual)} bytes {names[1]}"]
    out += list(difflib.unified_diff(window(old), window(new), *names, n=context, lineterm=""))
    return "\n".join(line for line in out if not line.startswith("@@"))
