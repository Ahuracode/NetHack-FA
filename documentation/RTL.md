# Persian Unicode and right-to-left text in the Windows GUI (Phase 3)

This describes how `NetHackW.exe` shows Persian (and any UTF-8) text when it
is built with `nmake NH_L10N=1`.  Without `NH_L10N` the Windows sources
preprocess to the same tokens as upstream NetHack 5.0.0 (only `__LINE__`
values differ); `tools/l10n/check_offbuild_win32.sh` checks this.

The map window (`mhmap.c`) is not touched: its drawing, coordinates, tiles
and orientation are exactly upstream's.  Key bindings and game mechanics do
not change.

## 1. Pieces

| File | Role |
|---|---|
| `win/win32/mhdwrite.cpp`, `.h` | DirectWrite renderer behind a C interface (`nhdw_*`) |
| `win/win32/mhrtl.c`, `.h` | glue: `nhw_DrawText` wrappers, rectangle mirroring, UTF-8 window text / message boxes, keyboard, text view control, Unicode dialogs |
| `win/win32/mhselftest.c` | automated rendering test (`NETHACKW_RTL_SELFTEST`) |
| `src/nhl10n.c`, `include/nhl10n.h` | language direction, UTF-8 cutting, directional isolates |
| `fonts/` | Vazirmatn Regular/Medium/Bold v33.003 + `OFL.txt` |
| `tools/ci/win-rtl-smoke.ps1` | CI driver for the selftest, screenshots |

`winMS.h` includes `mhrtl.h`.  In the off-build `mhrtl.h` only defines
`#define nhw_DrawText DrawText` and `#define nhw_DrawTextA DrawTextA`, and
every other change sits in `#ifdef NH_L10N`.

## 2. Text model

* All game text reaching the window port is UTF-8 (catalog translations are
  validated UTF-8; English is ASCII).  The port keeps storing `char` strings
  (the project stays an MBCS build) and converts at the edge with
  `MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS)`.  Byte strings that
  are not UTF-8 (legacy 8-bit symbol sets) are shown through the ANSI/OEM
  code page instead of producing U+FFFD.
* Nothing reverses or reorders strings.  Order on screen comes from
  DirectWrite's implementation of the Unicode Bidirectional Algorithm.
* Fixed buffers are cut on code point boundaries: `vpline()` (long
  messages: `nhl10n_utf8_ellipsize`), `yn_function()` query truncation and
  the paranoid-confirm prompt (`cmd.c`), message window appends and
  `--More--`, menu item text and prompt, `yn` question, inline `getlin`
  backspace (removes a whole character) and result.

## 3. Rendering (`mhdwrite.cpp`)

* `dwrite.dll` is loaded at run time.  With Windows 10 font sets
  (`IDWriteFactory5`) the three Vazirmatn files are built into a private
  font collection; they are also registered for GDI with
  `AddFontResourceExW(FR_PRIVATE)` so HFONTs and standard controls can use
  the face name.  Fonts are looked for in `<exe dir>\fonts`, the data
  directory `fonts`, the hack directory `fonts`, then the exe directory.
* `nhdw_DrawText()` is a `DrawText()` work-alike: alignment, vertical
  centering, `DT_SINGLELINE`, `DT_WORDBREAK`, `DT_CALCRECT`, prefix
  processing, tabs (`DT_EXPANDTABS`), `DT_END_ELLIPSIS`, `DT_NOCLIP`.  The
  font is taken from the HFONT selected in the DC (face, weight, italic,
  underline, size = `tmHeight - tmInternalLeading`), the color from
  `GetTextColor()`, opaque background from `GetBkMode()/GetBkColor()`.
* Layouts are GDI-compatible (`CreateGdiCompatibleTextLayout`, GDI natural
  metrics).  Latin-only text gets uniform line spacing equal to the GDI
  font's `tmHeight`/`tmAscent`, so lines sit exactly where upstream's GDI
  geometry (row heights, scroll units, caret) expects them.  Text with
  Arabic-script letters uses the fonts' natural line height.
* Every run of Arabic-script letters (with ZWNJ/ZWJ inside it) is set in
  Vazirmatn, whatever the window's Latin font is.  Font fallback chain:
  Arabic ranges -> Vazirmatn -> Segoe UI / Tahoma -> system fallback.
* Glyphs are drawn with the GDI interop bitmap render target: the target
  rectangle is copied into its memory DC, glyph runs are drawn on top
  (ClearType on the real background) and the result is copied back.  The
  bitmap render target ignores GDI clip regions, so effects that need
  clipping (the HP bar) are composed with `BitBlt`.
* If DirectWrite or font sets are unavailable every call falls back to
  `DrawTextW` with `DT_RTLREADING` (GDI + Uniscribe shaping).
* `NETHACKW_DW_LOG=<file>` writes a trace of renderer calls.

### Paragraph direction and alignment

* Paragraph direction: the first strong character (UAX #9 P2/P3, skipping
  isolated runs).  In a right-to-left interface a paragraph is also
  right-to-left if it has no strong character or if it contains any
  Persian letter: translated messages often start with a Latin argument
  (`"%s %s, welcome..."` gives `"Hello Agent, ..."`) and must still read as
  Persian sentences.  Pure Latin text stays left-to-right.
