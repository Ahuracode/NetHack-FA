#!/usr/bin/env python3
"""Extract translatable text from the NetHack 5.0.1 tree into .pot templates.

Usage:
    python3 tools/l10n/extract.py [--out localization/pot] [--stats FILE.json]
                                  [--csv FILE.csv]

No compiler and no gettext needed: C sources are scanned with a small lexer
that tracks the innermost function call around each string literal, so every
literal is classified by *how it reaches the player* (message format, prompt,
menu text, fragment, debug-only, ...).  Data files under dat/ and doc/ are
split into their natural units (line, block, entry, paragraph).

msgid conventions (these must match what the runtime layer looks up):
  * pline-family messages: msgid is the complete format string exactly as
    vpline() receives it.  You("feel %s.") is therefore "You feel %s.";
    You_hear()/You_feel()/You_see() produce one msgid per prefix variant the
    engine can build (e.g. "You hear ...", "You dream that you hear ...").
  * printf specifiers are kept verbatim; entries carrying them get
    "#, c-format".
  * monster / object / artifact names carry a msgctxt so identical English
    words used as different things ("orange" the color vs. the fruit) can be
    translated differently.
"""
from __future__ import annotations

import argparse
import csv
import glob
import json
import os
import re
import sys
from collections import Counter, OrderedDict, defaultdict
from typing import Dict, List, Optional, Tuple

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nhl10n_common import REPO, Entry, c_format_specs, word_count, write_po  # noqa: E402

# --------------------------------------------------------------------- C side

# function -> (index of format/text argument, list of prefixes the engine
# prepends before the text reaches vpline(), suffix)
MSG_FUNCS: Dict[str, Tuple[int, List[str], str]] = {
    "pline": (0, [""], ""),
    "Norep": (0, [""], ""),
    "urgent_pline": (0, [""], ""),
    "raw_printf": (0, [""], ""),
    "pline_dir": (1, [""], ""),
    "pline_xy": (2, [""], ""),
    "pline_mon": (1, [""], ""),
    "custompline": (1, [""], ""),
    "You": (0, ["You "], ""),
    "Your": (0, ["Your "], ""),
    "You_cant": (0, ["You can't "], ""),
    "pline_The": (0, ["The "], ""),
    "There": (0, ["There "], ""),
    "You_feel": (0, ["You feel ", "You dream that you feel "], ""),
    "You_hear": (0, ["You hear ", "You barely hear ", "You dream that you hear "], ""),
    "You_see": (0, ["You see ", "You dream that you see "], ""),
    "verbalize": (0, ['"'], '"'),
}
PROMPT_FUNCS: Dict[str, int] = {
    "yn_function": 0, "yn": 0, "ynq": 0, "ynaq": 0, "nyaq": 0, "nyNaq": 0,
    "ynNaq": 0, "y_n": 0, "paranoid_query": 1, "getlin": 0, "getobj": 0,
    "getpos": 2, "config_error_add": 0, "query_category": 0,
    "query_objlist": 0,
}
MENU_FUNCS: Dict[str, int] = {
    "add_menu": 7, "add_menu_str": 1, "add_menu_heading": 1, "end_menu": 1,
    "putstr": 2, "putmixed": 2, "add_menu_str_attr": 1,
}
FRAGMENT_FUNCS = {
    "Sprintf", "Snprintf", "sprintf", "snprintf", "Strcpy", "Strcat",
    "strcpy", "strcat", "strncpy", "Strncpy", "copynchars", "strkitten",
    "eos", "ConcatF2", "Concat", "an", "An", "the", "The", "just_an",
    "makeplural", "makesingular", "s_suffix", "upstart", "ing_suffix",
    "xname", "doname", "simpleonames", "vtense", "otense", "aobjnam",
    "Tobjnam", "yobjnam", "Yobjnam2", "Shk_Your", "set_msg_xy",
}
DEBUG_FUNCS = {
    "impossible", "panic", "debugpline0", "debugpline1", "debugpline2",
    "debugpline3", "debugpline4", "paniclog", "nhassert", "dumplogmsg",
    "livelog_printf", "gamelog_add", "Fprintf", "fprintf", "printf",
    "putchar", "puts", "fputs", "perror", "nhl_error", "luaL_error",
    "lua_pushstring", "lua_getfield", "lua_setfield", "lua_getglobal",
    "lua_setglobal", "get_table_str", "get_table_str_opt",
    "get_table_option", "get_table_int", "get_table_int_opt",
    "get_table_boolean_opt", "nhl_add_table_entry_str",
    "nhl_add_table_entry_int", "nhl_add_table_entry_bool",
    "nhl_add_table_entry_char", "nhl_add_table_entry_region",
    "luaL_checkoption", "strcmp", "strcmpi", "strncmpi", "strncmp",
    "str_start_is", "str_end_is", "fopen_datafile", "fopen", "dlb_fopen",
    "nh_getenv", "getenv", "match_optname", "fqname", "strstri",
    "sscanf", "index", "strchr", "strrchr", "strspn", "strcspn",
    "sys_early_init", "add_sound_mapping",
}

