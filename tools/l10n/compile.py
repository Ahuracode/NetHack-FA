#!/usr/bin/env python3
"""Compile one or more .po files into a single GNU .mo catalog.

    python3 tools/l10n/compile.py -o nhl10n-fa.mo localization/fa/*.po

Pure Python (no msgfmt needed, so it runs on the Windows CI runner too).
Fuzzy and untranslated entries are skipped, exactly like msgfmt.  Entries
that fail validate.py's hard checks (format parity, invalid UTF-8) are also
skipped unless --keep-invalid is given; the runtime re-checks anyway.
Context-qualified entries are stored as "ctx\\x04msgid" (gettext convention).
"""
from __future__ import annotations

import glob
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nhl10n_common import c_format_signature, read_po  # noqa: E402


def entry_ok(e) -> bool:
    if "c-format" in e.flags:
        a, b = c_format_signature(e.msgid), c_format_signature(e.msgstr)
        if a is None or b is None or a != b:
            return False
    return True


def build_mo(pairs) -> bytes:
    pairs = sorted(pairs, key=lambda kv: kv[0])
    n = len(pairs)
    ids = b""
    strs = b""
    id_tab, str_tab = [], []
    for k, v in pairs:
        id_tab.append((len(k), len(ids)))
        ids += k + b"\0"
        str_tab.append((len(v), len(strs)))
        strs += v + b"\0"
    hdr = 7 * 4
    o_ids = hdr
    o_strs = o_ids + n * 8
    o_data = o_strs + n * 8
    out = struct.pack("<7I", 0x950412DE, 0, n, o_ids, o_strs, 0, o_data)
    for ln, off in id_tab:
        out += struct.pack("<2I", ln, o_data + off)
    for ln, off in str_tab:
        out += struct.pack("<2I", ln, o_data + len(ids) + off)
    return out + ids + strs


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--keep-invalid", action="store_true")
    ap.add_argument("po", nargs="+")
    a = ap.parse_args(argv)
    pairs = {}
    header = (b"Content-Type: text/plain; charset=UTF-8\n"
              b"Content-Transfer-Encoding: 8bit\n")
    skipped = 0
    paths = []
    for p in a.po:
        paths.extend(sorted(glob.glob(p)) or [p])
    for p in paths:
        _, entries, errors = read_po(p)
        if errors:
            for er in errors:
                print("error:", er, file=sys.stderr)
            return 1
        for e in entries:
            if not e.translated:
                continue
            if not a.keep_invalid and not entry_ok(e):
                skipped += 1
                continue
            key = e.msgid if e.msgctxt is None else e.msgctxt + "\x04" + e.msgid
            pairs[key.encode("utf-8")] = e.msgstr.encode("utf-8")
    pairs[b""] = header
    data = build_mo(pairs.items())
    with open(a.output, "wb") as f:
        f.write(data)
    print(f"{a.output}: {len(pairs) - 1} translations"
          + (f", {skipped} skipped (invalid)" if skipped else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
