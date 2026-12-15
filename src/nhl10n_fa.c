/* NetHack-FA 5.0.0	nhl10n_fa.c	Persian noun-phrase grammar          */
/* Copyright (c) NetHack-FA contributors, 2026.                          */
/* NetHack may be freely redistributed.  See license for details.        */

/*
 * Display-time noun phrases for a Persian user interface (NH_L10N only).
 *
 * objnam.c and do_name.c build English noun phrases ("an uncursed +1 long
 * sword (weapon in hand)", "your little dog").  When the loaded catalog
 * is Persian (nhfa_on()), they call into this file instead, which builds
 * the same information as a Persian phrase:
 *
 *   - no definite article; indefinite «یک X» from the template "a %s";
 *   - the noun stays singular after a numeral: «۲ خنجر» (digits U+06F0..);
 *     without a numeral the head noun takes the plural «‌ها» (with ZWNJ;
 *     «‌های» when modifiers follow: «شمشیرهای بلند»);
 *   - modifiers follow the noun (ezafe order): name, erosion, BUC,
 *     enchantment, then «به نام …», then parenthesised states;
 *   - possession follows the noun: «شمشیر تو» (template "your %s").
 *
 * All words come from the catalog (msgctxt "noun phrase", "object
 * adjective", "object status", "monster phrase" ...), written below as
 * NHL_P("ctx", "English") so tools/l10n/extract.py collects them into
 * grammar.pot.  A missing translation falls back to the English word, so
 * the result is never empty.  Templates are filled by nhfa_fill(), which
 * understands only %s and %N$s, so the translator can reorder arguments.
 *
 * Nothing here changes game state beyond what xname()/doname() already
 * do; object and monster names stay English inside the engine (lookups,
 * wishing, bones, save files, record/xlogfile through killer_xname()).
 */

#include "hack.h"
#include "nhl10n.h"
#include "nhl10n_fa.h"

#ifdef NH_L10N

static int fa_suspended = 0;

/* same test as objnam.c: gems shown as "<name> stone" */
#define GemStone(typ)                                                  \
    (typ == FLINT                                                      \
     || (objects[typ].oc_material == GEMSTONE                          \
         && (typ != DILITHIUM_CRYSTAL && typ != RUBY && typ != DIAMOND \
             && typ != SAPPHIRE && typ != BLACK_OPAL && typ != EMERALD \
             && typ != OPAL)))

/* Persian grammar active?  (catalog loaded, language "fa") */
boolean
nhfa_on(void)
{
    const char *l;

    if (fa_suspended)
        return FALSE;
    l = nhl10n_lang();
    return (l[0] == 'f' && l[1] == 'a' && (!l[2] || l[2] == '_'
                                           || l[2] == '-'));
}

/* temporarily force English noun phrases (records, death reasons) */
void
nhfa_suspend(boolean on)
{
    if (on)
        fa_suspended++;
    else if (fa_suspended > 0)
        fa_suspended--;
}

/* does s contain non-ASCII bytes (i.e. already Persian text)? */
boolean
nhfa_is_local(const char *s)
{
    for (; s && *s; s++)
        if ((unsigned char) *s >= 0x80)
            return TRUE;
    return FALSE;
}

/* ------------------------------------------------------------------ */
/* small string helpers                                               */

/* fill a template that uses only %s / %N$s (N = 1..3) */
char *
nhfa_fill(char *out, size_t outsz, const char *tmpl,
        const char *a1, const char *a2, const char *a3)
{
    const char *args[3];
    size_t k = 0;
    int next = 0;
    const char *t;

    args[0] = a1 ? a1 : "", args[1] = a2 ? a2 : "", args[2] = a3 ? a3 : "";
    for (t = tmpl; *t && k + 1 < outsz; t++) {
        const char *ins = 0;

        if (*t == '%') {
            if (t[1] == 's') {
                ins = args[next < 3 ? next : 2];
                next++;
                t++;
            } else if (t[1] >= '1' && t[1] <= '3' && t[2] == '$'
                       && t[3] == 's') {
                ins = args[t[1] - '1'];
                t += 3;
            } else if (t[1] == '%') {
                out[k++] = '%';
                t++;
                continue;
            }
        }
        if (ins) {
            size_t n = strlen(ins);

            if (k + n >= outsz)
                n = nhl10n_utf8_floor(ins, outsz - 1 - k);
            (void) memcpy(out + k, ins, n);
            k += n;
        } else {
            out[k++] = *t;
        }
    }
    out[k] = '\0';
    (void) nhl10n_utf8_trim_partial(out);
    return out;
}

/* append " word" */
static void
np_add(char *buf, size_t bufsz, const char *word)
{
    size_t k = strlen(buf), n;

    if (!word || !*word)
        return;
    if (k && k + 1 < bufsz)
        buf[k++] = ' ', buf[k] = '\0';
    n = strlen(word);
    if (k + n >= bufsz)
        n = nhl10n_utf8_floor(word, bufsz - 1 - k);
    (void) memcpy(buf + k, word, n);
    buf[k + n] = '\0';
}

#define ZWNJ "\xE2\x80\x8C"
#define FA_HA "\xD9\x87\xD8\xA7"      /* ها */
#define FA_YEH "\xDB\x8C"             /* ی */
#define FA_HAMZA_ABOVE "\xD9\x94"     /* U+0654 (ezafe on final ه) */

/*
 * Persian plural of a noun phrase: the head (first word) takes «‌ها»,
 * and «‌های» when other words follow (ezafe), e.g.
 *   «شمشیر بلند» -> «شمشیرهای بلند», «طومار» -> «طومارها».
 * Already plural heads (ending in «ها») are left alone.  ZWNJ is always
 * used, so final letters never join «ها».
 */
char *
nhfa_plural(char *out, size_t outsz, const char *str)
{
    const char *sp = strchr(str, ' ');
    size_t hl = sp ? (size_t) (sp - str) : strlen(str);
    char head[BUFSZ];

    if (hl >= sizeof head)
        hl = sizeof head - 1;
    (void) memcpy(head, str, hl);
    head[hl] = '\0';
    /* drop a written ezafe (U+0654) from the head before the suffix */
    if (hl >= 2 && !strcmp(head + hl - 2, FA_HAMZA_ABOVE))
        head[hl - 2] = '\0', hl -= 2;
    if (hl >= 4 && !strcmp(head + hl - 4, FA_HA)) {
        (void) strncpy(out, str, outsz - 1);
        out[outsz - 1] = '\0';
        return out;
    }
    (void) snprintf(out, outsz, "%s" ZWNJ FA_HA "%s%s", head,
                    sp ? FA_YEH : "", sp ? sp : "");
    (void) nhl10n_utf8_trim_partial(out);
    return out;
}

/* digits for counts, charges, prices */
static char *
np_num(char *buf, size_t bufsz, long n)
{
    return nhl10n_fa_number(buf, bufsz, n);
}

/* signed enchantment as an LTR isolate so the sign stays in front */
static char *
np_signed(char *buf, size_t bufsz, int n)
{
    char d[24], s[32];

    (void) np_num(d, sizeof d, (long) (n < 0 ? -n : n));
    Sprintf(s, "%c%s", n < 0 ? '-' : '+', d);
    return nhl10n_isolate(buf, bufsz, s, NHL_ISO_LTR);
}

