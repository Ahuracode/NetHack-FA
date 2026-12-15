#!/usr/bin/env python3
"""Smoke test: start the tty game in a pseudo-terminal, read the welcome
message, quit without saving, and check what was displayed.

    python3 tools/l10n/smoke_tty.py --game PATH/nethack \
        [--catalog file.mo] --expect TEXT [--expect-not TEXT]

With --catalog the game runs with NETHACK_LANG=fa and that catalog; without
it NETHACK_LANG is removed from the environment.  POSIX only (uses pty).
"""
from __future__ import annotations

import argparse
import os
import re
import select
import signal
import sys
import time


def run(game: str, catalog: str | None) -> str:
    import pty

    env = dict(os.environ)
    env.update({
        "TERM": "xterm", "LANG": "C.UTF-8",
        "NETHACKOPTIONS": "!legacy,!tutorial,!autopickup,!splash_screen,"
                          "!news,role:valkyrie,race:human,gender:female,"
                          "align:lawful",
    })
    env.pop("NETHACK_LANG", None)
    env.pop("NETHACK_L10N_CATALOG", None)
    if catalog:
        env["NETHACK_LANG"] = "fa"
        env["NETHACK_L10N_CATALOG"] = os.path.abspath(catalog)
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(game, [game, "-u", "smoketest"], env)
    out = bytearray()

    def pump(t: float) -> None:
        end = time.time() + t
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.2)
            if r:
                try:
                    d = os.read(fd, 65536)
                except OSError:
                    return
                if not d:
                    return
                out.extend(d)

    pump(5)
    for keys, t in ((b"\x1b", 1), (b"#quit\r", 2), (b"y", 2), (b"q", 1),
                    (b"\r", 1), (b"q", 1)):
        try:
            os.write(fd, keys)
        except OSError:
            break
        pump(t)
    try:
        os.kill(pid, signal.SIGKILL)
    except OSError:
        pass
    txt = out.decode("utf-8", "replace")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b[()][0-9A-Za-z]|\x1b[=>]", "", txt)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True)
    ap.add_argument("--catalog")
    ap.add_argument("--expect", action="append", default=[])
    ap.add_argument("--expect-not", action="append", default=[])
    a = ap.parse_args()
    screen = run(a.game, a.catalog)
    ok = True
    for s in a.expect:
        found = s in screen
        print(("ok:   " if found else "FAIL: ") + f"expected {s!r}")
        ok &= found
    for s in a.expect_not:
        found = s in screen
        print(("FAIL: " if found else "ok:   ") + f"not expected {s!r}")
        ok &= not found
    if not ok:
        print("---- screen dump ----")
        print(screen[:4000])
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
