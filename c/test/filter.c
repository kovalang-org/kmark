// Markdown from standard input to HTML on standard output, with md2html's options, for the tools that compare
// converters: `tools/conformance --program "kova-out/release/filter"`. `--events` writes the HTML from the events
// instead, for CommonMark alone, to test them on the specification.

#include "kmark.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct {
    const char *name;
    uint64_t option;
} OPTIONS[] = {
    {"--commonmark", 0},
    {"--gfm", KMARK_OPTION_GITHUB},
    {"--github", KMARK_OPTION_GITHUB},
    {"--fadmonitions", KMARK_OPTION_ADMONITIONS},
    {"--fcollapse-whitespace", KMARK_OPTION_COLLAPSE_WHITESPACE},
    {"--ffootnotes", KMARK_OPTION_FOOTNOTES},
    {"--fhard-soft-breaks", KMARK_OPTION_HARD_BREAKS},
    {"--fhighlight", KMARK_OPTION_HIGHLIGHT},
    {"--finsert", KMARK_OPTION_INSERT},
    {"--flatex-math", KMARK_OPTION_MATH},
    {"--fpermissive-atx-headers", KMARK_OPTION_PERMISSIVE_HEADINGS},
    {"--fpermissive-email-autolinks", KMARK_OPTION_EMAIL_AUTOLINKS},
    {"--fpermissive-url-autolinks", KMARK_OPTION_URL_AUTOLINKS},
    {"--fpermissive-www-autolinks", KMARK_OPTION_WWW_AUTOLINKS},
    {"--fpermissive-autolinks",
     KMARK_OPTION_EMAIL_AUTOLINKS | KMARK_OPTION_URL_AUTOLINKS | KMARK_OPTION_WWW_AUTOLINKS},
    {"--fpreserve-blank-lines", KMARK_OPTION_BLANK_LINES},
    {"--fspoilers", KMARK_OPTION_SPOILERS},
    {"--fstrikethrough", KMARK_OPTION_STRIKETHROUGH},
    {"--fsubscripts", KMARK_OPTION_SUBSCRIPTS},
    {"--fsuperscripts", KMARK_OPTION_SUPERSCRIPTS},
    {"--ftables", KMARK_OPTION_TABLES},
    {"--ftasklists", KMARK_OPTION_TASK_LISTS},
    {"--funderline", KMARK_OPTION_UNDERLINE},
    {"--fwiki-links", KMARK_OPTION_WIKI_LINKS},
    {"--fno-html-blocks", KMARK_OPTION_NO_HTML_BLOCKS},
    {"--fno-html-spans", KMARK_OPTION_NO_HTML_SPANS},
    {"--fno-html", KMARK_OPTION_NO_HTML_BLOCKS | KMARK_OPTION_NO_HTML_SPANS},
    {"--fno-indented-code", KMARK_OPTION_NO_INDENTED_CODE},
    {"--fverbatim-entities", KMARK_OPTION_VERBATIM_ENTITIES},
    {"--xhtml", KMARK_OPTION_XHTML},
};

static void fail(const char *message) {
    fprintf(stderr, "filter: %s\n", message);
    exit(1);
}

static void *allocate(void *old, size_t size) {
    void *memory = realloc(old, size + 1);
    if (memory == NULL) fail("no memory");
    return memory;
}

static void print_escaped(const char *text, size_t len) {
    for (size_t i = 0; i < len; i++) {
        switch (text[i]) {
        case '&': fputs("&amp;", stdout); break;
        case '<': fputs("&lt;", stdout); break;
        case '>': fputs("&gt;", stdout); break;
        case '"': fputs("&quot;", stdout); break;
        default: putchar(text[i]);
        }
    }
}

static void print_url(const char *text, size_t len) {
    for (size_t i = 0; i < len; i++) {
        unsigned char byte = (unsigned char)text[i];
        if (byte >= 0x80 || byte <= ' ' || strchr("\"<>[]\\^`{|}'", byte) != NULL) {
            printf("%%%02X", byte);
        } else {
            print_escaped(text + i, 1);
        }
    }
}

// A detail's text, which the caller frees.
static char *detail_text(const KmarkDetail *detail, uint32_t which, size_t *len) {
    *len = kmark_detail_text(detail, which, NULL, 0);
    char *text = (char *)allocate(NULL, *len);
    kmark_detail_text(detail, which, text, *len);
    return text;
}

static void print_attribute(const char *before, const KmarkDetail *detail, uint32_t which) {
    size_t len;
    char *text = detail_text(detail, which, &len);
    if (len > 0 || which == KMARK_DETAIL_DESTINATION) {
        fputs(before, stdout);
        if (which == KMARK_DETAIL_DESTINATION) {
            print_url(text, len);
        } else {
            print_escaped(text, len);
        }
        putchar('"');
    }
    free(text);
}

