"""Shared helpers for the NetHack-FA localization tools.

Pure standard library (Python >= 3.8). No gettext dependency.
"""
from __future__ import annotations

import os
import re
from dataclasses import dataclass, field
from typing import Dict, Iterable, List, Optional, Tuple

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# Component -> list of .pot template basenames.  The eight player-facing
# components requested for the coverage report, plus one bucket for C string
# fragments that have not been triaged yet (shown separately, never mixed in).
COMPONENTS: Dict[str, List[str]] = {
    "Interface": ["interface"],
    "Messages": ["messages", "messages-dat"],
    "Monsters": ["monsters"],
    "Objects": ["objects"],
    "Grammar": ["grammar"],
    "Spells": ["spells"],
    "Quests": ["quests"],
    "Help": ["help"],
    "Documentation": ["guidebook"],
}
UNTRIAGED = {"Fragments (untriaged)": ["fragments"]}

# ---------------------------------------------------------------- printf specs
# C printf conversion specification (subset NetHack uses, incl. positional).
C_FMT_RE = re.compile(
    r"%(?:(?P<pos>\d+)\$)?[-+ #0']*(?:\*|\d+)?(?:\.(?:\*|\d+))?"
    r"(?P<len>hh|h|ll|l|L|z|j|t)?(?P<conv>[diouxXeEfFgGaAcspn%])"
)


def c_format_specs(s: str) -> List[Tuple[Optional[int], str]]:
    """Return the ordered list of (position, normalized-conversion) for a
    C format string, ignoring '%%'.  Width/precision '*' consume an int
    argument and are reported as ('*').
    """
    out: List[Tuple[Optional[int], str]] = []
    for m in C_FMT_RE.finditer(s):
        conv = m.group("conv")
        if conv == "%":
            continue
        whole = m.group(0)
        stars = whole.count("*")
        for _ in range(stars):
            out.append((None, "*"))
        ln = m.group("len") or ""
        pos = int(m.group("pos")) if m.group("pos") else None
        out.append((pos, ln + conv))
    return out


def c_format_signature(s: str) -> Optional[List[str]]:
    """Argument type sequence the format string consumes, honoring
    positional '%n$' arguments.  Returns None if positional and
    non-positional specs are mixed (invalid C)."""
    specs = c_format_specs(s)
    if not specs:
        return []
    positional = [p for p, _ in specs if p is not None]
    if positional and len(positional) != len([1 for p, c in specs if c != "*"]):
        return None
    if not positional:
        return [c for _, c in specs]
    by_pos: Dict[int, str] = {}
    for p, c in specs:
        if p is None:
            return None
        if p in by_pos and by_pos[p] != c:
            return None
        by_pos[p] = c
    n = max(by_pos)
    if sorted(by_pos) != list(range(1, n + 1)):
        return None
    return [by_pos[i] for i in range(1, n + 1)]


# NetHack quest text substitutions (%p, %c, %r, %R, %s, %S, %l, %L, %n, %o,
# %O, %g, %G, %H, %i, %Z, ... optionally followed by a modifier).
QUEST_SUBST_RE = re.compile(r"%[a-zA-Z](?:[pPAhHcCtsSn])?")

# ---------------------------------------------------------------- PO model


@dataclass
class Entry:
    msgid: str
    msgstr: str = ""
    msgctxt: Optional[str] = None
    refs: List[str] = field(default_factory=list)
    comments: List[str] = field(default_factory=list)  # extracted (#.)
    tcomments: List[str] = field(default_factory=list)  # translator (# )
    flags: List[str] = field(default_factory=list)
    msgid_plural: Optional[str] = None
    msgstr_plural: Dict[int, str] = field(default_factory=dict)
    obsolete: bool = False
    lineno: int = 0

    @property
    def key(self) -> Tuple[Optional[str], str]:
        return (self.msgctxt, self.msgid)

    @property
    def fuzzy(self) -> bool:
        return "fuzzy" in self.flags

    @property
    def translated(self) -> bool:
        if self.fuzzy or self.obsolete or not self.msgid:
            return False
        if self.msgid_plural is not None:
            return bool(self.msgstr_plural) and all(self.msgstr_plural.values())
        return bool(self.msgstr)


