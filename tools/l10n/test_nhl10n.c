/* Unit test for src/nhl10n.c, built standalone (no hack.h):
 *   cc -I include -DNHL10N_STANDALONE -o test_nhl10n \
 *      tools/l10n/test_nhl10n.c src/nhl10n.c
 *   ./test_nhl10n path/to/test.mo
 * The .mo is produced by tools/l10n/run_tests.sh from test-catalog.po.
 */
#define NH_L10N
#include <stdio.h>
#include <string.h>
#include "nhl10n.h"

static int failures = 0;

#define CHECK(cond, what)                                                  \
    do {                                                                   \
        if (!(cond)) {                                                     \
            failures++;                                                    \
            printf("FAIL: %s\n", what);                                    \
        } else {                                                           \
            printf("ok:   %s\n", what);                                    \
        }                                                                  \
    } while (0)

int
main(int argc, char **argv)
{
    char buf[256];
    long loaded, bad_utf8, bad_fmt;
    int n;

    if (argc < 2) {
        fprintf(stderr, "usage: %s catalog.mo\n", argv[0]);
        return 2;
    }

    /* format compatibility checker */
    CHECK(nhl10n_formats_compatible("You see %s.", "%s را می‌بینی."),
          "same single %s");
    CHECK(nhl10n_formats_compatible("%s hits %s!", "%2$s را %1$s می‌زند!"),
          "positional reorder accepted");
    CHECK(!nhl10n_formats_compatible("%s has %d", "%d %s"),
          "type swap rejected");
    CHECK(!nhl10n_formats_compatible("%s", "%s %s"), "extra arg rejected");
    CHECK(!nhl10n_formats_compatible("%s", "%n"), "%n rejected");
    CHECK(nhl10n_formats_compatible("%ld gold", "%ld طلا"), "%ld kept");
    CHECK(!nhl10n_formats_compatible("%ld gold", "%d طلا"),
          "%ld vs %d rejected");
    CHECK(nhl10n_formats_compatible("100%% sure %s", "%s صد در صد"),
          "%% ignored");
    CHECK(!nhl10n_formats_compatible("%1$s %s", "%1$s %s"),
          "mixed positional rejected");
    CHECK(!nhl10n_formats_compatible("%s %s", "%2$s"),
          "positional gap rejected");

    /* UTF-8 validator */
    CHECK(nhl10n_utf8_valid("سلام", strlen("سلام")), "valid Persian");
    CHECK(!nhl10n_utf8_valid("\xC0\xAF", 2), "overlong rejected");
    CHECK(!nhl10n_utf8_valid("\xED\xA0\x80", 3), "surrogate rejected");
    CHECK(!nhl10n_utf8_valid("\xD8", 1), "truncated rejected");

    /* nothing loaded: identity */
    CHECK(!strcmp(nhl10n_gettext("Hello"), "Hello"),
          "identity before load (NETHACK_LANG unset)");

    n = nhl10n_load_file(argv[1]);
    CHECK(n > 0, "catalog loaded");
    nhl10n_stats(&loaded, &bad_utf8, &bad_fmt);
    printf("      loaded=%ld bad_utf8=%ld\n", loaded, bad_utf8);

    CHECK(!strcmp(nhl10n_gettext("Hello"), "سلام"), "plain lookup");
    CHECK(!strcmp(nhl10n_gettext("Not in catalog"), "Not in catalog"),
          "missing -> English");
    CHECK(!strcmp(nhl10n_pgettext("monster name", "newt"),
                  "سمندر آبی"), "msgctxt lookup");
    CHECK(!strcmp(nhl10n_gettext("newt"), "newt"),
          "context-less key does not hit context entry");
    snprintf(buf, sizeof buf, nhl10n_fmt("You see %s."), "a newt");
    CHECK(!strcmp(buf, "a newt را می‌بینی."), "format translated");
    CHECK(!strcmp(nhl10n_fmt("You have %d gold."), "You have %d gold."),
          "format with mismatched translation falls back to English");
    CHECK(!strcmp(nhl10n_gettext("Bad utf8"), "Bad utf8"),
          "invalid UTF-8 translation ignored");
    nhl10n_stats(&loaded, &bad_utf8, &bad_fmt);
    CHECK(bad_fmt == 1 && bad_utf8 == 1, "rejection counters");

    nhl10n_unload();
    CHECK(!strcmp(nhl10n_gettext("Hello"), "Hello"), "identity after unload");
    CHECK(nhl10n_load_file("/nonexistent/file.mo") < 0, "missing file");

    printf("%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures,
           failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
