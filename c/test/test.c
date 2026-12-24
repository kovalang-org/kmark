// What a C program sees of kmark, and two threads at once. c/test/run builds and runs it.

#include "kmark.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

static Kmark *converter(uint64_t options) {
    Kmark *k = kmark_new(options);
    CHECK(k != NULL);
    return k;
}

static void check_html(Kmark *k, const char *markdown, const char *expected) {
    char html[1024];
    size_t len = strlen(expected);
    CHECK(kmark_html(k, markdown, strlen(markdown)) == (int64_t)len);
    CHECK(kmark_text(k, html, sizeof html) == len);
    CHECK(memcmp(html, expected, len) == 0);
}

static void test_html(void) {
    Kmark *k = converter(0);
    CHECK(kmark_text(k, NULL, 0) == 0);
    check_html(k, "a *b* ~~c~~", "<p>a <em>b</em> ~~c~~</p>\n");
    check_html(k, "# A", "<h1>A</h1>\n");
    // Bytes that aren't UTF-8, and a NUL.
    CHECK(kmark_html(k, "\xFF\0", 2) == 12);
    char html[12];
    CHECK(kmark_text(k, html, 12) == 12 && memcmp(html, "<p>\xFF\xEF\xBF\xBD</p>\n", 12) == 0);
    CHECK(kmark_html(k, NULL, 0) == 0);
    CHECK(kmark_text(k, html, 12) == 0);
    kmark_free(k);
    kmark_free(NULL);

    k = converter(KMARK_OPTION_GITHUB | KMARK_OPTION_XHTML);
    check_html(k, "~~c~~\\\nd", "<p><del>c</del><br />\nd</p>\n");
    kmark_free(k);
}

static void test_text_takes_what_fits(void) {
    Kmark *k = converter(0);
    CHECK(kmark_html(k, "abc", 3) == 11);
    CHECK(kmark_text(k, NULL, 0) == 11);
    char part[6] = "-----";
    CHECK(kmark_text(k, part, 4) == 11);
    CHECK(strcmp(part, "<p>a-") == 0);
    kmark_free(k);
}

static void test_errors(void) {
    CHECK(kmark_new(UINT64_C(1) << 63) == NULL);
    if (sizeof(size_t) > 4) {
        Kmark *k = converter(0);
        // The length is refused before the text is read.
        CHECK(kmark_html(k, "a", (size_t)UINT32_MAX + 1) == KMARK_ERROR_TOO_LARGE);
        CHECK(kmark_text(k, NULL, 0) == 0);
        check_html(k, "a", "<p>a</p>\n");
        kmark_free(k);
    }
}

typedef struct {
    char out[2048];
    size_t len;
    int stop_after;
} Log;

// Writes each event as `+106 level=1`, `-106` or `"text"`, and converts something else on the way.
static int32_t log_event(void *ctx, uint32_t event, uint32_t kind, const KmarkDetail *detail, const char *text,
                         size_t text_len) {
    static const char *const NAMES[] = {"",        " level",   " start", " tight", " mark", " offset",
                                        " columns", " align", " id",    " count", " autolink"};
    Log *log = (Log *)ctx;
    char *end = log->out + sizeof log->out;
#define PRINT(...) (log->len += (size_t)snprintf(log->out + log->len, (size_t)(end - log->out) - log->len, __VA_ARGS__))
    if (event == KMARK_EVENT_TEXT) {
        PRINT("%d\"%.*s\" ", (int)kind, (int)text_len, text);
    } else if (event == KMARK_EVENT_LEAVE) {
        PRINT("-%d ", (int)kind);
    } else {
        PRINT("+%d ", (int)kind);
        for (uint32_t which = KMARK_DETAIL_LEVEL; which <= KMARK_DETAIL_AUTOLINK; which++) {
            int64_t number = kmark_detail_number(detail, which);
            if (number >= 0) PRINT("%s=%d ", NAMES[which] + 1, (int)number);
        }
        for (uint32_t which = KMARK_DETAIL_DESTINATION; which <= KMARK_DETAIL_NAME; which++) {
            char value[64];
            size_t len = kmark_detail_text(detail, which, value, sizeof value);
            CHECK(len <= sizeof value);
            if (len > 0) PRINT("%d=%.*s ", (int)which, (int)len, value);
        }
    }
    CHECK(log->len < sizeof log->out);
#undef PRINT
    Kmark *other = converter(0);
    check_html(other, "*x*", "<p><em>x</em></p>\n");
    kmark_free(other);
    return log->stop_after > 0 && --log->stop_after == 0 ? 7 : 0;
}

