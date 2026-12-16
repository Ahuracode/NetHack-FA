/* NetHack-FA 5.0.0	mhdwrite.h	DirectWrite text renderer (C interface) */
/* Copyright (c) NetHack-FA contributors, 2026.                          */
/* NetHack may be freely redistributed.  See license for details.        */

#ifndef MHDWRITE_H
#define MHDWRITE_H

/*
 * Unicode text output for the Windows GUI of NetHack-FA (NH_L10N builds).
 *
 * Game strings are UTF-8.  nhdw_DrawText() converts them to UTF-16 and lays
 * them out with DirectWrite, which does shaping (Arabic joining, ZWNJ,
 * ligatures), the Unicode Bidirectional Algorithm, font fallback and line
 * breaking.  The paragraph direction is taken from the first strong
 * character (UAX #9 rules P2/P3); a paragraph without one follows the
 * interface direction.  Strings are never reversed by hand.
 *
 * Glyphs are rendered with the DirectWrite GDI interop bitmap render target
 * onto whatever is already in the HDC, so callers keep their GDI drawing
 * code: the font is taken from the HFONT selected into the DC, the color
 * from GetTextColor(), an opaque background from GetBkMode()/GetBkColor().
 *
 * If DirectWrite (Windows 10 font sets) is not available the same calls
 * fall back to DrawTextW (GDI + Uniscribe shaping) with DT_RTLREADING.
 *
 * The map window does not use this module.
 */

#ifdef __cplusplus
extern "C" {
#endif

/* extra flags for nhdw_DrawText (outside the DT_* range) */
#define NHDW_NATURAL 0x40000000U /* align to the paragraph's start edge */

/* start-up / shutdown; fontdirs is a ';' separated list of directories to
   search for Vazirmatn-*.ttf; returns 1 if DirectWrite is used */
int nhdw_init(const char *fontdirs);
void nhdw_shutdown(void);
int nhdw_available(void);        /* DirectWrite renderer active */
void nhdw_force_gdi(int on);     /* tests: use the GDI paths even with DirectWrite */
int nhdw_fonts_loaded(void);     /* number of private font files loaded */
const char *nhdw_ui_face(void);  /* "Vazirmatn", or a system fallback */
const char *nhdw_status(void);   /* one line describing the renderer */

/* text direction of a paragraph: 1 = RTL, 0 = LTR, -1 = no strong char */
int nhdw_utf8_direction(const char *utf8, int len);

/* DrawText() work-alike for UTF-8 text; len < 0 means NUL-terminated.
   Supports DT_LEFT/DT_CENTER/DT_RIGHT, DT_TOP/DT_VCENTER/DT_BOTTOM,
   DT_SINGLELINE, DT_WORDBREAK, DT_CALCRECT, DT_NOPREFIX, DT_EXPANDTABS,
   DT_END_ELLIPSIS, DT_NOCLIP and NHDW_NATURAL.  DT_RTLREADING means "the
   interface is right-to-left": a paragraph without strong characters is
   then laid out right-to-left (and Persian locale features are used).
   Returns the text height. */
int nhdw_DrawText(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags);

/* Text with per-range attributes, laid out as one bidi paragraph (status
   lines).  Ranges are byte offsets into utf8. */
typedef struct nhdw_span {
    int start, len;
    COLORREF fg;          /* text color */
    COLORREF bg;          /* background, used when opaque */
    int opaque;
    int bold, underline;
    int bar_percent;      /* > 0: fill that share of the range's box with */
    COLORREF bar;         /* bar color, from the range's start edge, and */
    COLORREF bar_text;    /* redraw the text over the bar in this color */
} nhdw_span;
int nhdw_DrawSpans(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags,
                   const nhdw_span *spans, int nspans);

/* Position of the logical end of the text (where typing continues) when
   laid out as nhdw_DrawText(hdc, utf8, len, rc, flags) would. */
BOOL nhdw_caret_pos(HDC hdc, const char *utf8, int len, const RECT *rc,
                    UINT flags, POINT *pt);

/* width and height of single-line text */
BOOL nhdw_text_extent(HDC hdc, const char *utf8, int len, SIZE *sz);

#ifdef __cplusplus
}
#endif

#endif /* MHDWRITE_H */