/* ------------------------------------------------------------------ */
/* names                                                              */

/* translated object name / appearance; English when untranslated */
const char *
nhfa_oname(int oclass, const char *en, boolean appearance)
{
    const char *t = 0;

    if (!en || !*en)
        return en;
    if (oclass == SPBOOK_CLASS)
        t = nhl10n_pgettext_opt(appearance ? "spellbook appearance"
                                           : "spell name", en);
    if (!t && oclass == SCROLL_CLASS && appearance)
        t = nhl10n_pgettext_opt("scroll label", en);
    if (!t)
        t = nhl10n_pgettext_opt(appearance ? "object appearance"
                                           : "object name", en);
    if (!t) /* names shared between the two contexts */
        t = nhl10n_pgettext_opt(appearance ? "object name"
                                           : "object appearance", en);
    if (!t)
        t = nhl10n_pgettext_opt("artifact name", en);
    return t ? t : en;
}

/* translated monster species name for a gender (MALE/FEMALE/NEUTRAL) */
const char *
nhfa_pmname(struct permonst *pm, int mgender)
{
    const char *en, *t = 0;

    if (!pm)
        return "";
    if (mgender < MALE || mgender >= NUM_MGENDERS || !pm->pmnames[mgender])
        mgender = NEUTRAL;
    en = pm->pmnames[mgender];
    if (pm->pmnames[MALE] || pm->pmnames[FEMALE]) {
        t = nhl10n_pgettext_opt((mgender == MALE) ? "monster name (male)"
                                : (mgender == FEMALE) ? "monster name (female)"
                                  : "monster name (neuter)", en);
    }
    if (!t)
        t = nhl10n_pgettext_opt("monster name", en);
    if (!t)
        t = nhl10n_pgettext_opt("hallucinatory monster name", en);
    return t ? t : en;
}

/* any monster or object name given as an English string */
const char *
nhfa_name(const char *en)
{
    const char *t;

    if (!en || !*en || nhfa_is_local(en))
        return en;
    if ((t = nhl10n_pgettext_opt("monster name", en)) != 0
        || (t = nhl10n_pgettext_opt("object name", en)) != 0
        || (t = nhl10n_pgettext_opt("hallucinatory monster name", en)) != 0
        || (t = nhl10n_pgettext_opt("artifact name", en)) != 0
        || (t = nhl10n_pgettext_opt("monster name (male)", en)) != 0
        || (t = nhl10n_pgettext_opt("monster name (female)", en)) != 0
        || (t = nhl10n_pgettext_opt("monster name (neuter)", en)) != 0)
        return t;
    return en;
}

/* "a X" -> «یک X» */
char *
nhfa_an(char *out, size_t outsz, const char *str)
{
    return nhfa_fill(out, outsz, NHL_P("noun phrase", "a %s"), str, 0, 0);
}

/* ------------------------------------------------------------------ */
/* objects                                                            */

/* user-assigned type name: "potion called foo" */
static void
np_called(char *buf, size_t bufsz, const char *what, const char *un)
{
    char tmp[BUFSZ];

    (void) nhfa_fill(tmp, sizeof tmp,
                   NHL_P("noun phrase", "%s called %s"), what, un, 0);
    (void) strncpy(buf, tmp, bufsz - 1);
    buf[bufsz - 1] = '\0';
}

/* the Persian base phrase of an object (what xname() shows without the
   personal name), singular; *namesfx gets the «به نام …» part */
