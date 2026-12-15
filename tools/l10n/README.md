# NetHack-FA localization tools

Pure Python 3 (standard library only) plus one C unit test.

| Command | What it does |
|---|---|
| `python3 tools/l10n/extract.py --stats documentation/audit/extract-stats.json --csv documentation/audit/c-literals-by-file.csv` | regenerate `localization/pot/*.pot` from the sources |
| `python3 tools/l10n/merge.py --glossary-prefill` | create/update `localization/fa/*.po` from the templates (keeps translations; glossary matches without msgctxt become fuzzy suggestions) |
| `python3 tools/l10n/validate.py` | format-specifier parity, quest placeholders, UTF-8, malformed PO, duplicates, missing entries, glossary |
| `python3 tools/l10n/coverage.py` | write `documentation/COVERAGE.md` (`--check FILE` for CI) |
| `python3 tools/l10n/compile.py -o nhl10n-fa.mo localization/fa/*.po` | build the runtime catalog (no gettext needed) |
| `python3 tools/l10n/make_glossary.py` | regenerate `localization/fa/glossary.json` |
| `sh tools/l10n/run_tests.sh` | unit tests of `src/nhl10n.c` (own `.mo` and GNU msgfmt `.mo`) |
| `python3 tools/l10n/smoke_tty.py --game PATH --catalog X.mo --expect TEXT` | run the real tty game in a pty and check the screen |

Runtime: build with `make NH_L10N=1` (Unix) or `nmake NH_L10N=1` (Windows),
put `nhl10n-fa.mo` in the game's data directory and run with
`NETHACK_LANG=fa` (or point `NETHACK_L10N_CATALOG` at the file).
