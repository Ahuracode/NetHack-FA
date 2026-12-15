/* NetHack-FA 5.0.0	mhrtl.h	UTF-8 / right-to-left glue for the GUI      */
/* Copyright (c) NetHack-FA contributors, 2026.                          */
/* NetHack may be freely redistributed.  See license for details.        */

#ifndef MHRTL_H
#define MHRTL_H

/*
 * In NH_L10N builds the Windows GUI treats all game text as UTF-8 and
 * draws it through mhdwrite (DirectWrite).  The window code calls the
 * nhw_* wrappers below; without NH_L10N each wrapper is a macro for the
 * Win32 call the upstream code made, so the off-build compiles to the
 * upstream code.
 *
 * Layout rule for nhw_DrawText() in a right-to-left interface (the loaded
 * catalog's language is fa, ar, he, ...): horizontal alignment flags are
 * mirrored (DT_LEFT <-> DT_RIGHT) and paragraphs without strong
 * characters are right-to-left.  Callers that position text inside a
 * rectangle narrower than the window must mirror that rectangle with
 * nhw_mirror_rect() first.  In a left-to-right interface the alignment is
 * kept, except that a paragraph starting with a right-to-left letter is
 * aligned to the right edge (NHDW_NATURAL).
 */

#ifdef NH_L10N

#include "mhdwrite.h"
#include "nhl10n.h"

/* interface direction (from the loaded message catalog) */
int nhw_rtl(void);

/* fonts: called once from mswin_init_nhwindows() */
void nhw_init_text_rendering(void);
/* default face for text windows of the given type in an RTL interface,
   or NULL to keep upstream's choice */
const char *nhw_default_face(int win_type);

/* DrawText replacements for UTF-8 game text */
UINT nhw_dt_flags(UINT flags);
int nhw_DrawTextU8(HDC hdc, const char *s, int len, RECT *rc, UINT flags);
#define nhw_DrawText(hdc, s, len, rc, flags) \
    nhw_DrawTextU8((hdc), (const char *) (s), (int) (len), (rc), (flags))
#define nhw_DrawTextA(hdc, s, len, rc, flags) \
    nhw_DrawTextU8((hdc), (s), (int) (len), (rc), (flags))
/* free-standing text (no alignment mirroring), e.g. inside mirrored
   rectangles that already carry the right alignment */
#define nhw_DrawTextRaw(hdc, s, len, rc, flags) \
    nhdw_DrawText((hdc), (const char *) (s), (int) (len), (rc), (flags))
BOOL nhw_GetTextExtentU8(HDC hdc, const char *s, int len, SIZE *sz);

/* mirror r horizontally inside [left, right] when the interface is RTL */
void nhw_mirror_rect(RECT *r, LONG left, LONG right);

/* conversions; results are malloc()ed, caller frees */
WCHAR *nhw_u8to16(const char *s);
char *nhw_16to8(const WCHAR *w);

/* window text / message boxes with UTF-8 strings */
BOOL nhw_SetWindowTextU8(HWND hwnd, const char *s);
int nhw_GetWindowTextU8(HWND hwnd, char *buf, int bufsz);
int nhw_MessageBoxU8(HWND hwnd, const char *text, const char *title,
                     UINT type);

/* UTF-8 safe byte limits for fixed buffers (see nhl10n.h) */
void nhw_utf8_fix_end(char *s);

/* keyboard: command keys under a non-Latin keyboard layout */
int nhw_kbd_command_key(WPARAM vk, LPARAM lParam, const BYTE *kbd_state,
                        WORD *out);
WPARAM nhw_kbd_fix_char(WPARAM ch, LPARAM lParam);
/* set while mswin_getlin() reads a line in the message window */
extern int nhw_text_entry;
/* text entry: UTF-8 bytes of what the key types in the active layout;
   returns the byte count, 0 for nothing (dead key), -1 to let the caller
   handle the key as before */
int nhw_kbd_text_input(WPARAM vk, LPARAM lParam, const BYTE *kbd_state,
                       char *out, int outsz);

/* read-only DirectWrite text view replacing the EDIT controls of text
   windows; returns the new control (same id, same rectangle) */
HWND nhw_replace_with_textview(HWND dlg, int id);

/* modal dialog from a resource template, created as a Unicode dialog,
   mirrored (WS_EX_LAYOUTRTL) when the interface is RTL */
INT_PTR nhw_DialogBoxParamU(HINSTANCE inst, LPCSTR tmpl, HWND parent,
                            DLGPROC proc, LPARAM param);

/* automated rendering test (NETHACKW_RTL_SELFTEST) */
void nhw_selftest_maybe_run(void);

#else /* !NH_L10N */

/* object-like, so the preprocessed off-build is token-identical */
#define nhw_DrawText DrawText
#define nhw_DrawTextA DrawTextA

#endif /* NH_L10N */

#endif /* MHRTL_H */
