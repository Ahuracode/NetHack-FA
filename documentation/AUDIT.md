# NetHack-FA — Phase 1 audit of NetHack 5.0.0 (text, encoding, Windows GUI)

Baseline: upstream tag `NetHack-5.0.0_Released` (commit tagged `upstream-5.0.0`
in this repository). Every number below was produced by running
`tools/l10n/extract.py` on this tree (raw output:
[`audit/extract-stats.json`](audit/extract-stats.json), per-file C counts:
[`audit/c-literals-by-file.csv`](audit/c-literals-by-file.csv)). Counts of
call sites were made with `grep` on `src/*.c`. Nothing here is estimated
unless it says so.

## 1. Where player-facing text lives

### 1.1 C string literals (src/*.c, 130 files; win/{win32,tty,curses,share}, 36 files)

`extract.py` lexes each C file (comments, char literals, adjacent-literal
concatenation, preprocessor lines) and classifies every string literal by the
innermost function call that receives it and the argument position:

| Class | src/*.c | win/* | Meaning |
|---|---:|---:|---|
| message | 4,520 | 9 | format argument of `pline`, `You`, `Your`, `You_feel`, `You_cant`, `You_hear`, `You_see`, `pline_The`, `There`, `verbalize`, `Norep`, `urgent_pline`, `custompline`, `pline_mon/dir/xy`, `raw_printf` |
| prompt | 281 | 0 | query of `yn_function`, `yn`, `ynq`, `ynaq`, `nyaq`, `paranoid_query`, `getlin`, `getobj`, `getpos`, `config_error_add` |
| menu | 221 | 11 | text of `add_menu`, `add_menu_str`, `add_menu_heading`, `end_menu`, `putstr`, `putmixed` |
| fragment | 4,416 | 98 | pieces fed to `Sprintf`/`Strcpy`/`Strcat`, `an()`, `the()`, `makeplural()`, non-format args of message functions, … |
| table | 5,207 | 256 | static initializers (role/rank/god names, command table, hallucination lists, option names, …) |
| expression | 1,462 | 23 | literals in ordinary expressions (`x ? "a" : "b"` assigned to a variable, returned, …) |
| other-call | 1,977 | 214 | arguments of any other function (mixed: some visible, most internal) |
| debug | 2,471 | 278 | `impossible`, `panic`, `debugpline*`, `paniclog`, `livelog_printf`, Lua API keys, `fopen`, `strcmp`, … |
| macro | 60 | 69 | text inside `#define` and other directives |
| include | 252 | 179 | `#include` file names (src count includes the 3 includes NetHack-FA added) |
| no letters | 3,040 | 375 | strings without two consecutive letters (`"%s"`, `", "`) |
| **all literals** | **23,907** | **1,512** | |

Cross-check: `grep -o` finds 4,425 direct `pline-family("` call sites in
`src/*.c`; the lexer's 4,520 "message" literals additionally include
formats split across lines and both branches of `cond ? "a" : "b"`.

Files with the most player-facing C text (message + prompt + menu):

| File | message | prompt | menu | fragment | table | debug | all literals |
|---|---:|---:|---:|---:|---:|---:|---:|
| `src/trap.c` | 306 | 3 | 0 | 184 | 110 | 37 | 814 |
| `src/apply.c` | 266 | 7 | 2 | 157 | 42 | 9 | 622 |
| `src/uhitm.c` | 251 | 0 | 0 | 137 | 1 | 9 | 502 |
| `src/shk.c` | 178 | 2 | 3 | 158 | 29 | 46 | 553 |
| `src/options.c` | 16 | 103 | 54 | 164 | 291 | 111 | 1048 |
| `src/hack.c` | 160 | 0 | 0 | 86 | 7 | 17 | 347 |
| `src/zap.c` | 150 | 1 | 1 | 57 | 68 | 20 | 420 |
| `src/eat.c` | 140 | 6 | 0 | 115 | 58 | 53 | 450 |
| `src/read.c` | 138 | 6 | 0 | 107 | 138 | 39 | 506 |
| `src/potion.c` | 137 | 6 | 0 | 92 | 35 | 4 | 335 |
| `src/mhitu.c` | 130 | 0 | 0 | 79 | 15 | 8 | 305 |
| `src/pray.c` | 128 | 2 | 0 | 84 | 26 | 18 | 309 |
| `src/do.c` | 120 | 5 | 0 | 77 | 6 | 15 | 283 |
| `src/do_wear.c` | 104 | 6 | 0 | 73 | 16 | 14 | 258 |
| `src/pickup.c` | 80 | 4 | 17 | 81 | 14 | 17 | 310 |
| `src/dig.c` | 98 | 0 | 0 | 42 | 22 | 14 | 239 |
| `src/muse.c` | 96 | 0 | 0 | 41 | 3 | 27 | 204 |
| `src/polyself.c` | 94 | 1 | 0 | 57 | 233 | 17 | 451 |
| `src/dokick.c` | 93 | 1 | 0 | 43 | 9 | 0 | 212 |
| `src/mon.c` | 89 | 0 | 0 | 59 | 6 | 68 | 300 |

Full table for all 166 files: `audit/c-literals-by-file.csv`.

### 1.2 Header tables

| Source | What | Count |
|---|---|---:|
| `include/monsters.h` | `MON(NAM(..))` / `MON(NAMS(male, female, neuter))` entries | 394 (15 use `NAMS`) |
| `include/objects.h` | object names via `WEAPON/ARMOR/RING/…/OBJECT(OBJ(..))` | 402 names (+ appearances / scroll labels) |
| `include/objects.h` | `SPELL(name, desc, …)` | 44 spells |
| `include/artilist.h` | `A("name", …)` | 34 artifacts |
| `include/optlist.h` | option descriptions (`NHOPTB/C/O/P/I`, last argument) | 221 |
| `src/role.c` | role/race/gender/alignment names, rank titles, gods, quest leaders (tables) | in `interface.pot` |
| `win/win32/NetHackW.rc` | dialog / menu resource strings | 65 |

### 1.3 Data files (dat/, doc/)

| File | Unit | Units | Notes |
|---|---|---:|---|
| `dat/rumors.tru` / `rumors.fal` | line | 390 / 397 | compiled by makedefs into `rumors` (offset index) |
| `dat/oracles.txt` | `-----` block | 20 | compiled into `oracles` |
| `dat/epitaph.txt` | line | 394 | |
| `dat/engrave.txt` | line | 48 | random engravings |
| `dat/bogusmon.txt` | line | 373 | hallucinatory monster names (→ Monsters) |
| `dat/tribute` | `%passage` + `%title` | 578 | Pratchett passages; 9,942 lines |
| `dat/data.base` | entry (keys + tab-indented body) | 515 entries, 951 lookup keys | encyclopedia (`/` and `;`); **keys must stay English** (matched against object/monster names) |
| `dat/help`, `hh`, `keyhelp`, `opthelp`, `optmenu`, `usagehlp`, `wizhelp`, `history` | paragraph | 13 / 9 / 8 / 21 / 7 / 22 / 5 / 73 | |
| `dat/cmdhelp` | line | 225 | |
| `dat/license` | — | — | legal text, kept in English (not extracted) |
| `doc/Guidebook.txt` (from `Guidebook.mn`, 6,951 lines of troff) | paragraph | 1,551 | `Guidebook.tex` is a parallel LaTeX source |

### 1.4 Lua

* **Quest text is in `dat/quest.lua` (confirmed for 5.0)**: one Lua table
  `questtext` with `text = [[...]]` / `synopsis = "..."` per role and message
  (515 `text`/`synopsis` fields, 512 strings extracted, 3,087 lines). It uses
  NetHack's own substitutions (`%p` player name, `%d` deity, `%l` leader,
  `%n` nemesis, `%o` artifact, `%H` home, …, see `questpgr.c`), **not** printf.
  The role level files `???-strt/loca/goal/fila/filb.lua` contain only map
  code plus a few `des.message` calls (4 in `Arc-loca.lua`, 1 in `Mon-loca.lua`).
* Other level messages: `des.message(...)` in `air/astral/earth/water/castle/soko*`
  and `themerms.lua`; tutorial text in `tut-1.lua` (54 strings) / `tut-2.lua`.
* **Dungeon/level names in `dat/dungeon.lua` are lookup keys** (`dname_to_dnum()`,
  `at_dgn_entrance("The Quest")`, `dungeon_branch("Fort Ludios")`). They must
  never be translated in the data; only at display time.

### 1.5 Template totals (`localization/pot/`)

| Component | .pot | Entries | English words | c-format |
|---|---|---:|---:|---:|
| Interface | `interface.pot` | 1,500 | 5,088 | 98 |
| Messages | `messages.pot` (C) | 4,561 | 27,244 | 2,567 |
| Messages | `messages-dat.pot` (rumors, oracles, epitaphs, engravings, tribute, level Lua) | 1,841 | 67,921 | 0 |
| Monsters | `monsters.pot` | 792 | 1,313 | 0 |
| Objects | `objects.pot` | 652 | 1,227 | 0 |
| Spells | `spells.pot` | 163 | 616 | 20 |
| Quests | `quests.pot` | 488 | 13,311 | 0 |
| Help | `help.pot` | 937 | 59,739 | 0 |
| Documentation | `guidebook.pot` | 1,420 | 40,965 | 0 |
| **Total (8 components)** | | **12,354** | **217,424** | |
| (untriaged) | `fragments.pot` | 8,610 | 21,240 | 967 |

`messages.pot` has more entries than C message literals because
`You_feel/You_hear/You_see` produce one msgid per prefix the engine can
build ("You hear …", "You barely hear …", "You dream that you hear …").

## 2. How English grammar is built at run time (the real translation problem)

Most visible sentences are assembled from pieces. Call sites in `src/*.c`
(`grep -o '\bNAME('`):

| Function | Call sites | Produces |
|---|---:|---|
| `Monnam` / `mon_nam` / `x_monnam` | 586 / 288 / 64 | "The newt", "it", "your little dog" |
| `xname` / `doname` | 250 / 113 | object names with quantity, BUC, enchantment |
| `an` / `An` / `the` / `The` | 187 / 15 / 130 / 55 | English articles |
| `makeplural` / `makesingular` / `plur` | 155 / 28 / 84 | English plurals |
| `s_suffix` | 163 | possessive "'s" |
| `vtense` / `otense` | 88 / 80 | verb agreement ("hits"/"hit") |
| `Tobjnam` / `yname` / `Yname2` / `aobjnam` | 79 / 67 / 48 / 14 | "Your sword glows" style phrases |
| `upstart` / `highc` | 77 / 66 | capitalize first byte |
| `hcolor` | 64 | hallucinatory colors |

Consequences for Persian:

* Translating whole format strings (what the catalog does) fixes word order
  for the sentence frame ("%s hits %s!" → "%2$s را %1$s می‌زند!"; positional
  arguments are supported and checked), but the **arguments** are still
  English noun phrases built by `objnam.c` / `do_name.c`. Those need a
  Persian noun-phrase generator (no articles; indefinite «یک …»/«…ی»; plural
  «‌ها» with ZWNJ; possessive via ezafe, which reverses order, so
  `"%s %s", s_suffix(a), b` patterns must become whole-format entries).
* Verb inflection is passed as `%s` in many messages (`vtense(..)`); those
  are in `fragments.pot` and need case-by-case rewriting into full formats.
* Persian has no grammatical gender, which removes the he/she/it problem
  for monster pronouns (`mhe()`/`mhis()` → «او»).
* `readobjnam()` (wishing) parses English; it must keep accepting English
  and may optionally accept Persian names via the catalog in reverse.
* `upstart()`/`highc()` only touch ASCII `a`–`z`, so they are harmless on
  UTF-8 Persian text.

## 3. Encoding: what 5.0 does and does not support

* **Map symbols:** 5.0 has real UTF-8 support for *glyphs*: `ENHANCED_SYMBOLS`
  (on in `include/config.h`), `src/utf8map.c`, symsets with `U+` values, and
  the Windows map draws them with `DrawTextW` (`mhmap.c` ~l.1034).
* **Text (messages, menus, status, files): byte strings, no encoding.**
  Buffers are fixed bytes: `BUFSZ` 256, `QBUFSZ` 128 (`include/global.h`).
  Every Persian letter is 2 bytes in UTF-8, so the effective length halves.
  `vpline()` truncates long messages by *bytes* (keeping the last 3 bytes),
  and `yn_function()` truncates the query at `QBUFSZ-1-3` bytes — both can
  split a UTF-8 sequence. No `wchar_t`/`mbstowcs`/`wcwidth` use exists in
  core or tty (only 2 `wchar` mentions in `src/cmd.c`).
* `MSGTYPE=` regexes, `USER_SOUNDS` and the `prevmsg` repeat check match the
  final (now translated) text.
* Records (`xlogfile`, `record`, dumplog, livelog) should stay English for
  compatibility; only the display layer should translate.

## 4. Windows GUI (win/win32) — how text is rendered today

* **Build mode is ANSI/MBCS, not Unicode.** `Makefile.nmake` compiles with
  `-D_MBCS` and no `UNICODE/_UNICODE`; the VS property sheets set
  `<CharacterSet>MultiByte</CharacterSet>` (`sys/windows/vs/default*.props`).
  So `TCHAR` is `char`, `DrawText`/`SetWindowText`/`CreateFontIndirect` are
  the `A` functions, and in `winMS.h` `NH_A2W(a,w,n)` is literally
  `strncpy` (the `MultiByteToWideChar` branch exists only under `_UNICODE`
  and uses `NH_CODEPAGE` = `GetACP()`/`GetOEMCP()`, never `CP_UTF8`).
  UTF-8 Persian text sent to the GUI today is shown as ANSI-codepage
  mojibake.
* `mhfont.c`: `mswin_get_font()` builds an ANSI `LOGFONT`, charset from
  `mswin_charset()` (`TranslateCharsetInfo(GetACP())`), metrics from
  `GetTextExtentPoint32A(" ")`; `supportsUnicode` only tests CP437 coverage.
* `mhmsgwnd.c`: message history `char text[TBUFSZ]` per line; `onPaint`
  draws with `DrawText(... DT_WORDBREAK)` and computes the caret by
  `GetTextExtentExPoint` + scanning back for ASCII spaces; `--More--` and
  message concatenation are byte-based.
* `mhmenu.c`: menus are an owner-drawn `WC_LISTVIEW` (`onMeasureItem`,
  `onDrawItem` at ~l.966/1014: selector letter, glyph, then item text split
  on `\t` into columns, drawn left-to-right with `DrawText`); text-only
  windows use an EDIT control (`SetWindowText`, ~l.577) or `DrawTextA` (~l.584).
* `mhtext.c`: text window = EDIT control filled by `SetWindowText` (~l.69).
* `mhstatus.c`: status fields drawn left-to-right with `DrawTextA`, or
  `DrawTextW` after `winos_ascii_to_wide_str()` which maps **CP437 → UTF-16**
  (`sys/windows/windsys.c` ~l.639) — not UTF-8.
* `mhdlg.c`: getlin / extended-command / player-selection dialogs from
  `NetHackW.rc`; `SetWindowText`/`SetDlgItemText` via `NH_A2W`, role/race
  ListViews, `DrawTextA` for owner-drawn items (~l.1037).
* `mhrip.c` (tombstone, centered `DrawText`), `mhsplash.c`, `mhmain.c`
  (window classes, menu bar, clipboard via `nh_compose_unicode_screenshot`,
  keyboard `WM_CHAR` → key queue), `mswproc.c` (window-port entry points:
  `mswin_putstr_ex`, `mswin_display_file`, `mswin_yn_function`,
  `mswin_getlin`, `mswin_outrip`, `mswin_raw_print` → `MessageBox`).

### 4.1 Concrete change list for Phase 3 (UTF-8 → UTF-16 + DirectWrite RTL)

The map stays exactly as it is (LTR grid, tiles, glyph code untouched).

1. **Conversion layer (new `win/win32/mhutf8.c`/`.h`)**: `nhw_u8to16()` /
   `nhw_16to8()` using `MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS)`
   with a replacement-char fallback; `winMS.h`: keep `NH_A2W` for legacy
   paths but route all *text* (not map symbols) through the UTF-8 helpers.
   Leave the project MBCS (switching the whole port to `_UNICODE` touches
   every `TCHAR` site) and call `…W` APIs explicitly in the text paths.
2. **Renderer (new `win/win32/mhdwrite.c`, C wrapper over DirectWrite COM)**:
   `IDWriteFactory` + `IDWriteTextFormat` with
   `DWRITE_READING_DIRECTION_RIGHT_TO_LEFT` and
   `DWRITE_TEXT_ALIGNMENT_LEADING`, Vazirmatn loaded from the game directory
   as a private font collection (or `AddFontResourceExW(FR_PRIVATE)` for the
   GDI fallback); `IDWriteTextLayout` for wrapping and hit-testing; draw via
   `ID2D1DCRenderTarget` bound to the existing HDC so the window procedures
   keep their structure. GDI fallback: `DrawTextW(... DT_RTLREADING | DT_RIGHT)`
   (Uniscribe shaping) when Direct2D is unavailable.
3. `mhfont.c`: `mswin_get_font()` → `LOGFONTW`/`CreateFontIndirectW`,
   `DEFAULT_CHARSET`, face from `font_message`/`font_text`/`font_menu`/
   `font_status` defaulting to Vazirmatn; parallel `IDWriteTextFormat` cache
   keyed like `font_table`; metrics from DirectWrite, not `" "` width.
4. `mhmsgwnd.c`: `onPaint` (draw + wrap + caret via
   `IDWriteTextLayout::HitTestTextPosition`), `MSNH_MSG_PUTSTR` append /
   `--More--` logic, line-fit checks; store lines as UTF-8, convert at draw.
5. `mhmenu.c`: `onMeasureItem`/`onDrawItem` mirrored for RTL (text block
   right-aligned, `\t` columns laid out right-to-left, Latin accelerator
   letters and glyph kept as isolated LTR runs), `SetWindowText`→`W`
   for titles, text-window path (EDIT → `WS_EX_RTLREADING`/`ES_RIGHT` +
   `SetWindowTextW`, or RichEdit `MSFTEDIT_CLASS`).
6. `mhtext.c`: same EDIT/RichEdit change; `mswin_display_file()` in
   `mswproc.c` reads data files as UTF-8.
7. `mhstatus.c`: replace `winos_ascii_to_wide_str` (CP437) with UTF-8
   decoding for field text; mirror field order for RTL; numbers stay LTR
   inside isolates (U+2066/U+2069).
8. `mhdlg.c` + `NetHackW.rc`: dialogs in UTF-8 (`#pragma code_page(65001)`),
   `WS_EX_LAYOUTRTL` for Persian dialogs, `GetDlgItemTextW` → UTF-8 for
   player input (names, engraving text, `#annotate`), role/race list drawing.
9. `mhrip.c`, `mhsplash.c`: tombstone/splash text through the renderer.
10. `mhmain.c` / `mhinput.c`: with a Persian keyboard layout active `WM_CHAR`
    delivers Persian letters; commands must keep their Latin bindings, so map
    command keys from virtual-key/scan codes when the active layout is
    non-Latin, while text entry (getlin) keeps the typed Unicode.
11. Core fixes needed by any UTF-8 UI (small, non-gameplay): UTF-8-safe
    truncation in `vpline()` and `yn_function()` (back up to a lead byte).

A cheap interim option worth testing first: the application manifest
`<activeCodePage>UTF-8</activeCodePage>` (Windows 10 1903+) makes every `A`
API interpret strings as UTF-8, so the existing `DrawTextA` paths would show
shaped Persian immediately (GDI shapes Arabic script itself); it does not
give RTL paragraph direction, mirroring or Vazirmatn, so it is a stopgap, not
the Phase 3 deliverable.

## 5. Reference: Ricard1974/nethack-es (branch `NetHack-5.0-es`)

Fetched via codeload tarball (default branch from the GitHub API).

* **Mechanism:** gettext-style `_()` macro (`include/config.h` Section 99)
  wrapped around literals directly in the sources: 7,361 `_("` occurrences in
  `src/*.c`, `win/tty/*.c` and `include/*.h`, with 117 of the `src/*.c` files
  touched (counted in the tarball). A tiny
  `.mo` reader (`src/nh_gettext.c`, binary search over the sorted table),
  language picked from `$LANG` in `src/lang.c` (`es`/`en` whitelist), and
  `vpline()` additionally translates every format string. Data files are
  shipped as `help.es`, `data.base.es`, `rumors.tru.es`, `quest.lua.es` … and
  `dlb_fopen()` tries `file.<lang>` first.
* **Grammar:** handled ad hoc: `s_suffix()` is a no-op for Spanish,
  `"the"`, `"god"/"goddess"`, `"your"/"a"` made translatable in specific
  places, object-name formats like `"%s amulet"` wrapped individually.
* **Validation:** `msgfmt -c`, a Spanglish word-list grep
  (`validate-spanglish.sh`), and scripted play sessions in tmux that scan the
  screen for English words (`tools/test_nethack_es.py`).
* **Documented failures we design against:** translating dungeon names
  crashed the game (`dname_to_dnum` panic) because they are lookup keys;
  machine translation destroyed printf placeholders (they emptied 294
  entries back to English); the `.mo` was not rebuilt automatically; their `es.po` shows
  spacing artifacts such as `"%s ."`.
* **What we adopt / change:** same msgid convention (English format string
  as key) and the `vpline()` hook point; but (a) no mass `_()` edits of
  gameplay files — the msgid is the string the engine already produces, so
  hooks sit only in the output path; (b) printf parity is enforced at
  load/lookup time in C, so a bad entry falls back to English instead of
  crashing; (c) context (`msgctxt`) for names; (d) keys (dungeon names,
  `data.base` keys, `Elbereth`) are never translated in data.

## 6. Phase 2 deliverables (this commit series)

* `include/nhl10n.h`, `src/nhl10n.c`: catalog layer, compiled only with
  `NH_L10N` (`make NH_L10N=1` / `nmake NH_L10N=1`). Without it the
  preprocessed `pline.c` is identical to upstream; `cmd.c`/`windows.c`
  differ only in `__LINE__` constants of overflow diagnostics (one added
  `#include` line).
  Hooks: `vpline()` (all pline-family output), `yn_function()` query,
  `getlin()` query. Catalog: `$NETHACK_LANG` (+ optional
  `$NETHACK_L10N_CATALOG`), file `nhl10n-<lang>.mo` in the data directory,
  standard GNU `.mo`, FNV-1a hash index, strict UTF-8 check, printf
  signature check (`%n` never allowed) before a translation is used as a
  format.
* `tools/l10n/`: `extract.py`, `merge.py`, `validate.py`, `coverage.py`,
  `compile.py` (pure-Python msgfmt), `make_glossary.py`, `run_tests.sh` +
  `test_nhl10n.c` (unit tests, also against GNU-msgfmt output),
  `smoke_tty.py` (starts the real game in a pty and checks the welcome line
  in Persian / English / bad-catalog fallback).
* `localization/pot/*.pot`, `localization/fa/*.po` (skeletons),
  `localization/fa/glossary.json` (181 terms), `documentation/COVERAGE.md`.

## 7. Risks and next steps

Phase 3 (RTL renderer):
* DirectWrite from C needs COM vtable calls (`dwrite.h` C bindings are
  incomplete in older SDKs); plan a thin C++ translation unit with a C API
  if the MSVC C headers are insufficient.
* Mixed-direction lines (Persian text + Latin item letters, numbers, `%d`
  damage, ASCII map symbols in messages): must use Unicode isolates and
  render with the UBA; test cases needed for each window type.
* Menu column alignment and the tty-style fixed-width assumptions in
  `mhmenu.c`/`mhstatus.c` must be redone with measured widths.
* Keyboard: Persian layout vs Latin command keys (item 10 above).
* Font licensing/packaging: Vazirmatn is SIL OFL 1.1 — ship the license file.

Phase 4 (translation):
* 12,354 entries / ~217k English words in the 8 components, plus 8,610
  untriaged fragments; Help + Guidebook + tribute are ~60% of the words.
* Noun-phrase generation (`objnam.c`/`do_name.c`) needs a Persian
  implementation behind `NH_L10N`; otherwise every message with `%s`
  arguments will mix Persian frames and English names.
* Dynamic verbs (`vtense`/`otense`) and `s_suffix` compositions must be
  rewritten as full formats; do this by triaging `fragments.pot`.
* Data files (help, data.base bodies, rumors, oracles, tribute, quest.lua)
  need a load path for translated variants (e.g. `dlb_fopen` trying
  `<name>.fa`) while keeping keys English.
* Byte limits (`BUFSZ`/`QBUFSZ`) and UTF-8-safe truncation.
* Quality: human review against `glossary.json`; `validate.py` must stay at
  0 errors in CI; `msgfmt -c` as a second opinion.