# NetHack-FA's own catalog calls: collected into grammar.pot instead
L10N_FUNCS = {"NHL_P", "NHL_", "NHL_N", "NHL_FMT", "nhl10n_pgettext",
              "nhl10n_pgettext_opt", "nhl10n_gettext"}
NHL_P_RE = re.compile(
    r'NHL_P\(\s*"((?:[^"\\]|\\.)*)"\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\)')

C_SOURCES = ["src/*.c"]
WIN_SOURCES = ["win/win32/*.c", "win/tty/*.c", "win/curses/*.c", "win/share/*.c"]


class Lit:
    __slots__ = ("file", "line", "text", "func", "argi", "cat", "directive")

    def __init__(self, file, line, text, func, argi, directive):
        self.file, self.line, self.text = file, line, text
        self.func, self.argi, self.directive = func, argi, directive
        self.cat = ""


C_ESC = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"', "'": "'",
         "a": "\a", "b": "\b", "f": "\f", "v": "\v", "?": "?", "e": "\x1b"}


def c_unescape(s: str) -> str:
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c != "\\":
            out.append(c)
            i += 1
            continue
        i += 1
        if i >= len(s):
            break
        c = s[i]
        if c in C_ESC:
            out.append(C_ESC[c])
            i += 1
        elif c in "01234567":
            j = i
            while j < len(s) and j < i + 3 and s[j] in "01234567":
                j += 1
            out.append(chr(int(s[i:j], 8)))
            i = j
        elif c == "x":
            j = i + 1
            while j < len(s) and s[j] in "0123456789abcdefABCDEF":
                j += 1
            out.append(chr(int(s[i + 1:j], 16)))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def scan_c(path: str, rel: str) -> List[Lit]:
    src = open(path, encoding="latin-1").read()
    lits: List[Lit] = []
    i, n, line = 0, len(src), 1
    stack: List[List] = []   # call frames: [funcname or None, argindex]
    braces: List[str] = []   # 'body' | 'init'
    last_ident: Optional[str] = None
    prev_tok = ";"           # previous significant token (for brace kinds)
    pending: Optional[Lit] = None  # for adjacent-literal concatenation
    at_line_start = True
    in_directive = False

    def flush():
        nonlocal pending
        if pending is not None:
            lits.append(pending)
            pending = None

    while i < n:
        c = src[i]
        if c == "\n":
            line += 1
            if in_directive and not (i > 0 and src[i - 1] == "\\"):
                in_directive = False
            at_line_start = True
            i += 1
            continue
        if c in " \t\r\f\v" or (c == "\\" and in_directive):
            i += 1
            continue
        if c == "/" and i + 1 < n and src[i + 1] == "*":
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            line += src.count("\n", i, j)
            i = j
            continue
        if c == "/" and i + 1 < n and src[i + 1] == "/":
            j = src.find("\n", i)
            i = n if j < 0 else j
            continue
        if c == "#" and at_line_start:
            in_directive = True
            flush()
            at_line_start = False
            i += 1
            continue
        at_line_start = False
        if c == '"':
            j = i + 1
            while j < n and src[j] != '"':
                if src[j] == "\\":
                    j += 1
                j += 1
            raw = src[i + 1:j]
            text = c_unescape(raw)
            if pending is not None:
                pending.text += text
            else:
                if in_directive:
                    pending = Lit(rel, line, text, None, 0, True)
                elif stack:
                    pending = Lit(rel, line, text, stack[-1][0], stack[-1][1], False)
                else:
                    kind = braces[-1] if braces else "init"
                    pending = Lit(rel, line, text, None if kind == "init" else "<expr>", 0, False)
            line += raw.count("\n")
            i = j + 1
            prev_tok = '"'
            continue
        if c == "'":
            j = i + 1
            while j < n and src[j] != "'":
                if src[j] == "\\":
                    j += 1
                j += 1
            i = j + 1
            flush()
            last_ident = None
            prev_tok = "'"
            continue
        if c.isalpha() or c == "_":
            j = i + 1
            while j < n and (src[j].isalnum() or src[j] == "_"):
                j += 1
            ident = src[i:j]
            # allow macros between adjacent literals, e.g. "foo" PRIxx "bar"
            if not (pending is not None and ident.isupper() and ident != "NULL"):
                flush()
            last_ident = ident
            if not in_directive:
                prev_tok = ident
            i = j
            continue
        flush()
        if in_directive:
            # directives do not affect call/brace structure
            if c == "(":
                pass
            last_ident = None
            i += 1
            continue
        if c == "(":
            stack.append([last_ident, 0])
        elif c == ")":
            if stack:
                stack.pop()
        elif c == ",":
            if stack:
                stack[-1][1] += 1
        elif c == "{":
            if prev_tok in ("=", ",", "{") and (not braces or braces[-1] == "init" or prev_tok == "="):
                braces.append("init")
            else:
                braces.append("body")
        elif c == "}":
            if braces:
                braces.pop()
        elif c == ";":
            if not any(fr[0] == "for" for fr in stack):
                stack = []
        last_ident = None
        prev_tok = c
        i += 1
    flush()
    return lits