def po_escape(s: str) -> str:
    return (s.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t")
             .replace("\r", "\\r").replace("\n", "\\n"))


_UNESC = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"', "a": "\a",
          "b": "\b", "f": "\f", "v": "\v", "'": "'", "?": "?"}


def po_unescape(s: str, where: str = "") -> str:
    out = []
    i = 0
    while i < len(s):
        ch = s[i]
        if ch == "\\":
            if i + 1 >= len(s):
                raise ValueError(f"{where}: dangling backslash")
            nx = s[i + 1]
            if nx in _UNESC:
                out.append(_UNESC[nx])
                i += 2
                continue
            if nx in "01234567":
                j = i + 1
                while j < len(s) and j < i + 4 and s[j] in "01234567":
                    j += 1
                out.append(chr(int(s[i + 1:j], 8)))
                i = j
                continue
            if nx == "x":
                j = i + 2
                while j < len(s) and s[j] in "0123456789abcdefABCDEF":
                    j += 1
                out.append(chr(int(s[i + 2:j], 16)))
                i = j
                continue
            raise ValueError(f"{where}: unknown escape \\{nx}")
        out.append(ch)
        i += 1
    return "".join(out)


def _po_str_lines(keyword: str, s: str, width: int = 76) -> List[str]:
    esc = po_escape(s)
    if "\\n" not in esc[:-2] and len(esc) + len(keyword) + 3 <= width:
        return [f'{keyword} "{esc}"']
    # split after embedded newlines, then wrap long pieces on spaces
    pieces: List[str] = []
    cur = ""
    i = 0
    while i < len(esc):
        if esc.startswith("\\n", i) and not (i > 0 and esc[i - 1] == "\\" and
                                             (i < 2 or esc[i - 2] != "\\")):
            cur += "\\n"
            pieces.append(cur)
            cur = ""
            i += 2
            continue
        cur += esc[i]
        i += 1
    if cur:
        pieces.append(cur)
    lines = [f'{keyword} ""']
    for p in pieces:
        while len(p) > width:
            cut = p.rfind(" ", 0, width)
            if cut <= 0:
                break
            # never split inside an escape sequence
            if p[cut - 1] == "\\":
                break
            lines.append(f'"{p[:cut + 1]}"')
            p = p[cut + 1:]
        lines.append(f'"{p}"')
    return lines


