/* NetHack-FA 5.0.0	nhl10n_fa.h	Persian noun-phrase grammar (NH_L10N) */
/* Copyright (c) NetHack-FA contributors, 2026.                         */
/* NetHack may be freely redistributed.  See license for details.       */

#ifndef NHL10N_FA_H
#define NHL10N_FA_H

/* include after hack.h; see src/nhl10n_fa.c */
#ifdef NH_L10N

extern boolean nhfa_on(void);
extern void nhfa_suspend(boolean);
extern boolean nhfa_is_local(const char *);
extern char *nhfa_fill(char *, size_t, const char *, const char *,
                       const char *, const char *);
extern char *nhfa_plural(char *, size_t, const char *);
extern const char *nhfa_oname(int, const char *, boolean);
extern const char *nhfa_pmname(struct permonst *, int);
extern const char *nhfa_name(const char *);
extern char *nhfa_an(char *, size_t, const char *);
extern void nhfa_xname_parts(struct obj *, const char *, const char *,
                             const char *, int, boolean, boolean, boolean,
                             char *, size_t, char *, size_t);
extern char *nhfa_xname_join(struct obj *, const char *, const char *,
                             boolean, boolean, char *, size_t);
extern char *nhfa_doname(struct obj *, unsigned, const char *, const char *,
                         char *, size_t);
extern char *nhfa_corpse_xname(struct obj *, const char *, unsigned, char *,
                               size_t);
extern const char *nhfa_adjective(const char *);
extern void nhfa_tin_name(struct obj *, char *, size_t);
extern char *nhfa_yname(struct obj *, const char *, char *, size_t);
extern char *nhfa_x_monnam(struct monst *, int, const char *, int, boolean,
                           char *, size_t);
extern const char *nhfa_rank(const char *);
extern const char *nhfa_self(int);
/* implemented next to the static data they need */
extern const char *mbodypart_en(struct monst *, int); /* polyself.c */
extern int nhfa_tin_variety(struct obj *);            /* eat.c */
extern int nhfa_owner(struct obj *, char *, size_t);  /* shk.c */

extern const char *nhfa_verb(const char *);
extern const char *nhfa_spell(const char *);
extern const char *nhfa_status(const char *);
extern const char *nhfa_status_fmt(const char *);

#else /* !NH_L10N */

#define nhfa_verb(v) (v)
#define nhfa_spell(s) (s)
#define nhfa_status(s) (s)

#endif /* NH_L10N */
#endif /* NHL10N_FA_H */