def classify(l: Lit) -> str:
    if l.directive:
        if re.fullmatch(r"[\w./-]+\.h", l.text):
            return "include"
        return "macro"
    if not re.search(r"[A-Za-z]{2}", l.text):
        return "nonword"
    f = l.func
    if f is None:
        return "table"
    if f == "<expr>":
        return "expression"
    if f in MSG_FUNCS:
        return "message" if l.argi == MSG_FUNCS[f][0] else "fragment"
    if f in PROMPT_FUNCS:
        return "prompt" if l.argi == PROMPT_FUNCS[f] else "fragment"
    if f in MENU_FUNCS:
        return "menu" if l.argi == MENU_FUNCS[f] else "fragment"
    if f in DEBUG_FUNCS:
        return "debug"
    if f in L10N_FUNCS:
        return "l10n"
    if f in FRAGMENT_FUNCS:
        return "fragment"
    return "other-call"


def c_ref(l: Lit) -> str:
    return f"{l.file}:{l.line}"


# ------------------------------------------------------------- catalog build


class Catalog:
    def __init__(self, name: str):
        self.name = name
        self.entries: "OrderedDict[Tuple[Optional[str], str], Entry]" = OrderedDict()

    def add(self, msgid: str, ref: str, ctx: Optional[str] = None,
            comment: Optional[str] = None, cformat: bool = False):
        if not msgid.strip():
            return
        k = (ctx, msgid)
        e = self.entries.get(k)
        if e is None:
            e = Entry(msgid=msgid, msgctxt=ctx)
            self.entries[k] = e
        if ref and ref not in e.refs:
            e.refs.append(ref)
        if comment and comment not in e.comments:
            e.comments.append(comment)
        if cformat and "c-format" not in e.flags and c_format_specs(msgid):
            e.flags.append("c-format")

    def words(self) -> int:
        return sum(word_count(e.msgid) for e in self.entries.values())


POT_HEADER = """# NetHack-FA translation template: {name}
# Generated by tools/l10n/extract.py from NetHack 5.0.1 sources.
# This file is distributed under the same license as NetHack.
#
#, fuzzy
msgid ""
msgstr ""
"Project-Id-Version: NetHack-FA 5.0.1\\n"
"Report-Msgid-Bugs-To: https://github.com/Ahuracode/NetHack-FA/issues\\n"
"POT-Creation-Date: {date}\\n"
"PO-Revision-Date: YEAR-MO-DA HO:MI+ZONE\\n"
"Last-Translator: FULL NAME <EMAIL@ADDRESS>\\n"
"Language-Team: Persian\\n"
"Language: \\n"
"MIME-Version: 1.0\\n"
"Content-Type: text/plain; charset=UTF-8\\n"
"Content-Transfer-Encoding: 8bit\\n"
"X-NetHack-Component: {name}\\n"
"""


def rel(p: str) -> str:
    return os.path.relpath(p, REPO).replace(os.sep, "/")


