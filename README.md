# kmark

**A markdown parser in pure Kova, 2.12x faster than md4c, with a C ABI.**

CommonMark by default, with the same HTML as md4c on its test suites. `--github` adds tables, task lists, strikethrough, autolinks, footnotes and admonitions. Like md4c, kmark passes through raw HTML and URLs such as `javascript:`. Sanitise the output if you don't trust the input.

## Quick Start

### CLI

Install `kmark` in `~/.local/bin`:

```sh
curl -fsSL https://raw.githubusercontent.com/kovalang-org/kmark/main/install.sh | sh
```

Then, use it:

```sh
printf '~~Draft~~ Final\n' | kmark --github
# <p><del>Draft</del> Final</p>
```

### C Library

Each [release](https://github.com/kovalang-org/kmark/releases) has a `kmark-<version>-<platform>.tar.gz` archive with `kmark.h`, static and shared libraries and a `pkg-config` file. You can link it without installing Kova.

```sh
v=0.2.2 p=linux-x86_64   # or linux-arm64, macos-arm64
d=kmark-$v-$p
curl -fLO https://github.com/kovalang-org/kmark/releases/download/v$v/$d.tar.gz
curl -fLO https://github.com/kovalang-org/kmark/releases/download/v$v/SHA256SUMS
sha256sum --ignore-missing -c SHA256SUMS   # macOS: shasum -a 256 --ignore-missing -c SHA256SUMS
tar xzf "$d.tar.gz"
```

Save this as `main.c`:

```c
#include <kmark.h>
#include <stdio.h>

int main(void) {
    const char md[] = "~~Draft~~ Final";
    char html[128];
    Kmark *k = kmark_new(KMARK_OPTION_GITHUB);
    if (!k) return 1;
    int64_t n = kmark_html(k, md, sizeof md - 1);
    if (n >= 0) kmark_text(k, html, sizeof html);
    kmark_free(k);
    if (n < 0 || n > (int64_t)sizeof html) return 1;
    fwrite(html, 1, n, stdout);
}
```

```sh
cc -std=c11 -I"$d" main.c "$d/libkmark.a" -lm -pthread -o app
./app
```

`kmark_html` returns the length before you supply a buffer. `kmark_text` copies the bytes without a trailing NUL. For callbacks, use `kmark_parse`. See the [C guide](c/README.md).

### From Kova

In a Kova v0.3.3 package, add the dependency, save the example as `src/main.kova` and run `kova run`.

```sh
kova add https://github.com/kovalang-org/kmark@0.2.2
```

```kova
import kmark
import std
import std::stdout

fn main(io: std::Io) !std::IoError {
    let html: String = kmark::to_html("~~Draft~~ Final", kmark::GITHUB, kmark::HtmlOptions{ .. })
    try stdout::print(html, io)
}
```

Use `html_parts` to write the HTML a piece at a time, or implement `Handler` to collect just the parts you want.

## Benchmarks

We measured kmark 0.2.2 with Kova 0.3.3 and bmd with Blood 0.0.26 on 29 December 2026, and the other programs on 27 December. Median of three measurements on an AMD Ryzen 5 8600G running Linux. Wall time with 4 CPUs allowed for builds and 1 CPU for runs. To run them yourself, use [`bench/build_vs_run`](https://github.com/kovalang-org/kova/tree/main/bench/build_vs_run) in the Kova repository.

<p align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pareto-dark.svg">
  <img src="docs/pareto-light.svg" width="640" alt="Release build and run speeds by wall time (4 CPUs to build, 1 CPU to run) relative to md4c. Figures in the table below.">
</picture>
</p>

Further right means faster to build and higher means faster to run, both relative to md4c (C) on logarithmic scales.

The input is [cmark's benchmark](https://github.com/commonmark/cmark): 11 MB of *Pro Git* in all its translations. Run time is the total wall time for 25 conversions to HTML, each in a fresh process. All six programs passed the output check.

| Program | Language | Build wall time | Run wall time | Compile memory |
| --- | --- | ---: | ---: | ---: |
| **kmark** | Kova | **0.0683 s** (1×) | **0.317 s** (1×) | **63 MB** (1×) |
| [bmd](https://github.com/anomalyco/blood) | Blood | 3.28 s (48×) | 0.431 s (1.36×) | 340 MB (5.42×) |
| [md4c](https://github.com/mity/md4c) | C | 2.01 s (29.4×) | 0.672 s (2.12×) | 105 MB (1.67×) |
| [pulldown-cmark](https://github.com/pulldown-cmark/pulldown-cmark) (`simd`) | Rust | 4.82 s (70.5×) | 0.731 s (2.31×) | 251 MB (3.99×) |
| [md4x](https://github.com/unjs/md4x) | Zig | 7.74 s (113×) | 0.847 s (2.68×) | 243 MB (3.87×) |
| [goldmark](https://github.com/yuin/goldmark) | Go | 0.567 s (8.3×) | 1.53 s (4.83×) | 96 MB (1.53×) |

Lower is better; in brackets, how many times kmark's. Compile time is a clean release build, and compile memory the peak of its largest process. CMake's configure step isn't counted.

## Compatibility

kmark passes all 652 examples of CommonMark 0.31.2 and produces byte-for-byte identical HTML on md4c's test suites. Where md4c differs from the spec outside those examples, kmark follows md4c. For instance, `[foo ]` doesn't match a definition of `[foo]`.

There's no syntax tree or UTF-16 build. The C API is kmark's own. With `--full-html`, the generator tag says `kmark` rather than `md2html`. See [PORTING.md](PORTING.md) for the other differences and limits.

## Credits

kmark is a port of Martin Mitáš's [md4c](https://github.com/mity/md4c/tree/f9e5eb232b95b737373ae706648cb75bd259ed1a), including its HTML renderer and character tables. Like md4c, it records offsets into the original text and reuses its buffers. [Blood's Markdown parser](https://github.com/anomalyco/blood/tree/v0.0.19/pkg/md) suggested scanning plain text in blocks and telling the renderer when it needs no escaping.

## Status

The APIs may change before 1.0. Releases cover Linux (x86-64 and arm64) and macOS 15 or later (Apple silicon). The C library needs glibc 2.34 or later on Linux.

Found a bug? Open an issue with the version, your platform, the smallest input that shows it, and what you expected.

### Build From Source

You need a C compiler and [Kova](https://github.com/kovalang-org/kova) v0.3.3. From the repository root:

```sh
curl -fsSL https://raw.githubusercontent.com/kovalang-org/kova/v0.3.3/install.sh | KOVA_VERSION=0.3.3 sh
tools/kova build --release
tools/kova test --release
```

The build writes the command, header and libraries to `kova-out/release/`. To compare kmark with md4c's `md2html`, run `tools/fetch-md4c.sh` once (it needs Git, CMake, Make and a C compiler), then `tools/conformance`.

## License

[MIT](LICENSE). Include [NOTICES](NOTICES) when redistributing the command or libraries.
