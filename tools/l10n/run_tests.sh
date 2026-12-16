#!/bin/sh
# Unit tests for the NetHack-FA catalog layer (src/nhl10n.c) and tools.
set -e
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
tmp=${TMPDIR:-/tmp}/nhl10n-test.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-cc}
unset NETHACK_LANG NETHACK_L10N_CATALOG

HERE="$here" python3 - "$tmp/test.mo" <<'PY'
import os, sys
sys.path.insert(0, os.environ["HERE"])
from compile import build_mo
pairs = {
    b"": b"Content-Type: text/plain; charset=UTF-8\n",
    b"Hello": "سلام".encode(),
    b"monster name\x04newt": "سمندر آبی".encode(),
    b"You see %s.": "%s را می‌بینی.".encode(),
    b"You have %d gold.": "%s طلا داری.".encode(),   # wrong type on purpose
    b"Bad utf8": b"\xc0\xaf",                       # invalid on purpose
    b"Your strength is %d/%d.": "قدرت تو %d/%d است.".encode(),
    b"You have %d experience points, %d needed to attain level %d.":
        "%1$d امتیاز تجربه داری؛ برای سطح %3$d به %2$d نیاز است.".encode(),
    b"Bad %d count": "%d %d بد".encode(),           # extra %d on purpose
}
open(sys.argv[1], "wb").write(build_mo(pairs.items()))
PY

$CC -Wall -Wextra -I"$top/include" -DNHL10N_STANDALONE \
    -o "$tmp/test_nhl10n" "$here/test_nhl10n.c" "$top/src/nhl10n.c"
echo "== catalog written by tools/l10n/compile.py"
"$tmp/test_nhl10n" "$tmp/test.mo"

if command -v msgfmt >/dev/null 2>&1; then
    # same catalog through GNU msgfmt (has a hash table, different layout)
    cat > "$tmp/t.po" <<'PO'
msgid ""
msgstr "Content-Type: text/plain; charset=UTF-8\n"

msgid "Hello"
msgstr "سلام"

msgctxt "monster name"
msgid "newt"
msgstr "سمندر آبی"

#, c-format
msgid "You see %s."
msgstr "%s را می‌بینی."

msgid "You have %d gold."
msgstr "%s طلا داری."

msgid "Your strength is %d/%d."
msgstr "قدرت تو %d/%d است."

msgid "You have %d experience points, %d needed to attain level %d."
msgstr "%1$d امتیاز تجربه داری؛ برای سطح %3$d به %2$d نیاز است."

msgid "Bad %d count"
msgstr "%d %d بد"
PO
    msgfmt -o "$tmp/gnu.mo" "$tmp/t.po"
    echo "== catalog written by GNU msgfmt (invalid-UTF-8 case not representable; 2 checks expected to differ)"
    ("$tmp/test_nhl10n" "$tmp/gnu.mo" || true) | grep -E '^(ok|FAIL):' | grep -v -E 'invalid UTF-8|rejection counters' | grep '^FAIL:' && exit 1
    echo "GNU msgfmt catalog: PASSED"
fi
