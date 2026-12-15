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
    ("slams", "slam"),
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

# body part words (polyself.c mbodypart()); used as "your %s" and
# pluralized at run time, so give the singular noun
_BP = "body part from mbodypart(); singular noun"
TERMS += [("body part", w, _BP) for w in (
    "abdomen",
    "addled",
    "anal fin",
    "anterior segment",
    "appendage",
    "arm",
    "backbone",
    "beam",
    "bill",
    "blood",
    "body",
    "book lung",
    "cap area",
    "caudal fin",
    "center",
    "central core",
    "cephalothorax",
    "cerebral area",
    "cilia",
    "claw tip",
    "claw",
    "clawed",
    "clitellum",
    "cornea",
    "currents",
    "dark spot",
    "digestive tract",
    "dorsal fin",
    "edge",
    "equator",
    "eye",
    "face",
    "feathers",
    "fin",
    "finger",
    "fingertip",
    "finned",
    "foot",
    "foreclaw",
    "forehoof",
    "foreleg",
    "forelimb",
    "forked tongue",
    "front",
    "fur",
    "gill",
    "gills",
    "grasp",
    "grasped",
    "hair",
    "hand",
    "handed",
    "head",
    "hemolymph",
    "hoof tip",
    "hooved",
    "hypha",
    "interior",
    "juices",
    "labrum",
    "large scale tip",
    "large scale",
    "leading edge",
    "leg",
    "length",
    "life force",
    "light headed",
    "light sensitive cell",
    "lower appendage",
    "lower current",
    "lower pseudopod",
    "lower tentacle tip",
    "lower tentacle",
    "lung",
    "mane",
    "middle",
    "minor current",
    "mycelium",
    "neck",
    "nose",
    "nostril",
    "olfactory nerve",
    "optic nerve",
    "over stretched",
    "palped",
    "paw",
    "pawed",
    "pectoral fin",
    "pedipalp",
    "peduncle",
    "pelvic axillary",
    "pelvic fin",
    "played out",
    "posterior segment",
    "posterior setae",
    "posterior",
    "premaxillary",
    "prostomium",
    "pseudopod extension",
    "pseudopod extremity",
    "pseudopod root",
    "pseudopod",
    "ray",
    "rayed",
    "rear claw tip",
    "rear claw",
    "rear hoof tip",
    "rear hoof",
    "rear leg",
    "rear limb",
    "rear paw",
    "rear region",
    "rear scale",
    "region",
    "retina",
    "rhizome tip",
    "rhizome",
    "ripples",
    "root",
    "rotational",
    "scale gap",
    "scale gapped",
    "scales",
    "segment",
    "segmented",
    "sensor",
    "setae",
    "skin",
    "spine",
    "spores",
    "sporulated",
    "spun out",
    "stalk",
    "stomach",
    "strand",
    "stranded",
    "surface",
    "swirl",
    "swirled",
    "tarsus",
    "tentacle tip",
    "tentacle",
    "tentacled",
    "toe",
    "trunk",
    "vestigial limb",
    "viscous",
    "visual area",
    "wing tip",
    "wing",
    "winged",
    )]

# status line words passed through nhfa_status() / the win32 condition
# fields; keep them short (the status line is narrow)
_ST = "status line word; keep it short"
TERMS += [("status", w, _ST) for w in (
    "Satiated", "Hungry  ", "Weak    ", "Fainting", "Fainted ", "Starved ",
    "Burdened", "Stressed", "Strained", "Overtaxed", "Overloaded",
    "Bare", "Blind", "Busy", "Conf", "Deaf", "Iron", "Fly", "FoodPois",
    "Glow", "Grab", "Hallu", "Held", "Icy", "Lava", "Lev", "Parlyz", "Ride",
    "Zzz", "Slime", "Slip", "Stone", "Strngl", "Stun", "Sub", "TermIll",
    "Teth", "Trap", "Out", "Legs", "Uhold")]

# status field formats (botl.c initblstats[]); the value replaces %s
_SF = "status field format; keep %s and the leading space"
TERMS += [("status field", w, _SF) for w in (
    " St:%s", " Dx:%s", " Co:%s", " In:%s", " Wi:%s", " Ch:%s", " S:%s",
    " Pw:%s", " Xp:%s", " AC:%s", " HD:%s", " T:%s", " HP:%s")]
