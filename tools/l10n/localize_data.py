#!/usr/bin/env python3
"""Write translated copies of the text files the game shows whole.

    python3 tools/l10n/localize_data.py [--lang fa] [--dat DIR] [--doc DIR]

For every help-style file in dat/ (help, hh, history, opthelp, optmenu,
usagehlp, wizhelp, keyhelp, cmdhelp) this writes dat/<name>-<lang>, and for
doc/Guidebook.txt it writes doc/Guidebook-<lang>.txt.  The files are split
into units exactly the way tools/l10n/extract.py splits them (paragraphs, or
lines for cmdhelp), each unit is replaced by its msgstr from
localization/<lang>/{help,guidebook}.po when one exists, and everything else
(blank lines, comments, untranslated units) is kept as it was.

The game (NH_L10N builds) opens <name>-<lang> instead of <name> when the
interface language is <lang> and the translated file exists (see
nhl10n_display_file() in src/nhl10n.c).  Files the game reads line by line
or block by block (rumors, oracles, engravings, epitaphs, data.base,
tribute) are translated at run time instead and need nothing here.
"""
from __future__ import annotations

import argparse
import os
import re
import sys
import textwrap

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nhl10n_common import REPO, read_po  # noqa: E402

PARA_FILES = ["help", "hh", "history", "opthelp", "optmenu", "usagehlp",
              "wizhelp", "keyhelp"]
LINE_FILES = ["cmdhelp"]


def load(lang: str, comp: str) -> dict:
    p = os.path.join(REPO, "localization", lang, comp + ".po")
    if not os.path.exists(p):
        return {}
    _, ents, _ = read_po(p)
    return {e.msgid: e.msgstr for e in ents
            if e.translated and not e.msgctxt and e.msgstr}


def reflow(orig: list, text: str) -> list:
    """Re-wrap a translated prose paragraph to the width of the original.

    Only plain prose is re-wrapped: every original line has the same
    indentation and no tabs or column alignment (runs of 3+ spaces).
    Anything else (tables, key lists, headings, verse) keeps the
    translator's line breaks.
    """
    if len(orig) < 2 or any("\t" in l or re.search(r"\S {3,}\S", l) for l in orig):
        return text.split("\n")
    first = len(orig[0]) - len(orig[0].lstrip(" "))
    ind = len(orig[1]) - len(orig[1].lstrip(" "))
    if any(len(l) - len(l.lstrip(" ")) != ind for l in orig[2:]):
        return text.split("\n")
    tl = text.split("\n")
    if any("\t" in l or re.search(r"\S {3,}\S", l) for l in tl):
        return tl
    width = max(len(l) for l in orig)
    words = " ".join(l.strip() for l in tl)
    return textwrap.wrap(words, width=width, initial_indent=" " * first,
                         subsequent_indent=" " * ind,
                         break_long_words=False, break_on_hyphens=False) or tl


def by_paragraphs(src: str, tr: dict, skip_hash: bool = False):
    out, buf, n = [], [], 0

    def flush():
        nonlocal n
        if buf:
            key = "\n".join(buf)
            t = tr.get(key)
            if t:
                n += 1
                out.extend(reflow(buf, t))
            else:
                out.extend(buf)
            buf.clear()

    for ln in open(src, encoding="latin-1").read().split("\n"):
        if skip_hash and ln.startswith("#"):
            flush()
            out.append(ln)
            continue
        if not ln.strip():
            flush()
            out.append(ln)
            continue
        buf.append(ln)
    flush()
    return "\n".join(out), n


def by_lines(src: str, tr: dict):
    out, n = [], 0
    for ln in open(src, encoding="latin-1").read().split("\n"):
        if ln.strip() and not ln.startswith("#") and tr.get(ln):
            out.append(tr[ln]); n += 1
        else:
            out.append(ln)
    return "\n".join(out), n


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lang", default="fa")
    ap.add_argument("--dat", default=os.path.join(REPO, "dat"))
    ap.add_argument("--doc", default=os.path.join(REPO, "doc"))
    a = ap.parse_args(argv)
    hp = load(a.lang, "help")
    gb = load(a.lang, "guidebook")
    jobs = [(os.path.join(a.dat, f), os.path.join(a.dat, f"{f}-{a.lang}"), "p", hp)
            for f in PARA_FILES]
    jobs += [(os.path.join(a.dat, f), os.path.join(a.dat, f"{f}-{a.lang}"), "l", hp)
             for f in LINE_FILES]
    jobs.append((os.path.join(a.doc, "Guidebook.txt"),
                 os.path.join(a.doc, f"Guidebook-{a.lang}.txt"), "p", gb))
    for src, dst, kind, tr in jobs:
        if not os.path.exists(src):
            print(f"skip (missing): {src}")
            continue
        text, n = by_paragraphs(src, tr) if kind == "p" else by_lines(src, tr)
        with open(dst, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"{os.path.basename(dst)}: {n} units translated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