def files(patterns: List[str]) -> List[str]:
    out: List[str] = []
    for p in patterns:
        out.extend(sorted(glob.glob(os.path.join(REPO, p))))
    return out


# ---------------------------------------------------------- macro-table side

def balanced_args(text: str, start: int) -> Tuple[List[str], int]:
    """text[start] == '(' ; return top-level comma separated args, end idx."""
    depth, i, cur, args = 0, start, [], []
    in_str = False
    while i < len(text):
        ch = text[i]
        if in_str:
            cur.append(ch)
            if ch == "\\":
                cur.append(text[i + 1])
                i += 2
                continue
            if ch == '"':
                in_str = False
            i += 1
            continue
        if ch == '"':
            in_str = True
            cur.append(ch)
        elif ch == "(":
            depth += 1
            if depth > 1:
                cur.append(ch)
        elif ch == ")":
            depth -= 1
            if depth == 0:
                args.append("".join(cur).strip())
                return args, i
            cur.append(ch)
        elif ch == "," and depth == 1:
            args.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
        i += 1
    return args, i


STR_RE = re.compile(r'"((?:[^"\\]|\\.)*)"')


def c_strings(arg: str) -> Optional[str]:
    parts = STR_RE.findall(arg)
    if not parts:
        return None
    return "".join(c_unescape(p) for p in parts)


def strip_c_comments(t: str) -> str:
    t = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


OBJ_MACROS = {  # macro -> (name arg index or None, desc arg index or None)
    "WEAPON": (0, 1), "PROJECTILE": (0, 1), "BOW": (0, 1), "ARMOR": (0, 1),
    "HELM": (0, 1), "CLOAK": (0, 1), "SHIELD": (0, 1), "GLOVES": (0, 1),
    "BOOTS": (0, 1), "AMULET": (0, 1), "TOOL": (0, 1), "CONTAINER": (0, 1),
    "EYEWEAR": (0, 1), "WEPTOOL": (0, 1), "GEM": (0, 1), "ROCK": (0, 1),
    "POTION": (0, 1), "RING": (0, 1), "SCROLL": (0, 1), "WAND": (0, 1),
    "XTRA_SCROLL_LABEL": (None, 0), "DRGN_ARMR": (0, None), "FOOD": (0, None),
    "COIN": (0, None), "SPELL": (0, 1),
}


def extract_objects(objects: Catalog, spells: Catalog, stats: dict):
    p = os.path.join(REPO, "include/objects.h")
    raw = open(p, encoding="latin-1").read()
    t = strip_c_comments(raw)
    # skip the #define section: only consider macro calls at line start
    # that are not part of a #define
    n_obj = n_spell = 0
    for m in re.finditer(r"(?m)^[ \t]*([A-Z_]+)\(", t):
        mac = m.group(1)
        line_start = t.rfind("\n", 0, m.start()) + 1
        if t[line_start:m.start()].strip().startswith("#"):
            continue
        lineno = t.count("\n", 0, m.start()) + 1
        ref = f"include/objects.h:{lineno}"
        if mac == "OBJECT":
            args, _ = balanced_args(t, m.end() - 1)
            om = re.match(r"OBJ\((.*)\)\s*$", args[0], re.S) if args else None
            if not om:
                continue
            oargs, _ = balanced_args("(" + om.group(1) + ")", 0)
            nm = c_strings(oargs[0]) if oargs else None
            ds = c_strings(oargs[1]) if len(oargs) > 1 else None
            if nm:
                objects.add(nm, ref, "object name"); n_obj += 1
            if ds:
                objects.add(ds, ref, "object appearance")
            continue
        if mac not in OBJ_MACROS:
            continue
        args, _ = balanced_args(t, m.end() - 1)
        ni, di = OBJ_MACROS[mac]
        target = spells if mac == "SPELL" else objects
        nm = c_strings(args[ni]) if ni is not None and ni < len(args) else None
        ds = c_strings(args[di]) if di is not None and di < len(args) else None
        if mac == "SPELL":
            if nm:
                spells.add(nm, ref, "spell name",
                           "also forms the spellbook name: \"spellbook of <name>\"")
                n_spell += 1
            if ds:
                spells.add(ds, ref, "spellbook appearance")
            continue
        if nm:
            target.add(nm, ref, "object name"); n_obj += 1
        if ds:
            ctx = "scroll label" if mac in ("SCROLL", "XTRA_SCROLL_LABEL") else "object appearance"
            target.add(ds, ref, ctx,
                       "scroll labels are nonsense words; transliterate, do not translate"
                       if ctx == "scroll label" else None)
    stats["objects.h"] = {"object_names": n_obj, "spell_names": n_spell}

    # artifacts
    p = os.path.join(REPO, "include/artilist.h")
    t = strip_c_comments(open(p, encoding="latin-1").read())
    n_art = 0
    for m in re.finditer(r"(?m)^[ \t]*A\(\s*\"((?:[^\"\\]|\\.)*)\"", t):
        if not m.group(1):
            continue
        lineno = t.count("\n", 0, m.start()) + 1
        objects.add(c_unescape(m.group(1)), f"include/artilist.h:{lineno}", "artifact name")
        n_art += 1
    stats["artilist.h"] = {"artifacts": n_art}