def write_po(path: str, entries: Iterable[Entry], header: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(header)
        for e in entries:
            f.write("\n")
            for c in e.tcomments:
                f.write(f"# {c}\n" if c else "#\n")
            for c in e.comments:
                f.write(f"#. {c}\n")
            if e.refs:
                line = "#:"
                for r in e.refs:
                    if len(line) + len(r) + 1 > 78 and line != "#:":
                        f.write(line + "\n")
                        line = "#:"
                    line += " " + r
                f.write(line + "\n")
            if e.flags:
                f.write("#, " + ", ".join(e.flags) + "\n")
            if e.msgctxt is not None:
                f.write("\n".join(_po_str_lines("msgctxt", e.msgctxt)) + "\n")
            f.write("\n".join(_po_str_lines("msgid", e.msgid)) + "\n")
            if e.msgid_plural is not None:
                f.write("\n".join(_po_str_lines("msgid_plural", e.msgid_plural)) + "\n")
                for k in sorted(e.msgstr_plural or {0: "", 1: ""}):
                    f.write("\n".join(_po_str_lines(f"msgstr[{k}]", (e.msgstr_plural or {}).get(k, ""))) + "\n")
            else:
                f.write("\n".join(_po_str_lines("msgstr", e.msgstr)) + "\n")


class POError(Exception):
    pass


def read_po(path: str) -> Tuple[Optional[Entry], List[Entry], List[str]]:
    """Parse a PO/POT file.  Returns (header_entry, entries, errors).
    Errors are collected instead of raised so validate.py can report all."""
    errors: List[str] = []
    entries: List[Entry] = []
    header: Optional[Entry] = None
    raw = open(path, "rb").read()
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as ex:
        # locate line of the bad byte
        line = raw[:ex.start].count(b"\n") + 1
        errors.append(f"{path}:{line}: invalid UTF-8 ({ex.reason})")
        text = raw.decode("utf-8", errors="replace")
    cur: Optional[Entry] = None
    last_kw: Optional[str] = None
    seen_kw = False

    def finish():
        nonlocal cur, header, seen_kw
        if cur is not None and seen_kw:
            if cur.msgid == "" and cur.msgctxt is None and header is None and not entries:
                header = cur
            else:
                entries.append(cur)
        cur = None
        seen_kw = False

    for n, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if not s:
            finish()
            last_kw = None
            continue
        obsolete = False
        if s.startswith("#~"):
            obsolete = True
            s = s[2:].strip()
            if not s:
                continue
        if s.startswith("#") and not obsolete:
            if cur is not None and seen_kw:
                finish()
            if cur is None:
                cur = Entry(msgid="", lineno=n)
            if s.startswith("#:"):
                cur.refs.extend(s[2:].split())
            elif s.startswith("#,"):
                cur.flags.extend(x.strip() for x in s[2:].split(",") if x.strip())
            elif s.startswith("#."):
                cur.comments.append(s[2:].strip())
            elif s.startswith("#|"):
                pass
            else:
                cur.tcomments.append(s[1:].strip())
            continue
        m = re.match(r'^(msgctxt|msgid_plural|msgid|msgstr(?:\[(\d+)\])?)\s+"(.*)"$', s)
        if m:
            kw = m.group(1)
            if kw in ("msgctxt",) or (kw == "msgid" and seen_kw and last_kw not in ("msgctxt",)):
                if cur is not None and seen_kw:
                    finish()
            if cur is None:
                cur = Entry(msgid="", lineno=n)
            cur.obsolete = cur.obsolete or obsolete
            seen_kw = True
            try:
                val = po_unescape(m.group(3), f"{path}:{n}")
            except ValueError as ex:
                errors.append(str(ex))
                val = m.group(3)
            if kw == "msgctxt":
                cur.msgctxt = val
            elif kw == "msgid":
                cur.msgid = val
                cur.lineno = n
            elif kw == "msgid_plural":
                cur.msgid_plural = val
            elif kw == "msgstr":
                cur.msgstr = val
            else:
                cur.msgstr_plural[int(m.group(2))] = val
            last_kw = kw if not kw.startswith("msgstr[") else "msgstr[%s]" % m.group(2)
            continue
        m = re.match(r'^"(.*)"$', s)
        if m and cur is not None and last_kw:
            try:
                val = po_unescape(m.group(1), f"{path}:{n}")
            except ValueError as ex:
                errors.append(str(ex))
                val = m.group(1)
            if last_kw == "msgctxt":
                cur.msgctxt = (cur.msgctxt or "") + val
            elif last_kw == "msgid":
                cur.msgid += val
            elif last_kw == "msgid_plural":
                cur.msgid_plural = (cur.msgid_plural or "") + val
            elif last_kw == "msgstr":
                cur.msgstr += val
            else:
                k = int(last_kw[7:-1])
                cur.msgstr_plural[k] = cur.msgstr_plural.get(k, "") + val
            continue
        errors.append(f"{path}:{n}: malformed line: {line[:60]!r}")
    finish()
    return header, entries, errors


def word_count(s: str) -> int:
    return len(re.findall(r"[A-Za-z][A-Za-z'-]*", s))