void
nhfa_xname_parts(
    struct obj *obj,
    const char *actualn, /* already Japanese-adjusted for Samurai */
    const char *dn,
    const char *un,
    int nn,
    boolean known,
    boolean dknown,
    boolean bknown,
    char *buf, size_t bufsz,
    char *namesfx, size_t nsz)
{
    int typ = obj->otyp, omndx = obj->corpsenm;
    struct objclass *ocl = &objects[typ];
    const char *an_ = nhfa_oname(obj->oclass, actualn, FALSE);
    const char *dn_ = nhfa_oname(obj->oclass, dn, TRUE);
    char tmp[BUFSZ];

    buf[0] = '\0';
    namesfx[0] = '\0';

    if (obj_is_pname(obj)) {
        /* artifact with its proper name (or fake one), "the" dropped */
        const char *nm = ONAME(obj);

        if (!strncmp(nm, "The ", 4) || !strncmp(nm, "the ", 4)) {
            const char *t = nhl10n_pgettext_opt("artifact name", nm);

            nm = t ? t : nhfa_name(nm + 4);
        } else {
            nm = nhfa_name(nm);
        }
        (void) strncpy(buf, nm, bufsz - 1);
        buf[bufsz - 1] = '\0';
        return;
    }

    switch (obj->oclass) {
    case AMULET_CLASS:
        if (!dknown)
            Strcpy(tmp, NHL_P("noun phrase", "amulet"));
        else if (typ == AMULET_OF_YENDOR || typ == FAKE_AMULET_OF_YENDOR)
            Strcpy(tmp, known ? an_ : dn_);
        else if (nn)
            Strcpy(tmp, an_);
        else if (un)
            np_called(tmp, sizeof tmp, NHL_P("noun phrase", "amulet"), un);
        else
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s amulet"),
                    dn_, 0, 0);
        break;
    case WEAPON_CLASS:
    case VENOM_CLASS:
    case TOOL_CLASS:
        if (!dknown)
            Strcpy(tmp, dn_);
        else if (nn)
            Strcpy(tmp, an_);
        else if (un)
            np_called(tmp, sizeof tmp, dn_, un);
        else
            Strcpy(tmp, dn_);
        if (typ == FIGURINE && ismnum(omndx)) {
            char t2[BUFSZ];

            Strcpy(t2, tmp);
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s of %s"), t2,
                    nhfa_pmname(&mons[omndx], (obj->spe & CORPSTAT_GENDER)
                                                  == CORPSTAT_FEMALE
                                                  ? FEMALE : MALE), 0);
        }
        break;
    case ARMOR_CLASS:
        if (is_shield(obj) && !dknown) {
            if (obj->otyp >= ELVEN_SHIELD && obj->otyp <= ORCISH_SHIELD) {
                Strcpy(tmp, NHL_P("noun phrase", "shield"));
                break;
            } else if (obj->otyp == SHIELD_OF_REFLECTION) {
                Strcpy(tmp, NHL_P("noun phrase", "smooth shield"));
                break;
            }
        }
        if (nn)
            Strcpy(tmp, an_);
        else if (un)
            np_called(tmp, sizeof tmp,
                      nhfa_name(armor_simple_name(obj)), un);
        else
            Strcpy(tmp, dn_);
        break;
    case FOOD_CLASS:
        if (typ == SLIME_MOLD) {
            struct fruit *f = fruit_from_indx(obj->spe);

            /* the default fruit has a translation; player fruit names
               are shown as typed */
            Strcpy(tmp, f ? nhfa_oname(FOOD_CLASS, f->fname, FALSE)
                          : NHL_P("noun phrase", "fruit"));
            break;
        }
        if (obj->globby) {
            nhfa_fill(tmp, sizeof tmp,
                    (obj->owt <= 100) ? NHL_P("noun phrase", "small %s")
                    : (obj->owt <= 300) ? NHL_P("noun phrase", "medium %s")
                      : (obj->owt <= 500) ? NHL_P("noun phrase", "large %s")
                        : NHL_P("noun phrase", "very large %s"),
                    an_, 0, 0);
            break;
        }
        if (typ == CORPSE) {
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s corpse"),
                    ismnum(omndx) ? nhfa_pmname(&mons[omndx],
                                                (obj->spe & CORPSTAT_GENDER)
                                                    == CORPSTAT_FEMALE
                                                    ? FEMALE : MALE)
                                  : NHL_P("noun phrase", "thing"), 0, 0);
            break;
        }
        if (typ == TIN && known) {
            nhfa_tin_name(obj, tmp, sizeof tmp);
            break;
        }
        if (typ == EGG && ismnum(omndx)
            && (known || (svm.mvitals[omndx].mvflags & MV_KNOWS_EGG))) {
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s egg"),
                    nhfa_pmname(&mons[omndx], NEUTRAL), 0, 0);
            break;
        }
        Strcpy(tmp, an_);
        break;
    case COIN_CLASS:
    case CHAIN_CLASS:
        Strcpy(tmp, an_);
        break;
    case ROCK_CLASS:
        if (typ == STATUE && ismnum(omndx)) {
            const char *mn = nhfa_pmname(&mons[omndx],
                                         (obj->spe & CORPSTAT_GENDER)
                                             == CORPSTAT_FEMALE
                                             ? FEMALE : MALE);

            nhfa_fill(tmp, sizeof tmp,
                    (Role_if(PM_ARCHEOLOGIST)
                     && (obj->spe & CORPSTAT_HISTORIC) != 0)
                        ? NHL_P("noun phrase", "historic statue of %s")
                        : NHL_P("noun phrase", "statue of %s"),
                    mn, 0, 0);
        } else if (typ == BOULDER && obj->next_boulder == 1) {
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "next %s"), an_,
                    0, 0);
            obj->next_boulder = 0; /* as xname() does */
        } else {
            Strcpy(tmp, an_);
        }
        break;
    case BALL_CLASS:
        Strcpy(tmp, (obj->owt > ocl->oc_weight)
                        ? NHL_P("noun phrase", "very heavy iron ball")
                        : NHL_P("noun phrase", "heavy iron ball"));
        break;
    case POTION_CLASS:
        if (!dknown) {
            Strcpy(tmp, NHL_P("noun phrase", "potion"));
        } else if (nn) {
            if (typ == POT_WATER && bknown && (obj->blessed || obj->cursed))
                nhfa_fill(tmp, sizeof tmp,
                        obj->blessed
                            ? NHL_P("noun phrase", "potion of holy %s")
                            : NHL_P("noun phrase", "potion of unholy %s"),
                        an_, 0, 0);
            else
                nhfa_fill(tmp, sizeof tmp,
                        NHL_P("noun phrase", "potion of %s"), an_, 0, 0);
        } else if (un) {
            np_called(tmp, sizeof tmp, NHL_P("noun phrase", "potion"), un);
        } else {
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s potion"), dn_,
                    0, 0);
        }
        break;
    case SCROLL_CLASS:
        if (!dknown)
            Strcpy(tmp, NHL_P("noun phrase", "scroll"));
        else if (nn)
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "scroll of %s"),
                    an_, 0, 0);
        else if (un)
            np_called(tmp, sizeof tmp, NHL_P("noun phrase", "scroll"), un);
        else if (ocl->oc_magic)
            nhfa_fill(tmp, sizeof tmp,
                    NHL_P("noun phrase", "scroll labeled %s"), dn_, 0, 0);
        else
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s scroll"), dn_,
                    0, 0);
        break;
    case WAND_CLASS:
        if (!dknown)
            Strcpy(tmp, NHL_P("noun phrase", "wand"));
        else if (nn)
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "wand of %s"),
                    an_, 0, 0);
        else if (un)
            np_called(tmp, sizeof tmp, NHL_P("noun phrase", "wand"), un);
        else
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s wand"), dn_,
                    0, 0);
        break;
    case SPBOOK_CLASS:
        if (typ == SPE_NOVEL) {
            if (!dknown)
                Strcpy(tmp, NHL_P("noun phrase", "book"));
            else if (nn)
                Strcpy(tmp, nhfa_oname(TOOL_CLASS, actualn, FALSE));
            else if (un)
                np_called(tmp, sizeof tmp, NHL_P("noun phrase", "novel"),
                          un);
            else
                nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s book"),
                        dn_, 0, 0);
        } else if (!dknown) {
            Strcpy(tmp, NHL_P("noun phrase", "spellbook"));
        } else if (nn) {
            if (typ == SPE_BOOK_OF_THE_DEAD)
                Strcpy(tmp, nhfa_oname(TOOL_CLASS, actualn, FALSE));
            else
                nhfa_fill(tmp, sizeof tmp,
                        NHL_P("noun phrase", "spellbook of %s"), an_, 0, 0);
        } else if (un) {
            np_called(tmp, sizeof tmp, NHL_P("noun phrase", "spellbook"),
                      un);
        } else {
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s spellbook"),
                    dn_, 0, 0);
        }
        break;
    case RING_CLASS:
        if (!dknown)
            Strcpy(tmp, NHL_P("noun phrase", "ring"));
        else if (nn)
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "ring of %s"),
                    an_, 0, 0);
        else if (un)
            np_called(tmp, sizeof tmp, NHL_P("noun phrase", "ring"), un);
        else
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s ring"), dn_,
                    0, 0);
        break;
    case GEM_CLASS: {
        boolean stone = (ocl->oc_material == MINERAL);
        const char *rock = stone ? NHL_P("noun phrase", "stone")
                                 : NHL_P("noun phrase", "gem");

        if (!dknown) {
            Strcpy(tmp, rock);
        } else if (!nn) {
            if (un)
                np_called(tmp, sizeof tmp, rock, un);
            else
                nhfa_fill(tmp, sizeof tmp,
                        stone ? NHL_P("noun phrase", "%s stone")
                              : NHL_P("noun phrase", "%s gem"),
                        dn_, 0, 0);
        } else if (GemStone(typ)) {
            nhfa_fill(tmp, sizeof tmp, NHL_P("noun phrase", "%s stone"), an_,
                    0, 0);
        } else {
            Strcpy(tmp, an_);
        }
        break;
    }
    default:
        Sprintf(tmp, "glorkum %d %d %d", obj->oclass, typ, obj->spe);
        break;
    }
    (void) strncpy(buf, tmp, bufsz - 1);
    buf[bufsz - 1] = '\0';
    (void) nhl10n_utf8_trim_partial(buf);

    if (has_oname(obj) && dknown) {
        const char *nm = ONAME(obj);

        if (obj->oartifact && !strncmp(nm, "The ", 4)) {
            const char *t = nhl10n_pgettext_opt("artifact name", nm);

            nm = t ? t : nm + 4;
        } else {
            nm = nhfa_name(nm);
        }
        nhfa_fill(namesfx, nsz, NHL_P("noun phrase", "named %s"), nm, 0, 0);
    }
}