def extract_monsters(mons: Catalog, stats: dict):
    p = os.path.join(REPO, "include/monsters.h")
    t = strip_c_comments(open(p, encoding="latin-1").read())
    n = 0
    for m in re.finditer(r"\bMON\(\s*(NAMS?)\(", t):
        lineno = t.count("\n", 0, m.start()) + 1
        args, _ = balanced_args(t, m.end() - 1)
        ref = f"include/monsters.h:{lineno}"
        if m.group(1) == "NAM":
            s = c_strings(args[0])
            if s:
                mons.add(s, ref, "monster name"); n += 1
        else:
            for k, ctx in zip(args[:3], ("monster name (male)", "monster name (female)",
                                         "monster name (neuter)")):
                s = c_strings(k)
                if s:
                    mons.add(s, ref, ctx)
            n += 1
    stats["monsters.h"] = {"monster_entries": n}
    # hallucinatory monster names
    p = os.path.join(REPO, "dat/bogusmon.txt")
    k = 0
    for i, ln in enumerate(open(p, encoding="latin-1"), 1):
        ln = ln.rstrip("\n")
        if not ln.strip() or ln.startswith("#"):
            continue
        # optional leading class prefix characters used by bogusmon.txt
        mons.add(ln, f"dat/bogusmon.txt:{i}", "hallucinatory monster name"); k += 1
    stats["bogusmon.txt"] = {"lines": k}


# --------------------------------------------------------------- data files

def lines_file(cat: Catalog, relp: str, comment_prefix="#") -> int:
    p = os.path.join(REPO, relp)
    k = 0
    for i, ln in enumerate(open(p, encoding="latin-1"), 1):
        ln = ln.rstrip("\n")
        if not ln.strip() or (comment_prefix and ln.startswith(comment_prefix)):
            continue
        cat.add(ln, f"{relp}:{i}"); k += 1
    return k


def blocks_by_separator(cat: Catalog, relp: str, sep: str) -> int:
    p = os.path.join(REPO, relp)
    k, buf, start = 0, [], 0
    for i, ln in enumerate(open(p, encoding="latin-1"), 1):
        ln = ln.rstrip("\n")
        if ln.startswith("#"):
            continue
        if ln.strip() == sep:
            if buf:
                cat.add("\n".join(buf), f"{relp}:{start}"); k += 1
            buf, start = [], i + 1
            continue
        if not buf:
            start = i
        buf.append(ln)
    if buf and any(x.strip() for x in buf):
        cat.add("\n".join(buf), f"{relp}:{start}"); k += 1
    return k


def paragraphs(cat: Catalog, relp: str, skip_hash=False) -> int:
    p = os.path.join(REPO, relp)
    k, buf, start = 0, [], 0
    for i, ln in enumerate(open(p, encoding="latin-1"), 1):
        ln = ln.rstrip("\n")
        if skip_hash and ln.startswith("#"):
            continue
        if not ln.strip():
            if buf:
                cat.add("\n".join(buf), f"{relp}:{start}"); k += 1
                buf = []
            continue
        if not buf:
            start = i
        buf.append(ln)
    if buf:
        cat.add("\n".join(buf), f"{relp}:{start}"); k += 1
    return k


