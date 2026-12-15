#!/usr/bin/env python3
"""Fill msgstr values of a .po file from a tab-separated list.

    python3 tools/l10n/import_tsv.py localization/fa/objects.po FILE.tsv [...]

Each non-empty, non-# line is  msgctxt<TAB>msgid<TAB>msgstr  (msgctxt may
be empty).  C escapes \\n, \\t, \\" and \\\\ are understood in msgid/msgstr.
Entries not present in the .po are reported and skipped; a filled entry
loses its fuzzy flag.  Nothing else in the file changes.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nhl10n_common import read_po, write_po  # noqa: E402


def unesc(s):
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == "\\" and i + 1 < len(s):
            n = s[i + 1]
            out.append({"n": "\n", "t": "\t", '"': '"', "\\": "\\"}.get(n, "\\" + n))
            i += 2
            continue
        out.append(c)
        i += 1
    return "".join(out)


def main(argv):
    po, tsvs = argv[0], argv[1:]
    _, ents, errs = read_po(po)
    if errs:
        print("\n".join(errs), file=sys.stderr)
        return 2
    header = open(po, encoding="utf-8").read().split("\n\n", 1)[0] + "\n"
    idx = {(e.msgctxt or "", e.msgid): e for e in ents}
    n = miss = 0
    for t in tsvs:
        for ln, line in enumerate(open(t, encoding="utf-8"), 1):
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) != 3:
                print(f"{t}:{ln}: expected 3 tab-separated fields", file=sys.stderr)
                miss += 1
                continue
            ctx, mid, ms = (unesc(p) for p in parts)
            e = idx.get((ctx, mid))
            if e is None:
                print(f"{t}:{ln}: not in {po}: [{ctx}] {mid!r}", file=sys.stderr)
                miss += 1
                continue
            e.msgstr = ms
            if "fuzzy" in e.flags:
                e.flags.remove("fuzzy")
            n += 1
    write_po(po, ents, header)
    print(f"{po}: {n} filled, {miss} skipped")
    return 1 if miss else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