/* modifiers that xname() itself shows for weapons/tools/potions */
static void
np_xname_adjectives(struct obj *obj, boolean dknown, char *adj, size_t sz)
{
    if (obj->oclass == WEAPON_CLASS && is_poisonable(obj) && obj->opoisoned)
        np_add(adj, sz, NHL_P("object adjective", "poisoned"));
    if (is_wet_towel(obj))
        np_add(adj, sz, (obj->spe < 3) ? NHL_P("object adjective", "moist")
                                       : NHL_P("object adjective", "wet"));
    if (obj->oclass == POTION_CLASS && dknown && obj->odiluted)
        np_add(adj, sz, NHL_P("object adjective", "diluted"));
    if (obj->oclass == FOOD_CLASS && iflags.partly_eaten_hack && obj->oeaten)
        np_add(adj, sz, NHL_P("object adjective", "partly eaten"));
}

/* xname(): base [+ xname adjectives] [+ «به نام …»], plural head when
   quan > 1 and not CXN_SINGULAR */
char *
nhfa_xname_join(struct obj *obj, const char *base, const char *namesfx,
                boolean dknown, boolean pluralize, char *out, size_t outsz)
{
    char tmp[BUFSZ], adj[BUFSZ];

    adj[0] = '\0';
    np_xname_adjectives(obj, dknown, adj, sizeof adj);
    if (pluralize && !obj_is_pname(obj))
        (void) nhfa_plural(tmp, sizeof tmp, base);
    else
        Strcpy(tmp, base);
    np_add(tmp, sizeof tmp, adj);
    np_add(tmp, sizeof tmp, namesfx);
    (void) strncpy(out, tmp, outsz - 1);
    out[outsz - 1] = '\0';
    return out;
}

static void
np_erosion(struct obj *obj, char *adj, size_t sz)
{
    boolean iscrys = (obj->otyp == CRYSKNIFE);
    boolean rknown = (iflags.override_ID == 0) ? obj->rknown : TRUE;

    if (!is_damageable(obj) && !iscrys)
        return;
    if (obj->oeroded && !iscrys) {
        boolean rust = is_rustprone(obj), crack = is_crackable(obj);

        switch (obj->oeroded) {
        case 2:
            np_add(adj, sz, rust ? NHL_P("object adjective", "very rusty")
                            : crack ? NHL_P("object adjective", "very cracked")
                              : NHL_P("object adjective", "very burnt"));
            break;
        case 3:
            np_add(adj, sz,
                   rust ? NHL_P("object adjective", "thoroughly rusty")
                   : crack ? NHL_P("object adjective", "thoroughly cracked")
                     : NHL_P("object adjective", "thoroughly burnt"));
            break;
        default:
            np_add(adj, sz, rust ? NHL_P("object adjective", "rusty")
                            : crack ? NHL_P("object adjective", "cracked")
                              : NHL_P("object adjective", "burnt"));
            break;
        }
    }
    if (obj->oeroded2 && !iscrys) {
        boolean corr = is_corrodeable(obj);

        switch (obj->oeroded2) {
        case 2:
            np_add(adj, sz,
                   corr ? NHL_P("object adjective", "very corroded")
                        : NHL_P("object adjective", "very rotted"));
            break;
        case 3:
            np_add(adj, sz,
                   corr ? NHL_P("object adjective", "thoroughly corroded")
                        : NHL_P("object adjective", "thoroughly rotted"));
            break;
        default:
            np_add(adj, sz, corr ? NHL_P("object adjective", "corroded")
                                 : NHL_P("object adjective", "rotted"));
            break;
        }
    }
    if (rknown && obj->oerodeproof)
        np_add(adj, sz,
               iscrys ? NHL_P("object adjective", "fixed")
               : is_rustprone(obj) ? NHL_P("object adjective", "rustproof")
                 : is_corrodeable(obj)
                   ? NHL_P("object adjective", "corrodeproof")
                   : is_flammable(obj)
                     ? NHL_P("object adjective", "fireproof")
                     : is_crackable(obj)
                       ? NHL_P("object adjective", "tempered")
                       : is_rottable(obj)
                         ? NHL_P("object adjective", "rotproof")
                         : "");
}

/* "(…)" suffixes are collected here, joined with «؛» inside one pair of
   parentheses would change the English layout; keep one pair each */
static void
np_paren(char *sfx, size_t sz, const char *text)
{
    char tmp[BUFSZ];

    Sprintf(tmp, "(%s)", text);
    np_add(sfx, sz, tmp);
}

static const char *
np_hand(boolean right)
{
    return right ? NHL_P("object status", "right hand")
                 : NHL_P("object status", "left hand");
}

/* price "(unpaid, 10 zorkmids)" */
static void
np_price(char *sfx, size_t sz, const char *what, long price)
{
    char num[32], t[BUFSZ];

    (void) np_num(num, sizeof num, price);
    nhfa_fill(t, sizeof t, what, num, 0, 0);
    np_paren(sfx, sz, t);
}

/*
 * doname() in Persian.  'base' and 'namesfx' come from
 * nhfa_xname_parts() for this object (singular).
 */