def tribute(cat: Catalog) -> int:
    relp = "dat/tribute"
    p = os.path.join(REPO, relp)
    k, buf, start, title = 0, [], 0, None
    inside = False
    for i, ln in enumerate(open(p, encoding="latin-1"), 1):
        ln = ln.rstrip("\n")
        if ln.startswith("#"):
            continue
        if ln.startswith("%title"):
            title = ln[len("%title"):].strip()
            title = re.sub(r"\s*\(\d+\)\s*$", "", title)
            cat.add(title, f"{relp}:{i}", "tribute book title"); k += 1
            continue
        if ln.startswith("%passage"):
            inside, buf, start = True, [], i + 1
            continue
        if ln.startswith("%e passage"):
            if buf:
                cat.add("\n".join(buf).strip("\n"), f"{relp}:{start}", "tribute passage"); k += 1
            inside, buf = False, []
            continue
        if ln.startswith("%"):
            continue
        if inside:
            buf.append(ln)
    return k


def database(cat: Catalog) -> Tuple[int, int]:
    relp = "dat/data.base"
    p = os.path.join(REPO, relp)
    keys: List[str] = []
    body: List[str] = []
    start = 0
    n_entries = n_keys = 0

    def emit():
        nonlocal n_entries
        if body:
            cat.add("\n".join(body), f"{relp}:{start}", "encyclopedia entry",
                    "keys: " + ", ".join(keys))
            n_entries += 1

    for i, ln in enumerate(open(p, encoding="latin-1"), 1):
        ln = ln.rstrip("\n")
        if ln.startswith("#"):
            continue
        if ln and not ln[0].isspace():
            if body:
                emit()
                keys, body = [], []
            keys.append(ln)
            n_keys += 1
            continue
        if not body:
            start = i
        body.append(ln[1:] if ln.startswith("\t") else ln)
    emit()
    return n_entries, n_keys


# ------------------------------------------------------------------- Lua side

def lua_string_at(t: str, i: int) -> Tuple[Optional[str], int]:
    """Parse a Lua string literal starting at t[i]; return (value, end)."""
    if t[i] in "\"'":
        q, j, out = t[i], i + 1, []
        while j < len(t) and t[j] != q:
            if t[j] == "\\":
                nx = t[j + 1]
                out.append(C_ESC.get(nx, nx))
                j += 2
                continue
            out.append(t[j])
            j += 1
        return "".join(out), j + 1
    m = re.match(r"\[(=*)\[", t[i:])
    if m:
        close = "]" + m.group(1) + "]"
        s = i + m.end()
        e = t.find(close, s)
        val = t[s:e]
        if val.startswith("\n"):
            val = val[1:]
        return val, e + len(close)
    return None, i


def strip_lua_comments(t: str) -> str:
    out = []
    i, n = 0, len(t)
    while i < n:
        c = t[i]
        if c in "\"'":
            j = i + 1
            while j < n and t[j] != c and t[j] != "\n":
                j += 2 if t[j] == "\\" else 1
            out.append(t[i:j + 1])
            i = j + 1
            continue
        m = re.match(r"\[(=*)\[", t[i:i + 64]) if c == "[" else None
        if m:
            close = "]" + m.group(1) + "]"
            e = t.find(close, i + len(m.group(0)))
            e = n if e < 0 else e + len(close)
            out.append(t[i:e])
            i = e
            continue
        if t.startswith("--", i):
            m = re.match(r"--\[(=*)\[", t[i:i + 64])
            if m:
                close = "]" + m.group(1) + "]"
                e = t.find(close, i + len(m.group(0)))
                e = n if e < 0 else e + len(close)
            else:
                e = t.find("\n", i)
                e = n if e < 0 else e
            out.append("\n" * t.count("\n", i, e))
            i = e
            continue
        out.append(c)
        i += 1
    return "".join(out)


LUA_CALLS = re.compile(r"\b(des\.message|nh\.pline|nh\.verbalize|nh\.text|"
                       r"nh\.getlin|nh\.yn_function|pline)\s*\(\s*")
LUA_FIELDS = re.compile(r"\b(text|synopsis|msg)\s*=\s*")


def scan_lua(cat: Catalog, relp: str) -> int:
    t = open(os.path.join(REPO, relp), encoding="latin-1").read()
    # blank out comments (keep line numbers); "--" inside a string
    # (e.g. "Remember -- there are ...") is text, not a comment
    t2 = strip_lua_comments(t)
    k = 0
    for rx in (LUA_CALLS, LUA_FIELDS):
        for m in rx.finditer(t2):
            j = m.end()
            if j >= len(t2):
                continue
            val, _ = lua_string_at(t2, j)
            if val and re.search(r"[A-Za-z]{2}", val):
                lineno = t2.count("\n", 0, j) + 1
                # Lua text is never a printf format (quest text uses its own
                # %p/%d/... substitutions, see questpgr.c)
                cat.add(val, f"{relp}:{lineno}", None, None, cformat=False)
                k += 1
    return k


