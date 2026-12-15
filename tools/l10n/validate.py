#!/usr/bin/env python3
"""Validate NetHack-FA translation catalogs.

    python3 tools/l10n/validate.py [PO_DIR_OR_FILES...] [--pot-dir DIR]
                                   [--strict] [--quiet]

Default: every localization/fa/*.po against localization/pot/<same>.pot,
plus localization/fa/glossary.json.

Errors (exit status 1):
  * malformed PO syntax, bad escapes, invalid UTF-8, header without
    charset=UTF-8, duplicate (msgctxt, msgid);
  * printf specifier parity: a translated c-format entry must consume
    exactly the same argument types (positional %n$ reordering allowed);
    %n is never allowed;
  * quest-text placeholders (%p, %d, %l, %o, %O, %G ...): the translation
    must contain the same multiset of placeholders;
  * bidi embedding/override controls (U+202A..U+202E) in a translation;
  * glossary.json not valid JSON / duplicate terms / empty fields.
Warnings (exit 1 only with --strict):
  * msgids missing from the .po that exist in the .pot (not merged yet),
    and obsolete entries present only in the .po;
  * leading/trailing whitespace or trailing newline differs from msgid;
  * Arabic YEH (U+064A) / KAF (U+0643) / Arabic-Indic digits instead of the
    Persian forms (U+06CC, U+06A9, U+06F0..U+06F9);
  * translation identical to the English msgid (likely untranslated copy).
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys
from collections import Counter
from typing import List, Optional, Tuple

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nhl10n_common import (REPO, QUEST_SUBST_RE, c_format_signature,  # noqa: E402
                           c_format_specs, read_po)

BIDI_BAD = re.compile("[\u202a-\u202e]")
ARABIC_FORMS = re.compile("[\u064a\u0643\u0660-\u0669]")


class Report:
    def __init__(self, quiet: bool):
        self.errors: List[str] = []
        self.warnings: List[str] = []
        self.quiet = quiet

    def err(self, msg: str):
        self.errors.append(msg)

    def warn(self, msg: str):
        self.warnings.append(msg)


def ws_shape(s: str) -> Tuple[bool, bool, bool]:
    return (s[:1].isspace() if s else False, s[-1:].isspace() if s else False,
            s.endswith("\n"))


def check_po(path: str, pot: Optional[str], rep: Report, component: str) -> dict:
    header, entries, errors = read_po(path)
    for e in errors:
        rep.err(e)
    stats = Counter()
    if header is None:
        rep.err(f"{path}: missing PO header")
    elif "charset=UTF-8" not in header.msgstr:
        rep.err(f"{path}: header must declare charset=UTF-8")
    seen = {}
    quests = component.startswith("quests")
    # the Guidebook is prose, not printf input: a literal `%' there is not a conversion
    docs = component.startswith("guidebook")
    for e in entries:
        where = f"{path}:{e.lineno}"
        if e.key in seen:
            rep.err(f"{where}: duplicate entry (first at line {seen[e.key]}): {e.msgid[:50]!r}")
            continue
        seen[e.key] = e.lineno
        if e.obsolete:
            stats["obsolete"] += 1
            continue
        stats["total"] += 1
        if e.fuzzy:
            stats["fuzzy"] += 1
        if not e.msgstr and not any(e.msgstr_plural.values()):
            stats["untranslated"] += 1
            continue
        strs = [e.msgstr] if e.msgid_plural is None else list(e.msgstr_plural.values())
        for tr in strs:
            if not tr:
                continue
            is_c = "c-format" in e.flags or (
                "no-c-format" not in e.flags and not quests and not docs and c_format_specs(e.msgid))
            if is_c:
                if re.search(r"%(?:\d+\$)?[-+ #0']*\d*(?:\.\d+)?[hlLzjt]*n", tr):
                    rep.err(f"{where}: %n is not allowed in a translation")
                a, b = c_format_signature(e.msgid), c_format_signature(tr)
                if b is None:
                    rep.err(f"{where}: invalid printf format in translation "
                            "(mixed or gapped positional arguments)")
                elif a is not None and a != b:
                    rep.err(f"{where}: printf argument mismatch {a} vs {b} "
                            f"for {e.msgid[:60]!r}")
            if quests:
                pa = Counter(QUEST_SUBST_RE.findall(e.msgid))
                pb = Counter(QUEST_SUBST_RE.findall(tr))
                if pa != pb:
                    rep.err(f"{where}: quest placeholders differ: "
                            f"{sorted(pa.elements())} vs {sorted(pb.elements())}")
            if BIDI_BAD.search(tr):
                rep.err(f"{where}: bidi embedding/override control (U+202A-202E) "
                        "in translation; use LRM/RLM or isolates (U+2066-2069)")
            if ws_shape(e.msgid) != ws_shape(tr):
                rep.warn(f"{where}: leading/trailing whitespace or final newline "
                         "differs from msgid")
            if ARABIC_FORMS.search(tr):
                rep.warn(f"{where}: Arabic YEH/KAF or Arabic-Indic digit; "
                         "use Persian \u06cc / \u06a9 / \u06f0-\u06f9")
            if tr == e.msgid and re.search(r"[A-Za-z]{3}", tr):
                rep.warn(f"{where}: translation identical to English msgid")
        if not e.fuzzy:
            stats["translated"] += 1
    if pot and os.path.exists(pot):
        _, pent, perr = read_po(pot)
        for e in perr:
            rep.err(e)
        pkeys = {e.key for e in pent}
        pokeys = {e.key for e in entries if not e.obsolete}
        missing = pkeys - pokeys
        extra = pokeys - pkeys
        stats["missing"] = len(missing)
        stats["not_in_pot"] = len(extra)
        if missing:
            rep.warn(f"{path}: {len(missing)} msgids from {os.path.basename(pot)} "
                     "are missing (run merge)")
        if extra:
            rep.warn(f"{path}: {len(extra)} entries not in {os.path.basename(pot)} "
                     "(obsolete; run merge)")
    return dict(stats)


def check_glossary(path: str, rep: Report) -> int:
    try:
        raw = open(path, "rb").read()
        data = json.loads(raw.decode("utf-8"))
    except UnicodeDecodeError as ex:
        rep.err(f"{path}: invalid UTF-8 ({ex})")
        return 0
    except json.JSONDecodeError as ex:
        rep.err(f"{path}: invalid JSON ({ex})")
        return 0
    terms = data.get("terms") if isinstance(data, dict) else None
    if not isinstance(terms, list):
        rep.err(f"{path}: expected an object with a 'terms' list")
        return 0
    seen = {}
    for i, t in enumerate(terms):
        if not isinstance(t, dict) or not t.get("en") or not t.get("fa") \
                or not t.get("category"):
            rep.err(f"{path}: term #{i} needs non-empty en, fa, category")
            continue
        k = (t["en"], t.get("context", ""))
        if k in seen:
            rep.err(f"{path}: duplicate term {t['en']!r} (also #{seen[k]})")
        seen[k] = i
        if ARABIC_FORMS.search(t["fa"]):
            rep.warn(f"{path}: term {t['en']!r} uses Arabic YEH/KAF/digits")
        if BIDI_BAD.search(t["fa"]):
            rep.err(f"{path}: term {t['en']!r} contains bidi override controls")
    return len(terms)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Validate NetHack-FA catalogs")
    ap.add_argument("paths", nargs="*")
    ap.add_argument("--pot-dir", default=os.path.join(REPO, "localization", "pot"))
    ap.add_argument("--glossary", default=os.path.join(REPO, "localization", "fa",
                                                       "glossary.json"))
    ap.add_argument("--strict", action="store_true", help="warnings are errors")
    ap.add_argument("--quiet", action="store_true", help="only print summary")
    ap.add_argument("--max-print", type=int, default=200)
    a = ap.parse_args(argv)

    paths = a.paths or [os.path.join(REPO, "localization", "fa")]
    pos: List[str] = []
    for p in paths:
        if os.path.isdir(p):
            pos.extend(sorted(glob.glob(os.path.join(p, "*.po"))))
        else:
            pos.append(p)
    rep = Report(a.quiet)
    total = Counter()
    for p in pos:
        comp = os.path.splitext(os.path.basename(p))[0]
        pot = os.path.join(a.pot_dir, comp + ".pot")
        st = check_po(p, pot, rep, comp)
        total.update(st)
        if not a.quiet:
            print(f"{os.path.relpath(p, REPO)}: {st.get('total', 0)} entries, "
                  f"{st.get('translated', 0)} translated, {st.get('fuzzy', 0)} fuzzy, "
                  f"{st.get('missing', 0)} missing vs pot")
    nterms = 0
    if a.glossary and os.path.exists(a.glossary):
        nterms = check_glossary(a.glossary, rep)
        if not a.quiet:
            print(f"{os.path.relpath(a.glossary, REPO)}: {nterms} terms")
    for w in rep.warnings[:a.max_print]:
        print("warning:", w)
    if len(rep.warnings) > a.max_print:
        print(f"... {len(rep.warnings) - a.max_print} more warnings")
    for e in rep.errors[:a.max_print]:
        print("error:", e)
    if len(rep.errors) > a.max_print:
        print(f"... {len(rep.errors) - a.max_print} more errors")
    print(f"validate: {len(pos)} files, {total.get('total', 0)} entries, "
          f"{total.get('translated', 0)} translated, {len(rep.errors)} errors, "
          f"{len(rep.warnings)} warnings")
    if rep.errors or (a.strict and rep.warnings):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