char *
nhfa_doname(struct obj *obj, unsigned doname_flags, const char *base,
            const char *namesfx, char *out, size_t outsz)
{
    boolean with_price = (doname_flags & 1) != 0,
            vague_quan = (doname_flags & 2) != 0;
    boolean known, dknown, cknown, bknown, lknown;
    char adj[BUFSZ], sfx[BUFSZ], np[BUFSZ], t[BUFSZ], num[32];
    boolean pair = FALSE, unique = FALSE;

    if (iflags.override_ID) {
        known = dknown = cknown = bknown = lknown = TRUE;
    } else {
        known = obj->known;
        dknown = obj->dknown;
        cknown = obj->cknown;
        bknown = obj->bknown;
        lknown = obj->lknown;
    }
    adj[0] = sfx[0] = '\0';

    /* modifiers xname() owns (poisoned, wet, diluted) */
    np_xname_adjectives(obj, dknown, adj, sizeof adj);

    switch (is_weptool(obj) ? WEAPON_CLASS : obj->oclass) {
    case ARMOR_CLASS:
        if (obj->owornmask & W_ARMOR) {
            Strcpy(t, (obj == uskin)
                          ? NHL_P("object status", "embedded in your skin")
                      : doffing(obj) ? NHL_P("object status", "being doffed")
                        : donning(obj)
                          ? NHL_P("object status", "being donned")
                          : NHL_P("object status", "being worn"));
            if (obj == uarmg && Glib)
                Sprintf(eos(t), "%s", NHL_P("object status", "; slippery"));
            if (!Blind && obj->lamplit && artifact_light(obj))
                Sprintf(eos(t), "%s", NHL_P("object status", ", lit"));
            np_paren(sfx, sizeof sfx, t);
        }
        FALLTHROUGH;
        /*FALLTHRU*/
    case WEAPON_CLASS:
        np_erosion(obj, adj, sizeof adj);
        break;
    case BALL_CLASS:
    case CHAIN_CLASS:
        np_erosion(obj, adj, sizeof adj);
        break;
    default:
        break;
    }

    if (obj->greased)
        np_add(adj, sizeof adj, NHL_P("object adjective", "greased"));
    if (Is_box(obj) && obj->otrapped && obj->tknown && obj->dknown)
        np_add(adj, sizeof adj, NHL_P("object adjective", "trapped"));
    if (lknown && Is_box(obj))
        np_add(adj, sizeof adj,
               obj->obroken ? NHL_P("object adjective", "broken")
               : obj->olocked ? NHL_P("object adjective", "locked")
                 : NHL_P("object adjective", "unlocked"));
    if (cknown
        && ((obj->otyp == BAG_OF_TRICKS || obj->otyp == HORN_OF_PLENTY)
                ? (obj->spe == 0 && !known)
                : ((Is_container(obj) || obj->otyp == STATUE)
                   && !Has_contents(obj))))
        np_add(adj, sizeof adj, NHL_P("object adjective", "empty"));
    if (obj->oclass == FOOD_CLASS && obj->oeaten && !iflags.partly_eaten_hack)
        np_add(adj, sizeof adj, NHL_P("object adjective", "partly eaten"));
    if (Is_candle(obj) || obj->otyp == OIL_LAMP || obj->otyp == MAGIC_LAMP
        || obj->otyp == BRASS_LANTERN) {
        if (Is_candle(obj)) {
            long full_burn_time = 20L * (long) objects[obj->otyp].oc_cost,
                 turns_left = obj->age;

            if (obj->lamplit) {
                anything timer;

                timer = cg.zeroany;
                timer.a_obj = obj;
                turns_left += peek_timer(BURN_OBJECT, &timer) - svm.moves;
            }
            if (turns_left < full_burn_time)
                np_add(adj, sizeof adj,
                       NHL_P("object adjective", "partly used"));
        }
    }

    /* blessed / uncursed / cursed: same rules as doname_base() */
    if (bknown && obj->oclass != COIN_CLASS
        && (obj->otyp != POT_WATER || !objects[POT_WATER].oc_name_known
            || (!obj->cursed && !obj->blessed))) {
        if (obj->cursed)
            np_add(adj, sizeof adj, NHL_P("object adjective", "cursed"));
        else if (obj->blessed)
            np_add(adj, sizeof adj, NHL_P("object adjective", "blessed"));
        else if (!flags.implicit_uncursed
                 || ((!known || !objects[obj->otyp].oc_charged
                      || obj->oclass == ARMOR_CLASS
                      || obj->oclass == RING_CLASS)
#ifdef MAIL_STRUCTURES
                     && obj->otyp != SCR_MAIL
#endif
                     && obj->otyp != FAKE_AMULET_OF_YENDOR
                     && obj->otyp != AMULET_OF_YENDOR
                     && !Role_if(PM_CLERIC)))
            np_add(adj, sizeof adj, NHL_P("object adjective", "uncursed"));
    }

    /* enchantment */
    if (known
        && ((obj->oclass == WEAPON_CLASS || is_weptool(obj)
             || obj->oclass == ARMOR_CLASS)
            || ((obj->oclass == RING_CLASS || obj->otyp == MEAT_RING)
                && objects[obj->otyp].oc_charged))) {
        np_add(adj, sizeof adj, np_signed(t, sizeof t, obj->spe));
    }

    /* contents */
    if (cknown && Has_contents(obj)) {
        long itemcount = count_contents(obj, FALSE, FALSE, TRUE, FALSE);

        (void) np_num(num, sizeof num, itemcount);
        nhfa_fill(t, sizeof t,
                (itemcount == 1L)
                    ? NHL_P("noun phrase", "containing %s item")
                    : NHL_P("noun phrase", "containing %s items"),
                num, 0, 0);
        np_add(adj, sizeof adj, t);
    }

    /* per-class status */
    switch (is_weptool(obj) ? WEAPON_CLASS : obj->oclass) {
    case AMULET_CLASS:
        if (obj->owornmask & W_AMUL)
            np_paren(sfx, sizeof sfx,
                     NHL_P("object status", "being worn"));
        break;
    case TOOL_CLASS:
        if (obj->owornmask & (W_TOOL | W_SADDLE)) {
            np_paren(sfx, sizeof sfx,
                     NHL_P("object status", "being worn"));
            break;
        }
        if (obj->otyp == LEASH && obj->leashmon != 0) {
            struct monst *mlsh = find_mid(obj->leashmon, FM_FMON);

            if (mlsh && !DEADMONSTER(mlsh)) {
                nhfa_fill(t, sizeof t,
                        NHL_P("object status", "attached to %s"),
                        noit_mon_nam(mlsh), 0, 0);
                np_paren(sfx, sizeof sfx, t);
            }
            break;
        }
        if (obj->otyp == CANDELABRUM_OF_INVOCATION) {
            (void) np_num(num, sizeof num, (long) obj->spe);
            nhfa_fill(t, sizeof t,
                    !obj->lamplit
                        ? NHL_P("object status", "%s of 7 candles attached")
                        : NHL_P("object status", "%s of 7 candles, lit"),
                    num, 0, 0);
            np_paren(sfx, sizeof sfx, t);
            break;
        }
        if (obj->otyp == OIL_LAMP || obj->otyp == MAGIC_LAMP
            || obj->otyp == BRASS_LANTERN || Is_candle(obj)) {
            if (obj->lamplit)
                np_paren(sfx, sizeof sfx, NHL_P("object status", "lit"));
            break;
        }
        if (objects[obj->otyp].oc_charged)
            goto charges;
        break;
    case WAND_CLASS:
 charges:
        if (known) {
            char a[32], b[32];

            (void) np_num(a, sizeof a, (long) obj->recharged);
            (void) np_num(b, sizeof b, (long) obj->spe);
            Sprintf(t, "%s:%s", a, b);
            np_paren(sfx, sizeof sfx, t);
        }
        break;
    case POTION_CLASS:
        if (obj->otyp == POT_OIL && obj->lamplit)
            np_paren(sfx, sizeof sfx, NHL_P("object status", "lit"));
        break;
    case RING_CLASS:
 ring:
        if (obj->owornmask & W_RING) {
            nhfa_fill(t, sizeof t, NHL_P("object status", "on %s"),
                    np_hand((obj->owornmask & W_RINGR) != 0), 0, 0);
            np_paren(sfx, sizeof sfx, t);
        }
        break;
    case FOOD_CLASS:
        if (obj->otyp == EGG && obj->spe == 1 && ismnum(obj->corpsenm)
            && (known
                || (svm.mvitals[obj->corpsenm].mvflags & MV_KNOWS_EGG)))
            np_paren(sfx, sizeof sfx, NHL_P("object status", "laid by you"));
        else if (obj->otyp == MEAT_RING)
            goto ring;
        break;
    case BALL_CLASS:
    case CHAIN_CLASS:
        if (obj->owornmask & (W_BALL | W_CHAIN))
            np_paren(sfx, sizeof sfx,
                     (obj->owornmask & W_BALL)
                         ? NHL_P("object status", "chained to you")
                         : NHL_P("object status", "attached to you"));
        break;
    }

    if ((obj->owornmask & W_WEP) && !gm.mrg_to_wielded) {
        boolean twoweap_primary = (obj == uwep && u.twoweap),
                tethered = (obj->otyp == AKLYS);

        if ((obj->quan != 1L
             || ((obj->oclass == WEAPON_CLASS)
                     ? (is_ammo(obj) || is_missile(obj))
                     : !is_weptool(obj)))
            && !twoweap_primary) {
            Strcpy(t, NHL_P("object status", "wielded"));
        } else {
            const char *hands = bimanual(obj)
                                    ? NHL_P("object status", "both hands")
                                    : np_hand(URIGHTY);

            nhfa_fill(t, sizeof t,
                    tethered ? NHL_P("object status", "tethered to %s")
                    : twoweap_primary
                      ? NHL_P("object status", "wielded in %s")
                      : NHL_P("object status", "weapon in %s"),
                    hands, 0, 0);
            if (!Blind) {
                if (gw.warn_obj_cnt && obj == uwep
                    && (EWarn_of_mon & W_WEP) != 0L)
                    Sprintf(eos(t), "%s",
                            NHL_P("object status", ", glowing"));
                else if (obj->lamplit && artifact_light(obj))
                    Sprintf(eos(t), "%s", NHL_P("object status", ", lit"));
            }
        }
        np_paren(sfx, sizeof sfx, t);
    }
    if (obj->owornmask & W_SWAPWEP) {
        if (u.twoweap) {
            nhfa_fill(t, sizeof t, NHL_P("object status", "wielded in %s"),
                    np_hand(!URIGHTY), 0, 0);
            np_paren(sfx, sizeof sfx, t);
        } else {
            np_paren(sfx, sizeof sfx,
                     NHL_P("object status",
                           "alternate weapon; not wielded"));
        }
    }
    if (obj->owornmask & W_QUIVER) {
        int Qtyp;

        switch (obj->oclass) {
        case WEAPON_CLASS:
            Qtyp = !is_ammo(obj) ? 3
                   : (objects[obj->otyp].oc_skill != -P_BOW) ? 2 : 1;
            break;
        case RING_CLASS:
        case AMULET_CLASS:
        case WAND_CLASS:
        case COIN_CLASS:
        case GEM_CLASS:
            Qtyp = 2;
            break;
        default:
            Qtyp = 3;
            break;
        }
        np_paren(sfx, sizeof sfx,
                 (Qtyp == 1) ? NHL_P("object status", "in quiver")
                 : (Qtyp == 2) ? NHL_P("object status", "in quiver pouch")
                   : NHL_P("object status", "at the ready"));
    }

    if (iflags.suppress_price || program_state.restoring) {
        ;
    } else if (is_unpaid(obj)) {
        long quotedprice = unpaid_cost(obj, COST_CONTENTS);

        np_price(sfx, sizeof sfx,
                 obj->unpaid ? NHL_P("object status", "unpaid, %s zorkmids")
                             : NHL_P("object status",
                                     "contents, %s zorkmids"),
                 quotedprice);
        record_price_quote(obj->otyp, quotedprice / obj->quan, TRUE);
    } else if (with_price) {
        int nochrg = 0;
        long price = get_cost_of_shop_item(obj, &nochrg);

        if (price > 0L) {
            np_price(sfx, sizeof sfx,
                     nochrg ? NHL_P("object status", "contents, %s zorkmids")
                            : NHL_P("object status",
                                    "for sale, %s zorkmids"),
                     price);
            record_price_quote(obj->otyp, price / obj->quan, TRUE);
        } else if (nochrg > 0) {
            np_paren(sfx, sizeof sfx, NHL_P("object status", "no charge"));
        }
    }
    if (wizard && iflags.wizweight) {
        (void) np_num(num, sizeof num, (long) obj->owt);
        nhfa_fill(t, sizeof t, NHL_P("object status", "%s aum"), num, 0, 0);
        np_paren(sfx, sizeof sfx, t);
    }

    /* the noun phrase itself */
    pair = (obj->otyp == LENSES || is_boots(obj) || is_gloves(obj));
    unique = (obj_is_pname(obj) || the_unique_obj(obj));
    Strcpy(np, base);
    np_add(np, sizeof np, adj);
    np_add(np, sizeof np, namesfx);

    if (obj->quan != 1L) {
        if (dknown || !vague_quan) {
            (void) np_num(num, sizeof num, obj->quan);
            nhfa_fill(t, sizeof t,
                    pair ? NHL_P("noun phrase", "%s pairs of %s")
                         : NHL_P("noun phrase", "%s %s"),
                    num, np, 0);
        } else {
            nhfa_fill(t, sizeof t, NHL_P("noun phrase", "some %s"), np, 0, 0);
        }
    } else if (unique
               || (obj->otyp == CORPSE && ismnum(obj->corpsenm)
                   && (type_is_pname(&mons[obj->corpsenm])
                       || the_unique_pm(&mons[obj->corpsenm])))) {
        Strcpy(t, np); /* no article for proper names / unique items */
    } else {
        nhfa_fill(t, sizeof t,
                pair ? NHL_P("noun phrase", "a pair of %s")
                     : NHL_P("noun phrase", "a %s"),
                np, 0, 0);
    }
    np_add(t, sizeof t, sfx);
    (void) strncpy(out, t, outsz - 1);
    out[outsz - 1] = '\0';
    (void) nhl10n_utf8_trim_partial(out);
    return out;
}

