"""Words the engine hands to the noun-phrase grammar at run time.

src/nhl10n_fa.c looks these up by context; they never appear as NHL_P()
literals, so extract.py adds them to grammar.pot from this list.
Each item: (msgctxt, English msgid, translator note).
"""

_ADJ = "adjective passed to Adjmonnam()/x_monnam(); follows the noun"
TERMS = [
    ("monster adjective", w, _ADJ) for w in (
        "angry", "beautiful", "blind", "blinded", "falling", "immobile",
        "plain", "poor", "sleeping", "dead", "peaceful", "tame", "hostile",
        "unfortunate", "frightened", "wounded", "stunned", "confused",
        "trapped", "helpless", "stoned", "undead", "fleeing", "nearby",
    )
]

# conjugated English verbs produced by otense()/vtense() for Tobjnam(),
# yobjnam(), aobjnam(); singular and plural subjects.  The Persian verb
# ends the clause: «شمشیر تو می‌درخشد».
_VERB = "verb as produced by otense()/vtense(); a whole Persian verb form"
_VERBS = [
    ("glows", "glow"), ("slips", "slip"), ("falls", "fall"), ("stops", "stop"),
    ("vibrates", "vibrate"), ("fades", "fade"), ("explodes", "explode"),
    ("appears", "appear"), ("returns", "return"), ("evaporates", "evaporate"),
    ("shines", "shine"), ("shatters", "shatter"), ("resists", "resist"),
    ("misses", "miss"), ("burns", "burn"), ("vanishes", "vanish"),
    ("crumbles", "crumble"), ("disappears", "disappear"), ("breaks", "break"),
    ("flickers", "flicker"), ("quivers", "quiver"), ("pulsates", "pulsate"),
    ("twitches", "twitch"), ("tingles", "tingle"), ("rots", "rot"),
    ("dissipates", "dissipate"), ("implodes", "implode"), ("bursts", "burst"),
    ("softly glows", "softly glow"), ("faintly glows", "faintly glow"),
    ("violently glows", "violently glow"), ("suddenly vibrates", "suddenly vibrate"),
    ("is", "are"), ("hits", "hit"), ("lands", "land"), ("dilutes", "dilute"),
    ("materializes", "materialize"), ("tumbles", "tumble"), ("slides", "slide"),
    ("bounces", "bounce"), ("gleams", "gleam"), ("ignites", "ignite"),
    ("spills", "spill"), ("snaps", "snap"), ("rattles", "rattle"),
]
TERMS += [("verb", v, _VERB + " (singular subject)") for v, _ in _VERBS]
TERMS += [("verb", p, _VERB + " (plural subject)") for _, p in _VERBS]

# Samurai see these Japanese item names instead of the usual ones
# (objnam.c Japanese_items[]); "koto" is also the harp appearance.
_JP = "Japanese item name shown to Samurai (objnam.c)"
TERMS += [("object name", w, _JP) for w in (
    "wakizashi", "ninja-to", "nunchaku", "naginata", "osaku", "magic koto",
    "shito", "tanko", "kabuto", "yugake", "gunyoki", "sake")]
TERMS += [("object appearance", "koto", _JP)]