# ------------------------------------------------------------------ options

def optlist(cat: Catalog) -> int:
    relp = "include/optlist.h"
    t = strip_c_comments(open(os.path.join(REPO, relp), encoding="latin-1").read())
    k = 0
    for m in re.finditer(r"\bNHOPT([BCOPI])\(", t):
        line_start = t.rfind("\n", 0, m.start()) + 1
        if t[line_start:m.start()].strip().startswith("#"):
            continue
        args, _ = balanced_args(t, m.end() - 1)
        if not args:
            continue
        desc = c_strings(args[-1])
        if desc and re.search(r"[A-Za-z]{2}", desc):
            lineno = t.count("\n", 0, m.start()) + 1
            cat.add(desc, f"{relp}:{lineno}", "option description"); k += 1
    return k


def rc_file(cat: Catalog, relp: str) -> int:
    k = 0
    for i, ln in enumerate(open(os.path.join(REPO, relp), encoding="latin-1"), 1):
        m = re.match(r'\s*(CAPTION|MENUITEM|POPUP|LTEXT|RTEXT|CTEXT|PUSHBUTTON|'
                     r'DEFPUSHBUTTON|GROUPBOX|CONTROL|AUTOCHECKBOX|CHECKBOX)\s+"((?:[^"]|"")*)"', ln)
        if m and re.search(r"[A-Za-z]{2}", m.group(2)):
            cat.add(m.group(2).replace('""', '"'), f"{relp}:{i}", "Windows resource"); k += 1
    return k


