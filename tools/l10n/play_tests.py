#!/usr/bin/env python3
"""Scripted play tests for the localized tty game.

    python3 tools/l10n/play_tests.py --game PATH/nethack [--lang fa]
        [--only NAME] [--keep DIR] [scenario.json ...]

Each scenario (tools/l10n/testdata/play/*.json by default) starts a new
wizard-mode game in a pseudo-terminal, sends its keys one step at a time,
renders the screen after every step with pyte, and checks:

  expect       every string appears on some screen
  expect_not   no string appears on any screen
  no_miss      no line of the game's missing-translation log
               (NETHACK_L10N_MISSLOG) contains the string

Scenario file:
  {"name": "...", "role": "valkyrie", "keys": ["\\u0018", " ", ...],
   "expect": [...], "expect_not": [...], "no_miss": [...]}

Wizard mode needs the user in sysconf WIZARDS; the game directory's sysconf
is set to "WIZARDS=*" for the run (restored afterwards).  Needs the pyte
package (pip install pyte).  POSIX only.
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import re
import select
import signal
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
# bidi controls: pyte would drop the text after them
CF = re.compile(rb"\xe2\x80[\x8b-\x8f\xaa-\xae]|\xe2\x81[\xa6-\xa9]")
USER = "l10ntest"


def play(game: str, lang: str, sc: dict, miss: str, cols=100, rows=30):
    import pty
    import fcntl
    import struct
    import termios
    import pyte

    gdir = os.path.dirname(game)
    # in wizard mode the game runs as "wizard" whatever -u says
    for f in [f for n in (USER, "wizard") for f in
              glob.glob(os.path.join(gdir, f"*{n}*"))
              + glob.glob(os.path.join(gdir, "save", f"*{n}*"))]:
        os.remove(f)
    opts = ("!legacy,!tutorial,!autopickup,!splash_screen,!news,"
            "windowtype:tty,symset:plain,!timed_delay,role:"
            + sc.get("role", "valkyrie"))
    if sc.get("role", "valkyrie") == "valkyrie":
        opts += ",race:human,gender:female,align:lawful"
    opts += "".join("," + o for o in sc.get("options", []))
    env = dict(os.environ, TERM="xterm", LANG="C.UTF-8", LC_ALL="C.UTF-8",
               LINES=str(rows), COLUMNS=str(cols), NETHACKOPTIONS=opts,
               NETHACK_L10N_MISSLOG=miss)
    env.pop("NETHACK_LANG", None)
    env.pop("NETHACK_L10N_CATALOG", None)
    env["NETHACK_LANG"] = lang
    if os.path.exists(miss):
        os.remove(miss)
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(game, [game, "-u", USER, "-D"], env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
    scr = pyte.Screen(cols, rows)
    st = pyte.ByteStream(scr)

    def pump(t):
        end = time.time() + t
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.05)
            if r:
                try:
                    d = os.read(fd, 65536)
                except OSError:
                    return False
                if not d:
                    return False
                st.feed(CF.sub(b"", d))
                end = max(end, time.time() + 0.2)
        return True

    shots = []
    pump(3.0)
    shots.append("\n".join(l.rstrip() for l in scr.display))
    wait = float(os.environ.get("PLAY_WAIT", "0.7"))
    for k in sc["keys"]:
        try:
            os.write(fd, k.encode())
        except OSError:
            break
        if not pump(wait):
            break
        shots.append("\n".join(l.rstrip() for l in scr.display))
    try:
        os.kill(pid, signal.SIGKILL)
        os.waitpid(pid, 0)
    except OSError:
        pass
    return shots


def norm(s: str) -> str:
    # pyte puts each wide/combining char in a cell; ZWNJ is stripped
    return s.replace("\u200c", "")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True)
    ap.add_argument("--lang", default="fa")
    ap.add_argument("--only")
    ap.add_argument("--keep", help="write each scenario's screens here")
    ap.add_argument("scenarios", nargs="*")
    a = ap.parse_args(argv)
    files = a.scenarios or sorted(glob.glob(os.path.join(HERE, "testdata",
                                                         "play", "*.json")))
    syscf = os.path.join(os.path.dirname(a.game), "sysconf")
    orig = open(syscf).read() if os.path.exists(syscf) else None
    if orig is not None:
        open(syscf, "w").write(re.sub(r"(?m)^WIZARDS=.*$", "WIZARDS=*", orig))
    failed = 0
    try:
        for fn in files:
            sc = json.load(open(fn))
            if a.only and sc["name"] != a.only:
                continue
            miss = f"/tmp/play-{os.getpid()}.miss"
            shots = play(a.game, a.lang, sc, miss)
            text = norm("\n".join(shots))
            misses = open(miss).read().split("\n") if os.path.exists(miss) else []
            errs = []
            for e in sc.get("expect", []):
                if norm(e) not in text:
                    errs.append(f"missing on screen: {e!r}")
            for e in sc.get("expect_not", []):
                if norm(e) in text:
                    errs.append(f"should not be on screen: {e!r}")
            for e in sc.get("no_miss", []):
                hit = [m for m in misses if e in m]
                if hit:
                    errs.append(f"untranslated (miss log): {hit[0][:120]!r}")
            if a.keep:
                os.makedirs(a.keep, exist_ok=True)
                with open(os.path.join(a.keep, sc["name"] + ".txt"), "w") as f:
                    for i, s in enumerate(shots):
                        f.write(f"===== step {i}\n{s}\n")
            print(("FAIL " if errs else "ok   ") + sc["name"])
            for e in errs:
                print("     " + e)
            if errs:
                failed += 1
                print("     last screens:")
                for s in shots[-3:]:
                    print("     | " + "\n     | ".join(x for x in s.split("\n") if x.strip()))
    finally:
        if orig is not None:
            open(syscf, "w").write(orig)
    print(f"{'FAILED' if failed else 'PASSED'} ({failed} failing scenario"
          f"{'' if failed == 1 else 's'})")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