static void check_events(const char *markdown, const char *expected) {
    Kmark *k = converter(KMARK_OPTION_GITHUB | KMARK_OPTION_WIKI_LINKS | KMARK_OPTION_BLANK_LINES);
    Log log = {"", 0, 0};
    CHECK(kmark_parse(k, markdown, strlen(markdown), log_event, &log) == 0);
    if (strcmp(log.out, expected) != 0) {
        fprintf(stderr, "events of %s\n%s\nexpected\n%s\n", markdown, log.out, expected);
        exit(1);
    }
    kmark_free(k);
}

static void test_events(void) {
    check_events("## a &lt;&amp;&nosuch; `b`",
                 "+100 +106 level=2 300\"a \" 300\"<\" 300\"&\" 300\"&nosuch;\" 300\" \" "
                 "+204 303\"b\" -204 -106 -100 ");
    check_events("[a](/b&auml;\\* 'c&quot;')", "+100 +109 +202 autolink=0 50=/b\xC3\xA4* 51=c\" 300\"a\" -202 -109 -100 ");
    check_events("![a](b) [[c]]", "+100 +109 +203 50=b 300\"a\" -203 300\" \" +209 50=c 300\"c\" -209 -109 -100 ");
    check_events("3) [x] a", "+100 +103 start=3 tight=1 mark=41 +104 mark=120 offset=4 300\"a\" -104 -103 -100 ");
    check_events("* a", "+100 +102 tight=1 mark=42 +104 300\"a\" -104 -102 -100 ");
    check_events("~~~ c x\nd\n~~~", "+100 +107 mark=126 52=c x 53=c 303\"d\n\" -107 -100 ");
    check_events("|a|b|\n|:-:|-|", "+100 +110 columns=2 +111 +113 +114 align=2 300\"a\" -114 +114 align=0 300\"b\" -114 "
                                   "-113 -111 -110 -100 ");
    check_events("> [!TIP]\n> a", "+100 +118 55=tip +109 300\"a\" -109 -118 -100 ");
    check_events("a[^n]\n\n[^n]: b", "+100 +109 300\"a\" +214 id=1 count=1 54=n -214 -109 +119 count=1 -119 "
                                     "+116 +117 id=1 count=1 54=n 300\"b\" -117 -116 -100 ");
}

static void test_events_stop(void) {
    Kmark *k = converter(0);
    Log log = {"", 0, 2};
    CHECK(kmark_parse(k, "a", 1, log_event, &log) == 7);
    CHECK(strcmp(log.out, "+100 +109 ") == 0);
    kmark_free(k);
}

// Each thread makes a converter, uses it many times and frees one the other thread made.
static void *work(void *own) {
    Kmark *k = converter(KMARK_OPTION_GITHUB);
    for (int i = 0; i < 2000; i++) {
        check_html(k, "| a |\n|---|\n| *b* |", "<table>\n<thead>\n<tr>\n<th>a</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n"
                                              "<td><em>b</em></td>\n</tr>\n</tbody>\n</table>\n");
        check_html(k, "[x]\n\n[x]: /u", "<p><a href=\"/u\">x</a></p>\n");
        Log log = {"", 0, 0};
        if (i % 100 == 0) CHECK(kmark_parse(k, "a", 1, log_event, &log) == 0);
    }
    kmark_free((Kmark *)own);
    return k;
}

static void test_threads(void) {
    pthread_t threads[2];
    void *made[2];
    for (int i = 0; i < 2; i++) CHECK(pthread_create(&threads[i], NULL, work, converter(0)) == 0);
    for (int i = 0; i < 2; i++) CHECK(pthread_join(threads[i], &made[i]) == 0);
    for (int i = 0; i < 2; i++) kmark_free((Kmark *)made[i]);
}

int main(void) {
    test_html();
    test_text_takes_what_fits();
    test_errors();
    test_events();
    test_events_stop();
    test_threads();
    puts("ok");
    return 0;
}