# --------------------------------------------------------------------- main

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=os.path.join(REPO, "localization", "pot"))
    ap.add_argument("--stats", default=None, help="write JSON statistics here")
    ap.add_argument("--csv", default=None, help="write per-file C literal counts here")
    ap.add_argument("--date", default=None, help="POT-Creation-Date to stamp")
    a = ap.parse_args(argv)

    cats = {name: Catalog(name) for name in (
        "interface", "messages", "messages-dat", "monsters", "objects", "spells",
        "quests", "help", "guidebook", "grammar", "fragments")}
    stats: dict = {"c": {}, "dat": {}, "lua": {}, "headers": {}}

    # ---- C sources
    per_file: Dict[str, Counter] = {}
    totals = Counter()
    interface_tables = {"src/role.c", "src/botl.c", "src/cmd.c"}
    for p in files(C_SOURCES) + files(WIN_SOURCES):
        r = rel(p)
        if r in ("src/nhl10n.c", "src/nhl10n_fa.c", "win/win32/mhselftest.c"):   # NetHack-FA's own code
            continue
        lits = scan_c(p, r)
        cnt = Counter()
        for l in lits:
            l.cat = classify(l)
            cnt[l.cat] += 1
            totals[l.cat] += 1
            is_win = r.startswith("win/")
            if l.cat == "message":
                prefixes = MSG_FUNCS[l.func][1]
                suffix = MSG_FUNCS[l.func][2]
                tgt = cats["spells"] if r == "src/spell.c" else cats["messages"]
                if is_win:
                    tgt = cats["interface"]
                for pf in prefixes:
                    tgt.add(pf + l.text + suffix, c_ref(l), None,
                            f"{l.func}()" if l.func not in ("pline",) else None,
                            cformat=True)
            elif l.cat in ("prompt", "menu"):
                tgt = cats["spells"] if r == "src/spell.c" else cats["interface"]
                tgt.add(l.text, c_ref(l), None, f"{l.func}() {l.cat}", cformat=True)
            elif l.cat == "table" and r in interface_tables:
                if len(l.text) > 3:
                    cats["interface"].add(l.text, c_ref(l), None, "table", cformat=True)
            elif l.cat in ("fragment", "table", "other-call", "expression") and not is_win:
                if re.search(r"[A-Za-z]{3}", l.text):
                    cats["fragments"].add(l.text, c_ref(l), None,
                                          f"{l.cat}: {l.func or 'initializer'}()",
                                          cformat=True)
        per_file[r] = cnt
    stats["c"]["totals"] = dict(totals)
    stats["c"]["files"] = len(per_file)

    # ---- NetHack-FA noun-phrase grammar: NHL_P("ctx", "msgid") literals
    #      plus words the engine passes in at run time (grammar_terms.py)
    for p in files(C_SOURCES):
        r = rel(p)
        t = strip_c_comments(open(p, encoding="latin-1").read())
        for m in NHL_P_RE.finditer(t):
            ctx = c_unescape(m.group(1))
            mid = "".join(c_unescape(x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2)))
            line = t.count("\n", 0, m.start()) + 1
            cats["grammar"].add(mid, f"{r}:{line}", ctx, None, cformat=True)
    from grammar_terms import TERMS
    for ctx, mid, note in TERMS:
        cats["grammar"].add(mid, "tools/l10n/grammar_terms.py", ctx, note, cformat=True)

    # ---- headers
    extract_objects(cats["objects"], cats["spells"], stats["headers"])
    extract_monsters(cats["monsters"], stats["headers"])
    stats["headers"]["optlist.h"] = {"option_descriptions": optlist(cats["interface"])}
    stats["headers"]["NetHackW.rc"] = {"resource_strings":
                                       rc_file(cats["interface"], "win/win32/NetHackW.rc")}

    # ---- dat files
    md = cats["messages-dat"]
    stats["dat"]["rumors.tru"] = lines_file(md, "dat/rumors.tru")
    stats["dat"]["rumors.fal"] = lines_file(md, "dat/rumors.fal")
    stats["dat"]["engrave.txt"] = lines_file(md, "dat/engrave.txt")
    stats["dat"]["epitaph.txt"] = lines_file(md, "dat/epitaph.txt")
    stats["dat"]["oracles.txt"] = blocks_by_separator(md, "dat/oracles.txt", "-----")
    stats["dat"]["tribute"] = tribute(md)
    hp = cats["help"]
    # dat/license is legal text and stays English (not extracted).
    stats["dat"]["cmdhelp"] = lines_file(hp, "dat/cmdhelp")
    for f in ("help", "hh", "keyhelp", "opthelp", "optmenu", "usagehlp",
              "wizhelp", "history"):
        if os.path.exists(os.path.join(REPO, "dat", f)):
            stats["dat"][f] = paragraphs(hp, f"dat/{f}")
    ne, nk = database(hp)
    stats["dat"]["data.base"] = {"entries": ne, "keys": nk}
    stats["dat"]["Guidebook.txt"] = paragraphs(cats["guidebook"], "doc/Guidebook.txt")

    # ---- Lua
    for p in files(["dat/*.lua"]):
        r = rel(p)
        b = os.path.basename(r)
        if b == "quest.lua" or re.match(r"[A-Z][a-z][a-z]-(strt|loca|goal|fila|filb)\.lua$", b):
            tgt = cats["quests"]
        elif b.startswith("tut-"):
            tgt = cats["help"]
        else:
            tgt = cats["messages-dat"]
        k = scan_lua(tgt, r)
        if k:
            stats["lua"][r] = k

    # ---- write .pot
    date = a.date or "2026-12-15 00:00+0000"
    summary = OrderedDict()
    for name, cat in cats.items():
        entries = list(cat.entries.values())
        write_po(os.path.join(a.out, f"{name}.pot"), entries,
                 POT_HEADER.format(name=name, date=date))
        summary[name] = {"entries": len(entries), "words": cat.words(),
                         "c_format": sum(1 for e in entries if "c-format" in e.flags)}
    stats["pot"] = summary
    stats["c"]["per_file"] = {k: dict(v) for k, v in sorted(per_file.items())}

    if a.stats:
        os.makedirs(os.path.dirname(os.path.abspath(a.stats)), exist_ok=True)
        with open(a.stats, "w", encoding="utf-8") as f:
            json.dump(stats, f, indent=1, sort_keys=False)
    if a.csv:
        cols = ["message", "prompt", "menu", "fragment", "table", "expression", "other-call",
                "debug", "macro", "include", "nonword"]
        with open(a.csv, "w", newline="", encoding="utf-8") as f:
            w = csv.writer(f, lineterminator="\n")
            w.writerow(["file"] + cols + ["total"])
            for k, v in sorted(per_file.items()):
                w.writerow([k] + [v.get(c, 0) for c in cols] + [sum(v.values())])
    for name, s in summary.items():
        print(f"{name:14s} {s['entries']:6d} entries {s['words']:8d} words  "
              f"({s['c_format']} c-format)")
    print("C literal totals:", dict(totals))
    return 0


if __name__ == "__main__":
    sys.exit(main())
