# kmark for C

kmark as a C library, for C, C++ and every language that calls C. From the root of the repository, with a C compiler:

```sh
tools/kova build --release
```

That writes `kmark.h`, `libkmark.a` and `libkmark.so` to `kova-out/release/`, beside the command. The header says what each function and constant does. Compile with `-Ikova-out/release`, and link with `-lkmark`, or with `libkmark.a -lm -pthread`. On macOS the shared library is `libkmark.dylib`, in the Python example below too. On Linux it needs glibc 2.34 or later. Pass on [`LICENSE`](../LICENSE) and [`NOTICES`](../NOTICES) with every copy of the library.

## From C

```c
#include <kmark.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    const char *markdown = "# Hello\n\nSome *text*, ~~old~~ new.\n";
    Kmark *k = kmark_new(KMARK_OPTION_GITHUB);
    int64_t len = kmark_html(k, markdown, strlen(markdown));
    if (len < 0) return 1;
    char *html = malloc(len + 1);
    kmark_text(k, html, len);
    fwrite(html, 1, len, stdout);
    free(html);
    kmark_free(k);
}
```

`kmark_parse` calls a function of yours for each block, span and text instead. `test/filter.c` writes HTML that way.

## From Python

```python
from ctypes import CDLL, c_char_p, c_int64, c_size_t, c_uint64, c_void_p, create_string_buffer

lib = CDLL("kova-out/release/libkmark.so")
lib.kmark_new.restype, lib.kmark_new.argtypes = c_void_p, [c_uint64]
lib.kmark_html.restype, lib.kmark_html.argtypes = c_int64, [c_void_p, c_char_p, c_size_t]
lib.kmark_text.restype, lib.kmark_text.argtypes = c_size_t, [c_void_p, c_void_p, c_size_t]
lib.kmark_free.restype, lib.kmark_free.argtypes = None, [c_void_p]

GITHUB = 255  # KMARK_OPTION_GITHUB of kmark.h


def to_html(markdown: str, options: int = 0) -> str:
    k = lib.kmark_new(options)
    if not k:
        raise ValueError("unknown option")
    try:
        text = markdown.encode()
        length = lib.kmark_html(k, text, len(text))
        if length < 0:
            raise ValueError(f"kmark_html: error {length}")
        html = create_string_buffer(length)
        lib.kmark_text(k, html, length)
        return html.raw.decode()
    finally:
        lib.kmark_free(k)


print(to_html("# Hello\n\nSome *text*, ~~old~~ new.\n", GITHUB), end="")
```

`ctypes` releases the interpreter's lock during a call, so threads with a converter each run at the same time.

## The manner

How this library speaks C, and how others of its family do:

- **Names.** Functions are `kmark_verb`, handles `Kmark` and `KmarkDetail`, constants `KMARK_GROUP_NAME` (`KMARK_ERROR_TOO_LARGE`, `KMARK_EVENT_ENTER`). A number, once published, keeps its meaning.
- **Handles.** What the library keeps is behind a pointer to a struct the header doesn't describe. `kmark_new` makes it and `kmark_free` frees it, on any thread; `kmark_free(NULL)` does nothing. A freed handle can't be told from a good one, so using it is as wrong as after C's `free`. A handle a callback gets is only lent, until the callback returns.
- **Text in** is a pointer and a length: no NUL at the end, any bytes, NUL and broken UTF-8 too, and NULL only if the length is 0. A length the library can't take, here 4 GiB, is an error. The library keeps no pointer to it after the call.
- **Text out** goes into the caller's buffer, never as a pointer into the library's memory. A call that makes a text keeps it in the handle and returns its length. A second call, `kmark_text(k, buf, size)`, copies what fits and returns the whole length, so it can also be asked with `NULL, 0`. It writes no NUL. The text stays until the next call that makes one. Every function that gives a text has these last two parameters and this result.
- **Errors** are negative numbers, `KMARK_ERROR_…`, in place of the length or of 0. A constructor returns NULL. If errors have messages, `…_text` gives the last one, as it does a result.
- **Options** are bits given to the constructor, and 0 is the default. An unknown bit is refused, so that a program notices a library older than its header. An option with a value gets a function of its own. Either way, what was compiled before still runs.
- **Threads.** No global state. A handle is for one thread at a time; different handles need no lock.
- **Callbacks** get the caller's `void *ctx` first. They return 0 to go on or a number above 0 to stop, and the function that called returns that; the numbers below 0 are the library's errors. They may use other handles, but not the one that called, and may not leave by `longjmp` or an exception.
- **The host's process is the host's.** The library doesn't print, exit, leave a thread running after a call, or touch signals, the locale or files. One exception: a broken rule it can see, such as a NULL handle, or a bug of its own (no text should cause one), prints one line starting with `panic:` to standard error and calls `abort`. Running out of memory or of stack ends the process too. Nothing of that can be caught, so a host that must survive runs the library in a process of its own.
- **Stack.** The header or the README says if a call needs more than the smallest threads have. kmark needs 64 KB, however deep the Markdown nests.

## Test

The library is `src/c_api/`, a module of the package. `c/test/run` builds the library and tests it from C11, C++ and Python, and with Clang's sanitizers. With md4c fetched (`tools/fetch-md4c.sh`), `tools/conformance --program "kova-out/release/filter"` tests it on the specification and against md4c. Its last group is about the files and pages `kmark` writes, which the filter doesn't, and fails.