/* corpse_xname() in Persian: «جسد سمندر», with optional adjective */
char *
nhfa_corpse_xname(struct obj *otmp, const char *adjective,
                  unsigned cxn_flags, char *out, size_t outsz)
{
    int omndx = otmp->corpsenm;
    boolean glob = (otmp->otyp != CORPSE && otmp->globby);
    boolean ignore_quan = (cxn_flags & CXN_SINGULAR) != 0,
            any_prefix = (cxn_flags & CXN_ARTICLE) != 0,
            omit_corpse = (cxn_flags & CXN_NOCORPSE) != 0;
    const char *mnam;
    char t[BUFSZ], t2[BUFSZ];

    if (glob)
        mnam = nhfa_oname(FOOD_CLASS, OBJ_NAME(objects[otmp->otyp]), FALSE);
    else if (!ismnum(omndx))
        mnam = NHL_P("noun phrase", "thing");
    else
        mnam = nhfa_pmname(&mons[omndx], (otmp->spe & CORPSTAT_GENDER)
                                                 == CORPSTAT_FEMALE
                                             ? FEMALE : MALE);
    if (ismnum(omndx) && !glob
        && (the_unique_pm(&mons[omndx]) || type_is_pname(&mons[omndx])))
        any_prefix = FALSE;

    if (glob || omit_corpse)
        Strcpy(t, mnam);
    else
        nhfa_fill(t, sizeof t, NHL_P("noun phrase", "%s corpse"), mnam, 0, 0);
    if (!glob && !omit_corpse && otmp->quan > 1L && !ignore_quan) {
        (void) nhfa_plural(t2, sizeof t2, t);
        Strcpy(t, t2);
        any_prefix = FALSE;
    }
    if (adjective && *adjective) {
        /* English callers pass "cursed partly eaten" etc.; translate the
           known ones word group by word group, keep the rest */
        np_add(t, sizeof t, nhfa_adjective(adjective));
    }
    if (any_prefix) {
        (void) nhfa_an(t2, sizeof t2, t);
        Strcpy(t, t2);
    }
    (void) strncpy(out, t, outsz - 1);
    out[outsz - 1] = '\0';
    return out;
}

