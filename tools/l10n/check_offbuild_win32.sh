#!/bin/sh
# Check that the Windows GUI sources without NH_L10N preprocess to the same
# tokens as upstream (only __LINE__ values may differ).  Needs a MinGW-w64
# cross compiler and a configured tree for nhlua.h / Lua headers.
#   tools/l10n/check_offbuild_win32.sh <upstream-tag> <lua-src-dir> <dir-with-nhlua.h>
set -e
UP=${1:-upstream-5.0.0}
LUA=${2:-lib/lua-5.4.8/src}
NHLUA=${3:-include}
CC=${CC:-x86_64-w64-mingw32-gcc}
top=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'git -C "$top" worktree remove --force "$tmp/up" >/dev/null 2>&1; rm -rf "$tmp"' EXIT
git -C "$top" worktree add -q "$tmp/up" "$UP"
FLAGS="-E -P -DWIN32 -D_WIN32 -DWIN64 -D_WIN64 -DTILES -DMSWIN_GRAPHICS -DNOTTYGRAPHICS -D_MBCS -DDLB"
rc=0
for c in "$top"/win/win32/*.c; do
    f=$(basename "$c" .c)
    [ -f "$tmp/up/win/win32/$f.c" ] || continue   # new NH_L10N-only files
    for d in "$tmp/up" "$top"; do
        (cd "$d" && $CC $FLAGS -I include -I "$NHLUA" -I sys/windows -I win/win32 \
            -I "$LUA" -I win/share "win/win32/$f.c") > "$tmp/$f.$(basename "$d").i"
    done
    if python3 - "$tmp/$f.up.i" "$tmp/$f.$(basename "$top").i" <<'PY'
import re, sys
def norm(p):
    t = open(p, encoding="latin-1").read()
    t = re.sub(r'"win/win32/\w+\.c", ?\d+', '"F",L', t)
    t = re.sub(r'(_assert\("[^"]*","win/win32/\w+\.c",)\d+', r'\1L', t)
    t = re.sub(r'(__func__, ?)\d+', r'\1L', t)
    return re.sub(r'\s+', '', t)
sys.exit(0 if norm(sys.argv[1]) == norm(sys.argv[2]) else 1)
PY
    then echo "$f: token-identical to upstream (modulo __LINE__)"
    else echo "$f: DIFFERS"; rc=1; fi
done
exit $rc