static const char *tag_of(uint32_t kind) {
    switch (kind) {
    case KMARK_BLOCK_QUOTE: return "blockquote";
    case KMARK_BLOCK_UNORDERED_LIST: return "ul";
    case KMARK_BLOCK_ORDERED_LIST: return "ol";
    case KMARK_BLOCK_LIST_ITEM: return "li";
    case KMARK_BLOCK_PARAGRAPH: return "p";
    case KMARK_SPAN_EMPHASIS: return "em";
    case KMARK_SPAN_STRONG: return "strong";
    case KMARK_SPAN_CODE: return "code";
    case KMARK_SPAN_LINK: return "a";
    default: return NULL;
    }
}

// `ctx` counts the images it is inside of.
static int32_t on_event(void *ctx, uint32_t event, uint32_t kind, const KmarkDetail *detail, const char *text,
                        size_t text_len) {
    int *images = (int *)ctx;
    const char *tag = tag_of(kind);
    if (kind == KMARK_SPAN_IMAGE) {
        if (event == KMARK_EVENT_ENTER && (*images)++ == 0) {
            print_attribute("<img src=\"", detail, KMARK_DETAIL_DESTINATION);
            fputs(" alt=\"", stdout);
        } else if (event == KMARK_EVENT_LEAVE && --*images == 0) {
            putchar('"');
            print_attribute(" title=\"", detail, KMARK_DETAIL_TITLE);
            putchar('>');
        }
    } else if (event == KMARK_EVENT_TEXT) {
        if (kind == KMARK_TEXT_HTML && *images == 0) {
            fwrite(text, 1, text_len, stdout);
        } else if (kind == KMARK_TEXT_HARD_BREAK && *images == 0) {
            fputs("<br>\n", stdout);
        } else {
            print_escaped(text, text_len);
        }
    } else if (*images > 0 || kind == KMARK_BLOCK_DOCUMENT || kind == KMARK_BLOCK_HTML) {
        // An image's description has no tags.
    } else if (kind == KMARK_BLOCK_HEADING) {
        printf(event == KMARK_EVENT_ENTER ? "<h%d>" : "</h%d>\n", (int)kmark_detail_number(detail, KMARK_DETAIL_LEVEL));
    } else if (kind == KMARK_BLOCK_THEMATIC_BREAK) {
        if (event == KMARK_EVENT_ENTER) fputs("<hr>\n", stdout);
    } else if (kind == KMARK_BLOCK_CODE) {
        if (event == KMARK_EVENT_LEAVE) {
            fputs("</code></pre>\n", stdout);
        } else {
            fputs("<pre><code", stdout);
            print_attribute(" class=\"language-", detail, KMARK_DETAIL_LANGUAGE);
            putchar('>');
        }
    } else if (tag == NULL) {
        return 1;
    } else if (event == KMARK_EVENT_LEAVE) {
        printf(kind < 200 ? "</%s>\n" : "</%s>", tag);
    } else {
        printf("<%s", tag);
        if (kind == KMARK_SPAN_LINK) {
            print_attribute(" href=\"", detail, KMARK_DETAIL_DESTINATION);
            print_attribute(" title=\"", detail, KMARK_DETAIL_TITLE);
        }
        int64_t start = kmark_detail_number(detail, KMARK_DETAIL_START);
        if (start >= 0 && start != 1) printf(" start=\"%d\"", (int)start);
        fputs(kind < 200 && kind != KMARK_BLOCK_PARAGRAPH && kind != KMARK_BLOCK_LIST_ITEM ? ">\n" : ">", stdout);
    }
    return 0;
}

int main(int argc, char **argv) {
    uint64_t options = KMARK_OPTION_SKIP_BOM;
    int events = 0;
    for (int i = 1; i < argc; i++) {
        size_t known = 0;
        if (strcmp(argv[i], "--events") == 0) {
            events = 1;
            continue;
        }
        while (known < sizeof OPTIONS / sizeof *OPTIONS && strcmp(argv[i], OPTIONS[known].name) != 0) known++;
        if (known == sizeof OPTIONS / sizeof *OPTIONS) fail("unknown option");
        options |= OPTIONS[known].option;
    }

    char *markdown = NULL;
    size_t len = 0, got;
    do {
        markdown = (char *)allocate(markdown, len + 65536);
        got = fread(markdown + len, 1, 65536, stdin);
        len += got;
    } while (got > 0);

    Kmark *k = kmark_new(options);
    if (k == NULL) fail("kmark_new knows an option less than kmark.h");
    if (events) {
        int images = 0;
        if (kmark_parse(k, markdown, len, on_event, &images) != 0) fail("an event it can't write");
    } else {
        int64_t html_len = kmark_html(k, markdown, len);
        if (html_len < 0) fail("kmark_html failed");
        char *html = (char *)allocate(NULL, (size_t)html_len);
        kmark_text(k, html, (size_t)html_len);
        fwrite(html, 1, (size_t)html_len, stdout);
        free(html);
    }
    kmark_free(k);
    free(markdown);
    return fflush(stdout) == 0 ? 0 : 1;
}