/* a single English adjective (or adjective phrase) from the engine */
const char *
nhfa_adjective(const char *en)
{
    const char *t;
    static char abuf[BUFSZ];
    char w[BUFSZ];
    const char *p;

    if (!en || !*en || nhfa_is_local(en))
        return en;
    if ((t = nhl10n_pgettext_opt("object adjective", en)) != 0
        || (t = nhl10n_pgettext_opt("monster adjective", en)) != 0)
        return t;
    /* space separated sequence: translate each word that is known */
    abuf[0] = '\0';
    for (p = en; *p;) {
        size_t n = strcspn(p, " ");

        if (n && n < sizeof w) {
            (void) memcpy(w, p, n);
            w[n] = '\0';
            if ((t = nhl10n_pgettext_opt("object adjective", w)) == 0
                && (t = nhl10n_pgettext_opt("monster adjective", w)) == 0)
                t = w;
            np_add(abuf, sizeof abuf, t);
        }
        p += n;
        while (*p == ' ')
            p++;
    }
    return abuf;
}

/* tin names: «قوطی گوشت سمندر», «قوطی اسفناج» */
void
nhfa_tin_name(struct obj *obj, char *buf, size_t bufsz)
{
    int r = nhfa_tin_variety(obj), mnum = obj->corpsenm;
    const char *mn;
    boolean veg;

    if (r == -1 /* SPINACH_TIN */) {
        Strcpy(buf, NHL_P("noun phrase", "tin of spinach"));
        return;
    }
    if (!ismnum(mnum)) {
        Strcpy(buf, NHL_P("noun phrase", "empty tin"));
        return;
    }
    mn = nhfa_pmname(&mons[mnum], NEUTRAL);
    veg = vegetarian(&mons[mnum]) ? TRUE : FALSE;
    if (!((obj->cknown || iflags.override_ID) && obj->spe < 0)) {
        nhfa_fill(buf, bufsz, veg ? NHL_P("noun phrase", "tin of %s")
                                : NHL_P("noun phrase", "tin of %s meat"),
                mn, 0, 0);
        return;
    }
    /* tin varieties, in eat.c's order */
    {
        const char *const meat[] = {
            NHL_P("tin", "rotten tin of %s meat"),
            NHL_P("tin", "homemade tin of %s meat"),
            NHL_P("tin", "tin of soup made from %s"),
            NHL_P("tin", "tin of french fried %s meat"),
            NHL_P("tin", "tin of pickled %s meat"),
            NHL_P("tin", "tin of boiled %s meat"),
            NHL_P("tin", "tin of smoked %s meat"),
            NHL_P("tin", "tin of dried %s meat"),
            NHL_P("tin", "tin of deep fried %s meat"),
            NHL_P("tin", "tin of szechuan %s meat"),
            NHL_P("tin", "tin of broiled %s meat"),
            NHL_P("tin", "tin of stir fried %s meat"),
            NHL_P("tin", "tin of sauteed %s meat"),
            NHL_P("tin", "tin of candied %s meat"),
            NHL_P("tin", "tin of pureed %s meat"),
        };
        const char *const vegs[] = {
            NHL_P("tin", "rotten tin of %s"),
            NHL_P("tin", "homemade tin of %s"),
            NHL_P("tin", "tin of soup made from %s"),
            NHL_P("tin", "tin of french fried %s"),
            NHL_P("tin", "tin of pickled %s"),
            NHL_P("tin", "tin of boiled %s"),
            NHL_P("tin", "tin of smoked %s"),
            NHL_P("tin", "tin of dried %s"),
            NHL_P("tin", "tin of deep fried %s"),
            NHL_P("tin", "tin of szechuan %s"),
            NHL_P("tin", "tin of broiled %s"),
            NHL_P("tin", "tin of stir fried %s"),
            NHL_P("tin", "tin of sauteed %s"),
            NHL_P("tin", "tin of candied %s"),
            NHL_P("tin", "tin of pureed %s"),
        };
        int n = SIZE(meat);

        if (r < 0 || r >= n)
            nhfa_fill(buf, bufsz, veg ? NHL_P("noun phrase", "tin of %s")
                                    : NHL_P("noun phrase", "tin of %s meat"),
                    mn, 0, 0);
        else
            nhfa_fill(buf, bufsz, veg ? vegs[r] : meat[r], mn, 0, 0);
    }
}

/* "your X" / "Shk's X" / "X" for yname() and friends */
char *
nhfa_yname(struct obj *obj, const char *name, char *out, size_t outsz)
{
    char owner[BUFSZ];

    switch (nhfa_owner(obj, owner, sizeof owner)) {
    case 1:
        nhfa_fill(out, outsz, NHL_P("noun phrase", "your %s"), name, 0, 0);
        break;
    case 2:
        nhfa_fill(out, outsz, NHL_P("noun phrase", "%s's %s"), owner, name,
                0);
        break;
    default:
        (void) strncpy(out, name, outsz - 1);
        out[outsz - 1] = '\0';
        break;
    }
    return out;
}

/* ------------------------------------------------------------------ */
/* monsters                                                           */

/*
 * x_monnam() in Persian.  Same decisions as the English version (it,
 * hallucination, invisible, named, shopkeepers), Persian word order:
 * «سگ کوچک خشمگین تو», «یک سمندر», «فیدو».
 */
