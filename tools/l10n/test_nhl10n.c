/* Unit test for src/nhl10n.c, built standalone (no hack.h):
 *   cc -I include -DNHL10N_STANDALONE -o test_nhl10n \
 *      tools/l10n/test_nhl10n.c src/nhl10n.c
 *   ./test_nhl10n path/to/test.mo
 * The .mo is produced by tools/l10n/run_tests.sh from test-catalog.po.
 */
#define NH_L10N
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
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

/* nhl10n_vformat_tr() with a variable argument list */
static int
vtr(char *out, size_t outsz, const char *orig, const char *trans, ...)
{
    va_list ap;
    int r;

    va_start(ap, trans);
    r = nhl10n_vformat_tr(out, outsz, orig, trans, ap);
    va_end(ap);
    return r;
}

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

    /* UTF-8 cutting helpers: "سلام" is 4 x 2 bytes */
    {
        char t[64];
        const char *fa = "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85"; /* سلام */

        CHECK(nhl10n_utf8_floor(fa, 3) == 2, "floor inside a sequence");
        CHECK(nhl10n_utf8_floor(fa, 4) == 4, "floor on a boundary");
        strcpy(t, fa);
        CHECK(nhl10n_utf8_truncate(t, 5) == 4 && strlen(t) == 4,
              "truncate backs up to a lead byte");
        strcpy(t, "ab\xD8\xB3\xD9");
        CHECK(nhl10n_utf8_trim_partial(t) == 4 && !strcmp(t, "ab\xD8\xB3"),
              "trim dangling lead byte");
        strcpy(t, "ab\xE2\x81");
        CHECK(nhl10n_utf8_trim_partial(t) == 2, "trim partial 3-byte seq");
        strcpy(t, fa);
        CHECK(nhl10n_utf8_trim_partial(t) == 8, "complete text untouched");
        {
            char big[100], out[16];
            int k;

            for (k = 0; k < 40; k++)
                memcpy(big + 2 * k, "\xD9\x85", 2); /* 40 x م */
            big[80] = '\0';
            nhl10n_utf8_ellipsize(out, sizeof out, big, 80, 3);
            CHECK(nhl10n_utf8_valid(out, strlen(out))
                      && strlen(out) <= 15 && strstr(out, "..."),
                  "ellipsize keeps valid UTF-8");
            nhl10n_utf8_ellipsize(big, 16, big, 80, 3);
            CHECK(nhl10n_utf8_valid(big, strlen(big)) && strlen(big) <= 15,
                  "ellipsize in place");
        }
        CHECK(nhl10n_lang_is_rtl("fa") && nhl10n_lang_is_rtl("fa_IR")
                  && !nhl10n_lang_is_rtl("fr") && !nhl10n_lang_is_rtl("en"),
              "rtl language table");
        nhl10n_isolate(t, sizeof t, "?", NHL_ISO_LTR);
        CHECK(!strcmp(t, "?"), "no isolate in an LTR interface");
        nhl10n_set_lang("fa");
        CHECK(nhl10n_rtl(), "fa interface is rtl");
        nhl10n_isolate(t, sizeof t, "[ynq]", NHL_ISO_LTR);
        CHECK(!strcmp(t, "\xE2\x81\xA6[ynq]\xE2\x81\xA9"), "LRI..PDI");
        nhl10n_isolate(t, sizeof t, "Ali", NHL_ISO_AUTO);
        CHECK(!strcmp(t, "\xE2\x81\xA8" "Ali\xE2\x81\xA9"), "FSI..PDI");
        nhl10n_isolate(t, 12, fa, NHL_ISO_LTR);
        CHECK(nhl10n_utf8_valid(t, strlen(t)) && strlen(t) <= 11,
              "isolate truncates on a boundary");
    }

    /* round 1 (2026-12-16): numbers in ^X attribute lines */
    {
        char nb[BUFSIZ];
        const char *r;

        r = nhl10n_numtr("Your strength is 18/03.", nb, sizeof nb);
        CHECK(r && !strcmp(r, "قدرت تو 18/03 است."),
              "numtr keeps the numbers as written (18/03)");
        r = nhl10n_numtr(
            "You have 0 experience points, 20 needed to attain level 2.",
            nb, sizeof nb);
        CHECK(r && !strcmp(r, "0 امتیاز تجربه داری؛ برای سطح 2 به 20 نیاز است."),
              "numtr with positional %N$d");
        CHECK(!nhl10n_numtr("Your strength is high.", nb, sizeof nb),
              "numtr: no numbers, no lookup");
        CHECK(!nhl10n_numtr("Your wisdom is 7.", nb, sizeof nb),
              "numtr: template not in catalog");
        CHECK(!nhl10n_numtr("Bad 3 count", nb, sizeof nb),
              "numtr: incompatible template rejected");
        r = nhl10n_numtr("Your strength is 18/03.", nb, 12);
        CHECK(r && nhl10n_utf8_valid(nb, strlen(nb)) && strlen(nb) < 12,
              "numtr truncates on a character boundary");
    }

    /* an English plural ending ("potion%s") is dropped from a translation;
       the same letters elsewhere are kept */
    CHECK(vtr(buf, sizeof buf, "You see %ld potion%s.", "%ld معجون%s می‌بینی.",
              3L, "s") > 0 && !strcmp(buf, "3 معجون می‌بینی."),
          "plural ending argument dropped");
    CHECK(vtr(buf, sizeof buf, "You see %ld box%s.", "%ld جعبه%s می‌بینی.",
              2L, "es") > 0 && !strcmp(buf, "2 جعبه می‌بینی."),
          "plural ending 'es' dropped");
    CHECK(vtr(buf, sizeof buf, "Letter %s.", "حرف %s.", "s") > 0
          && !strcmp(buf, "حرف s."), "lone 's' after a space kept");

    nhl10n_unload();
    CHECK(!strcmp(nhl10n_gettext("Hello"), "Hello"), "identity after unload");
    CHECK(nhl10n_load_file("/nonexistent/file.mo") < 0, "missing file");

    printf("%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures,
           failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
