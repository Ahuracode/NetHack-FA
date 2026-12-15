#!/usr/bin/env python3
"""Generate localization/fa/glossary.json (the reviewed core terminology).

The source of truth is the TERMS table below; '_' in a Persian string stands
for ZERO WIDTH NON-JOINER (U+200C, «نیم‌فاصله»), which Persian orthography
needs inside compounds (e.g. باستان‌شناس).  Edit here, then run:

    python3 tools/l10n/make_glossary.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "localization", "fa", "glossary.json")

# (en, fa, category, note)
TERMS = [
    # ---- roles (role.c)
    ("Archeologist", "باستان_شناس", "role", ""),
    ("Barbarian", "بربر", "role", ""),
    ("Caveman", "مرد غارنشین", "role", "female form: Cavewoman"),
    ("Cavewoman", "زن غارنشین", "role", ""),
    ("Healer", "شفاگر", "role", ""),
    ("Knight", "شوالیه", "role", ""),
    ("Monk", "راهب", "role", ""),
    ("Priest", "روحانی", "role", "gender-neutral in Persian; same for Priestess"),
    ("Priestess", "روحانی", "role", "زن روحانی only where gender must be explicit"),
    ("Rogue", "دزد", "role", "the role, not the adjective"),
    ("Ranger", "تکاور", "role", ""),
    ("Samurai", "سامورایی", "role", ""),
    ("Tourist", "گردشگر", "role", ""),
    ("Valkyrie", "والکیری", "role", ""),
    ("Wizard", "جادوگر", "role", "also the Wizard of Yendor: «جادوگر یندور»"),
    # ---- races
    ("human", "انسان", "race", "adjective form: انسان"),
    ("elf", "اِلف", "race", "Tolkien-tradition Persian; plural اِلف_ها"),
    ("dwarf", "کوتوله", "race", "plural کوتوله_ها"),
    ("gnome", "گنوم", "race", "plural گنوم_ها"),
    ("orc", "اورک", "race", "plural اورک_ها"),
    ("elven", "اِلفی", "race", "adjective"),
    ("dwarvish", "کوتوله_ای", "race", "adjective"),
    ("gnomish", "گنومی", "race", "adjective"),
    ("orcish", "اورکی", "race", "adjective"),
    # ---- gender
    ("male", "مرد", "gender", "for animals/monsters: نر"),
    ("female", "زن", "gender", "for animals/monsters: ماده"),
    ("neuter", "خنثی", "gender", ""),
    # ---- alignment
    ("lawful", "قانون_مدار", "alignment", ""),
    ("neutral", "بی_طرف", "alignment", ""),
    ("chaotic", "آشوب_گرا", "alignment", ""),
    ("unaligned", "بی_گرایش", "alignment", ""),
    ("alignment", "گرایش", "alignment", ""),
    # ---- attributes / status line
    ("Strength", "قدرت", "attribute", "status abbreviation St: → قدرت:"),
    ("Dexterity", "چابکی", "attribute", ""),
    ("Constitution", "بنیه", "attribute", ""),
    ("Intelligence", "هوش", "attribute", ""),
    ("Wisdom", "خرد", "attribute", ""),
    ("Charisma", "جذابیت", "attribute", ""),
    ("hit points", "جان", "status", "HP"),
    ("power", "توان", "status", "Pw (spell energy)"),
    ("energy", "انرژی", "status", ""),
    ("armor class", "ردهٔ زره", "status", "AC"),
    ("experience level", "سطح تجربه", "status", "Xp"),
    ("experience points", "امتیاز تجربه", "status", "Exp"),
    ("dungeon level", "طبقه", "status", "Dlvl"),
    ("turn", "نوبت", "status", "T:"),
    ("score", "امتیاز", "status", ""),
    ("gold", "طلا", "status", "$"),
    ("Hungry", "گرسنه", "status", ""),
    ("Weak", "ضعیف", "status", "from hunger"),
    ("Fainting", "در حال غش", "status", ""),
    ("Satiated", "سیر", "status", ""),
    ("Burdened", "سنگین_بار", "status", "encumbrance 1"),
    ("Stressed", "تحت فشار", "status", "encumbrance 2"),
    ("Strained", "در تقلا", "status", "encumbrance 3"),
    ("Overtaxed", "از پا افتاده", "status", "encumbrance 4"),
    ("Overloaded", "بیش از حد بار", "status", "encumbrance 5"),
    ("Confused", "گیج", "status", "Conf"),
    ("Stunned", "منگ", "status", "Stun"),
    ("Blind", "کور", "status", ""),
    ("Deaf", "ناشنوا", "status", ""),
    ("Hallucinating", "دچار توهم", "status", "Hallu"),
    ("Food Poisoning", "مسمومیت غذایی", "status", "FoodPois"),
    ("Ill", "بیمار", "status", "TermIll"),
    ("Slimed", "لجنی", "status", "turning into green slime"),
    ("Stoned", "در حال سنگ شدن", "status", "petrification in progress"),
    ("Strangled", "در حال خفگی", "status", "Strngl"),
    ("Levitation", "معلق_ماندن", "status", "Lev"),
    ("Flying", "پرواز", "status", "Fly"),
    ("Riding", "سواری", "status", "Ride"),
    # ---- object classes (inventory headings)
    ("Weapons", "سلاح_ها", "object class", ""),
    ("Armor", "زره_ها", "object class", "singular: زره"),
    ("Rings", "انگشترها", "object class", ""),
    ("Amulets", "گردن_آویزها", "object class", ""),
    ("Tools", "ابزارها", "object class", ""),
    ("Comestibles", "خوراکی_ها", "object class", ""),
    ("Potions", "معجون_ها", "object class", ""),
    ("Scrolls", "طومارها", "object class", ""),
    ("Spellbooks", "کتاب_های افسون", "object class", ""),
    ("Wands", "چوبدستی_ها", "object class", "magic wand = چوبدستی جادویی"),
    ("Coins", "سکه_ها", "object class", ""),
    ("Gems/Stones", "گوهرها/سنگ_ها", "object class", ""),
    ("Boulders/Statues", "تخته_سنگ_ها/تندیس_ها", "object class", ""),
    ("Iron balls", "گوی_های آهنی", "object class", ""),
    ("Chains", "زنجیرها", "object class", ""),
    ("Venoms", "زهرها", "object class", ""),
    # ---- BUC / identification
    ("blessed", "متبرک", "object state", ""),
    ("uncursed", "بی_نفرین", "object state", ""),
    ("cursed", "نفرین_شده", "object state", ""),
    ("identified", "شناسایی_شده", "object state", ""),
    ("unidentified", "ناشناخته", "object state", ""),
    ("rusty", "زنگ_زده", "object state", "erosion"),
    ("corroded", "خورده_شده", "object state", "erosion"),
    ("burnt", "سوخته", "object state", "erosion"),
    ("rotted", "پوسیده", "object state", "erosion"),
    ("fixed", "ضدزنگ", "object state", "erodeproof (rustproof etc.)"),
    # ---- world
    ("dungeon", "سیاه_چال", "world", "the Dungeons of Doom = سیاه_چال_های نابودی"),
    ("level", "طبقه", "world", "dungeon level; character level = سطح"),
    ("Amulet of Yendor", "گردن_آویز یندور", "world", "proper name, keep «یندور»"),
    ("Gnomish Mines", "معدن_های گنوم_ها", "world", "display only; never change dungeon.lua keys"),
    ("Minetown", "شهرک معدن", "world", ""),
    ("Sokoban", "سوکوبان", "world", ""),
    ("Oracle", "پیشگو", "world", "the Oracle of Delphi = پیشگوی دلفی"),
    ("Quest", "مأموریت", "world", "the role quest; display only (dungeon key stays English)"),
    ("Fort Ludios", "دژ لودیوس", "world", ""),
    ("Gehennom", "گهنوم", "world", "proper name, transliterated"),
    ("Astral Plane", "سطح اختری", "world", ""),
    ("Elemental Planes", "سطوح عنصری", "world", ""),
    ("altar", "محراب", "feature", ""),
    ("temple", "معبد", "feature", ""),
    ("shop", "مغازه", "feature", ""),
    ("shopkeeper", "مغازه_دار", "monster", ""),
    ("fountain", "چشمه", "feature", ""),
    ("sink", "سینک", "feature", "kitchen sink"),
    ("throne", "تخت پادشاهی", "feature", ""),
    ("grave", "گور", "feature", ""),
    ("trap", "تله", "feature", ""),
    ("door", "در", "feature", ""),
    ("staircase", "پلکان", "feature", "up/down stairs: پله_های بالا/پایین"),
    ("ladder", "نردبان", "feature", ""),
    ("boulder", "تخته_سنگ", "object", ""),
    ("corpse", "جسد", "object", ""),
    ("pet", "حیوان همراه", "monster", ""),
    ("god", "خدا", "religion", ""),
    ("goddess", "الهه", "religion", ""),
    ("prayer", "دعا", "religion", ""),
    ("luck", "بخت", "mechanic", ""),
    ("spell", "افسون", "magic", "to cast a spell = افسون خواندن"),
    ("Elbereth", "Elbereth", "magic", "engraving keyword: must stay Latin, the game matches it literally"),
    # ---- commands / verbs
    ("apply", "به_کار بردن", "command", ""),
    ("eat", "خوردن", "command", ""),
    ("drink", "نوشیدن", "command", "quaff"),
    ("read", "خواندن", "command", ""),
    ("zap", "به_کار انداختن چوبدستی", "command", ""),
    ("wield", "به دست گرفتن", "command", ""),
    ("wear", "پوشیدن", "command", ""),
    ("take off", "درآوردن", "command", ""),
    ("put on", "به تن کردن", "command", "rings/amulets/accessories: انداختن"),
    ("remove", "برداشتن", "command", "accessories"),
    ("drop", "انداختن", "command", ""),
    ("pick up", "برداشتن", "command", ""),
    ("throw", "پرتاب کردن", "command", ""),
    ("fire", "شلیک کردن", "command", ""),
    ("search", "جست_وجو", "command", ""),
    ("kick", "لگد زدن", "command", ""),
    ("pray", "دعا کردن", "command", ""),
    ("offer", "قربانی کردن", "command", "#offer at an altar"),
    ("engrave", "حک کردن", "command", ""),
    ("loot", "غارت کردن", "command", ""),
    ("open", "باز کردن", "command", ""),
    ("close", "بستن", "command", ""),
    ("chat", "گفت_وگو", "command", ""),
    ("ride", "سوار شدن", "command", ""),
    ("jump", "پریدن", "command", ""),
    ("cast", "افسون خواندن", "command", ""),
    ("inventory", "کوله_بار", "ui", "the player's carried items"),
    ("pack", "کوله_پشتی", "ui", "\"from your pack\""),
    # ---- UI
    ("Yes", "بله", "ui", ""),
    ("No", "نه", "ui", ""),
    ("Quit", "خروج", "ui", ""),
    ("Save", "ذخیره", "ui", ""),
    ("Options", "گزینه_ها", "ui", ""),
    ("Help", "راهنما", "ui", ""),
    ("Cancel", "لغو", "ui", ""),
    ("OK", "تأیید", "ui", ""),
    ("--More--", "--ادامه--", "ui", "tty/Windows message continuation marker"),
    ("Select all", "انتخاب همه", "ui", ""),
    ("menu", "فهرست", "ui", ""),
    ("message", "پیام", "ui", ""),
    ("Messages", "پیام_ها", "ui", "window title"),
    ("Status", "وضعیت", "ui", "window title"),
    ("Map", "نقشه", "ui", "window title"),
    ("Text", "متن", "ui", "window title"),
    ("You die...", "مُردی...", "ui", "death message"),
    ("Who are you?", "تو کیستی؟", "ui", "name prompt"),
    ("Shall I pick character's race, role, gender and alignment for you?",
     "نژاد، حرفه، جنسیت و گرایش شخصیتت را من انتخاب کنم؟", "ui", "character selection"),
    ("role", "حرفه", "ui", "character class"),
    ("race", "نژاد", "ui", ""),
    ("gender", "جنسیت", "ui", ""),
    ("character", "شخصیت", "ui", ""),
    ("tutorial", "آموزش", "ui", ""),
]


def main():
    seen = set()
    terms = []
    for en, fa, cat, note in TERMS:
        if en in seen:
            # same English word reused with a different meaning: keep both
            # entries apart by context
            ctx = cat
        else:
            ctx = ""
        seen.add(en)
        t = {"en": en, "fa": fa.replace("_", "\u200c"), "category": cat}
        if ctx:
            t["context"] = ctx
        if note:
            t["note"] = note.replace("_", "\u200c") if any(
                "\u0600" <= ch <= "\u06ff" for ch in note) else note
        terms.append(t)
    data = {
        "meta": {
            "language": "fa",
            "description": "NetHack-FA core terminology. Translators must use "
                           "these renderings; change them only by editing "
                           "tools/l10n/make_glossary.py and regenerating.",
            "orthography": "Persian YEH U+06CC and KAF U+06A9; ZWNJ U+200C "
                           "inside compounds; no Arabic YEH/KAF.",
            "terms": len(terms),
        },
        "terms": terms,
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print(f"{os.path.relpath(OUT)}: {len(terms)} terms")


if __name__ == "__main__":
    main()