char *
nhfa_x_monnam(
    struct monst *mtmp,
    int article,
    const char *adjective,
    int suppress,
    boolean called,
    char *buf, size_t bufsz)
{
    struct permonst *mdat = mtmp->data;
    const char *pm_name;
    boolean do_hallu, do_invis, do_it, do_saddle, do_mappear, do_name,
            augment_it, name_at_start, has_adjectives,
            mappear_as_mon = (M_AP_TYPE(mtmp) == M_AP_MONSTER);
    char adj[BUFSZ], nm[BUFSZ], t[BUFSZ];

    buf[0] = '\0';
    if (mtmp == &gy.youmonst) {
        (void) strncpy(buf, NHL_P("monster phrase", "you"), bufsz - 1);
        buf[bufsz - 1] = '\0';
        return buf;
    }
    if (program_state.gameover)
        suppress |= SUPPRESS_HALLUCINATION;
    if (article == ARTICLE_YOUR && !mtmp->mtame)
        article = ARTICLE_THE;
    if (u.uswallow && mtmp == u.ustuck) {
        article = ARTICLE_THE;
        suppress |= SUPPRESS_INVISIBLE;
    }
    do_hallu = Hallucination && !(suppress & SUPPRESS_HALLUCINATION);
    do_invis = mtmp->minvis && !(suppress & SUPPRESS_INVISIBLE);
    do_it = !canspotmon(mtmp) && article != ARTICLE_YOUR
            && !program_state.gameover && mtmp != u.usteed
            && !engulfing_u(mtmp) && !(suppress & SUPPRESS_IT);
    do_saddle = !(suppress & SUPPRESS_SADDLE);
    do_mappear = mappear_as_mon && !(suppress & SUPPRESS_MAPPEARANCE);
    do_name = !(suppress & SUPPRESS_NAME) || type_is_pname(mdat);
    augment_it = (suppress & AUGMENT_IT) != 0;

    if (do_it) {
        boolean s_one = humanoid(mdat) && !is_animal(mdat)
                        && !mindless(mdat);

        Strcpy(t, !augment_it ? NHL_P("monster phrase", "it")
                  : (!do_hallu ? s_one : !rn2(2))
                    ? NHL_P("monster phrase", "someone")
                    : NHL_P("monster phrase", "something"));
        (void) strncpy(buf, t, bufsz - 1);
        buf[bufsz - 1] = '\0';
        return buf;
    }

    if (do_mappear)
        pm_name = nhfa_pmname(&mons[mtmp->mappearance], Mgender(mtmp));
    else
        pm_name = nhfa_pmname(mtmp->data, Mgender(mtmp));

    adj[0] = '\0';
    if (adjective)
        np_add(adj, sizeof adj, nhfa_adjective(adjective));
    if (do_invis)
        np_add(adj, sizeof adj, NHL_P("monster adjective", "invisible"));
    if (do_saddle && (mtmp->misc_worn_check & W_SADDLE) && !Blind
        && !Hallucination)
        np_add(adj, sizeof adj, NHL_P("monster adjective", "saddled"));
    has_adjectives = (adj[0] != '\0');

    if (mtmp->isshk && !do_hallu && !do_mappear) {
        /* «Asidonhopo»; unusual shopkeepers: «Asidonhopo، اژدهای آبی» */
        Strcpy(nm, shkname(mtmp));
        if (mdat != &mons[PM_SHOPKEEPER] || do_invis) {
            Strcpy(t, pm_name);
            np_add(t, sizeof t, adj);
            nhfa_fill(nm, sizeof nm, NHL_P("monster phrase", "%s the %s"),
                    shkname(mtmp), t, 0);
        } else if (has_adjectives) {
            np_add(nm, sizeof nm, adj);
        }
        (void) strncpy(buf, nm, bufsz - 1);
        buf[bufsz - 1] = '\0';
        return buf;
    }

    if (do_hallu) {
        char rnamecode;
        char *rname = rndmonnam(&rnamecode);
        const char *hn = 0;

        /* bogusmon() leaves its prefix code just before the name; the
           catalog key is the line of dat/bogusmon.txt with that code */
        if (rnamecode && rname[-1] == rnamecode)
            hn = nhl10n_pgettext_opt("hallucinatory monster name",
                                     rname - 1);
        Strcpy(nm, hn ? hn : nhfa_name(rname));
        name_at_start = bogon_is_pname(rnamecode);
    } else if (do_name && has_mgivenname(mtmp)) {
        char *name = MGIVENNAME(mtmp);

        if (mdat == &mons[PM_GHOST]) {
            nhfa_fill(nm, sizeof nm, NHL_P("monster phrase", "%s's ghost"),
                    name, 0, 0);
            name_at_start = TRUE;
        } else if (called) {
            Strcpy(t, pm_name);
            np_add(t, sizeof t, adj);
            nhfa_fill(nm, sizeof nm, NHL_P("noun phrase", "%s called %s"), t,
                    name, 0);
            adj[0] = '\0', has_adjectives = FALSE;
            name_at_start = (boolean) type_is_pname(mdat);
        } else {
            Strcpy(nm, name);
            name_at_start = TRUE;
        }
    } else if (is_mplayer(mdat) && !In_endgame(&u.uz)) {
        Strcpy(nm, nhfa_rank(rank_of((int) mtmp->m_lev, monsndx(mdat),
                                     (boolean) mtmp->female)));
        name_at_start = FALSE;
    } else {
        Strcpy(nm, pm_name);
        name_at_start = (boolean) type_is_pname(mdat);
    }
    np_add(nm, sizeof nm, adj);

    if (name_at_start && (article == ARTICLE_YOUR || !has_adjectives))
        article = ARTICLE_NONE;
    else if ((mdat->geno & G_UNIQ) != 0 && article == ARTICLE_A)
        article = ARTICLE_THE;

    switch (article) {
    case ARTICLE_YOUR:
        nhfa_fill(buf, bufsz, NHL_P("noun phrase", "your %s"), nm, 0, 0);
        break;
    case ARTICLE_A:
        (void) nhfa_an(buf, bufsz, nm);
        break;
    default:
        (void) strncpy(buf, nm, bufsz - 1);
        buf[bufsz - 1] = '\0';
        break;
    }
    (void) nhl10n_utf8_trim_partial(buf);
    return buf;
}

/* rank titles, role names, ... from the interface catalog */
const char *
nhfa_rank(const char *en)
{
    const char *t;

    if (!en || nhfa_is_local(en))
        return en;
    if ((t = nhl10n_pgettext_opt("rank title", en)) != 0)
        return t;
    if ((t = nhl10n_pgettext_opt((char *) 0, en)) == 0 && strlen(en) < 60) {
        char ub[64]; /* goddesses are "_Name" in role.c */

        Sprintf(ub, "_%s", en);
        if ((t = nhl10n_gettext(ub)) != ub)
            return t;
    }
    return nhl10n_gettext(en);
}

/* "himself"/"herself"/"itself"/"themselves" */
const char *
nhfa_self(int pronoun)
{
    (void) pronoun; /* Persian has no gender here */
    return NHL_P("monster phrase", "itself");
}

/* status line words (hunger, encumbrance, conditions) */
const char *
nhfa_status(const char *en)
{
    const char *t;

    if (!en || !*en || !nhfa_on())
        return en;
    t = nhl10n_pgettext_opt("status", en);
    return t ? t : en;
}

/* status field format (" St:%s"), used only if argument-compatible */
const char *
nhfa_status_fmt(const char *fmt)
{
    const char *t;

    if (!fmt || !nhfa_on())
        return fmt;
    t = nhl10n_pgettext_opt("status field", fmt);
    return (t && nhl10n_formats_compatible(fmt, t)) ? t : fmt;
}

/* spell name for menus and messages */
const char *
nhfa_spell(const char *en)
{
    const char *t;

    if (!en || !*en || !nhfa_on())
        return en;
    t = nhl10n_pgettext_opt("spell name", en);
    return t ? t : en;
}

/* conjugated English verb from otense()/vtense() ("glows") */
const char *
nhfa_verb(const char *en)
{
    const char *t;

    if (!en || !*en || !nhfa_on())
        return en;
    t = nhl10n_pgettext_opt("verb", en);
    return t ? t : en;
}

#else /* !NH_L10N */

/* ISO C forbids an empty translation unit */
typedef int nhl10n_fa_unused_t;

#endif /* NH_L10N */

/*nhl10n_fa.c*/