* The interface is right-to-left when the loaded catalog's language is
  right-to-left (`nhl10n_rtl()`: fa, ar, he, ur, ps, ckb, ...).  No catalog,
  no RTL: the build behaves like upstream apart from rendering.
* Alignment: `nhw_DrawText()` mirrors `DT_LEFT`/`DT_RIGHT` in an RTL
  interface.  Code that places text in a sub-rectangle (menu columns,
  letters, check boxes, the "Count:" box, player-selection rows) mirrors the
  rectangle with `nhw_mirror_rect()` inside the visible width; bitmaps
  (tiles, check marks) are positioned there, never flipped.
* Latin technical tokens inside Persian text use Unicode isolates:
  `nhl10n_isolate(buf, size, s, NHL_ISO_LTR)` wraps `s` in LRI...PDI
  (keys, commands, paths, coordinates); `NHL_ISO_AUTO` uses FSI...PDI for
  text of unknown direction.  It is a no-op in an LTR interface.  The
  window port uses it for the `yn` choices `[ynq] (n)` and `--More--`.

## 4. Windows

| Window | What changed (only with `NH_L10N`) |
|---|---|
| Message (`mhmsgwnd.c`) | DirectWrite wrap/draw; indent on the start edge; caret from `HitTestTextPosition` at the logical end; `--More--` translated and isolated; UTF-8-safe appends |
| Menu (`mhmenu.c`) | rows laid out as upstream, then mirrored: check box and letter on the right, `\t` columns running leftwards, each column right-aligned; prompt header owner-drawn; menu text mode uses the text view |
| Text (`mhtext.c`) | EDIT control replaced by a DirectWrite text view (same id, scrolling, keys); each line is its own paragraph: Persian lines right-aligned, English lines (help files) stay left-aligned; text windows keep the fixed-pitch font so English tables stay aligned |
| Status (`mhstatus.c`) | each status line is one bidi paragraph built from the fields (colors, bold, underline, inverse, HP bar per field range) and right-aligned; Latin fields keep their order, Persian fields run right to left |
| getlin dialog (`mhdlg.c`) | created as a Unicode dialog (`DialogBoxIndirectParamW`), mirrored (`WS_EX_LAYOUTRTL`), Vazirmatn in the edit field, result read with `GetWindowTextW` -> UTF-8 |
| Player selection | owner-drawn role/race names through the renderer, mirrored |
| RIP, splash | renderer |
| Message boxes | `MessageBoxW` with UTF-8 text, `MB_RTLREADING | MB_RIGHT` in RTL |

Fonts: in an RTL interface the message, menu and status windows use
Vazirmatn unless the player picked a face other than upstream's sample
defaults (Arial, Courier New).  Text windows keep the configured Latin
font; Persian in them is still set in Vazirmatn by the renderer.

## 5. Keyboard

* Command input (main window `WM_KEYDOWN`): if the active layout types a
  non-ASCII character for the key (Persian), the key is read as on a US
  keyboard by scan code (Shift, Caps Lock and Ctrl handled; numpad digits by
  virtual key).  Latin layouts (US, AZERTY, Dvorak, ...) are untouched:
  the check uses `ToUnicodeEx(..., 0x4)` which does not disturb dead keys.
* Menus and text windows (`WM_CHAR`) and Alt+letter (`WM_SYSCHAR`) are
  remapped the same way, so menu letters work on a Persian layout.
* Text entry keeps Persian: during the inline `getlin` the main window
  delivers what the layout types as UTF-8 bytes; continuation bytes are not
  taken for Enter (0x8D); backspace removes a whole character.  The popup
  `getlin` dialog is a Unicode edit control.

## 6. Application manifest

Not changed.  `activeCodePage=UTF-8` would make the remaining `A` calls
interpret bytes as UTF-8, but the GUI no longer depends on `A` calls for
game text, and the setting would also change file name handling and the
off-build.  It gives no bidi paragraph direction or font control.

## 7. Selftest and CI

`NETHACKW_RTL_SELFTEST=<dir>` (NH_L10N builds only): when the game first
waits for a command it drives the real window code with strings from the
catalog (`tools/l10n/testdata/rtl-fa.po`, real Persian translations of the
welcome message, prompts, a menu, mixed Persian/Latin/number lines and ZWNJ
words), captures each window while it blocks (a thread timer inside the
modal loop saves `PrintWindow` and screen captures as BMP), dismisses it
like a player, checks Persian keyboard handling through the real
`WM_KEYDOWN` path (layout 00000429), writes `selftest.txt` and exits.  The
Windows CI job (l10n=on) runs it with `tools/ci/win-rtl-smoke.ps1`, converts
the captures to PNG and uploads them as the `rtl-screenshots` artifact.

## 8. Known limits

* Text inside standard controls that are still ANSI (extended command list,
  splash "extra info" box, About box) is ASCII today; they need `W` controls
  if they ever show translated text.
* Window captions of ANSI windows are set through `DefWindowProcW`; the
  caption bar uses the system font (no Vazirmatn).
* Text windows have no horizontal scrolling; long lines wrap.
* The status line is one paragraph per line: a field whose own text mixes
  directions is ordered by the line's direction.
