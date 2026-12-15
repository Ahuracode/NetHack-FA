/* NetHack-FA 5.0.0	mhdwrite.cpp	DirectWrite text renderer          */
/* Copyright (c) NetHack-FA contributors, 2026.                          */
/* NetHack may be freely redistributed.  See license for details.        */

/*
 * See mhdwrite.h.  Only compiled into NH_L10N builds of NetHackW.exe.
 *
 * Implementation notes
 *  - DirectWrite is loaded at run time (dwrite.dll / DWriteCreateFactory),
 *    so the executable still starts where it is missing; then every call
 *    falls back to DrawTextW with DT_RTLREADING (GDI + Uniscribe).
 *  - Private fonts: Vazirmatn TTFs are put into an in-memory font set
 *    (IDWriteFactory5::CreateFontSetBuilder, Windows 10 1703+) that becomes
 *    a custom font collection, and are also registered for GDI with
 *    AddFontResourceExW(FR_PRIVATE) so HFONTs and standard controls
 *    (edit fields, dialogs) can use them.  Nothing is installed.
 *  - Font fallback: Arabic-script ranges -> Vazirmatn (custom collection)
 *    -> Segoe UI / Tahoma -> the system fallback.
 *  - Layouts are GDI-compatible (CreateGdiCompatibleTextLayout, natural
 *    GDI metrics) with uniform line spacing equal to the GDI font's
 *    tmHeight/tmAscent, so DirectWrite lines line up with the existing
 *    GDI-based window geometry (row heights, scroll units).
 *  - Rendering goes through IDWriteBitmapRenderTarget: the destination
 *    rectangle is copied into the render target's memory DC, glyph runs
 *    are drawn on top (ClearType over the real background), and the result
 *    is copied back.  So drawing is transparent like GDI TRANSPARENT mode;
 *    OPAQUE mode fills the text box with the DC background color first.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwrite_3.h>
#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "mhdwrite.h"

namespace {

typedef HRESULT(WINAPI *PFN_DWriteCreateFactory)(DWRITE_FACTORY_TYPE,
                                                 REFIID, IUnknown **);

template <class T> void
SafeRelease(T *&p)
{
    if (p) {
        p->Release();
        p = NULL;
    }
}

const WCHAR kVazir[] = L"Vazirmatn";

HMODULE g_dwrite_dll;
IDWriteFactory *g_factory;
IDWriteFactory2 *g_factory2;
IDWriteFactory5 *g_factory5;
IDWriteGdiInterop *g_gdi;
IDWriteRenderingParams *g_params;
IDWriteFontCollection1 *g_custom;     /* Vazirmatn, may be NULL */
IDWriteFontCollection *g_system;
IDWriteFontFallback *g_fallback;      /* may be NULL (pre-8.1) */
IDWriteBitmapRenderTarget *g_bmrt;
SIZE g_bmsz;
bool g_ok;
int g_nfiles_dw, g_nfiles_gdi;
std::vector<std::wstring> g_gdi_files;
char g_face[LF_FACESIZE] = "Tahoma";
char g_status[256] = "not initialized";

struct FmtKey {
    std::wstring face;
    int weight;
    int italic;
    int size100;
    int rtl;
    bool operator<(const FmtKey &o) const
    {
        if (face != o.face)
            return face < o.face;
        if (weight != o.weight)
            return weight < o.weight;
        if (italic != o.italic)
            return italic < o.italic;
        if (size100 != o.size100)
            return size100 < o.size100;
        return rtl < o.rtl;
    }
};
std::map<FmtKey, IDWriteTextFormat *> g_formats;

/* ---------------- UTF-8 -> UTF-16 ---------------- */

std::wstring
to_wide(const char *s, int len)
{
    std::wstring w;
    int n;

    if (!s)
        return w;
    if (len < 0)
        len = (int) strlen(s);
    if (!len)
        return w;
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, len, NULL, 0);
    if (n > 0) {
        w.resize(n);
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, len, &w[0], n);
        return w;
    }
    /* not UTF-8 (legacy symbol bytes): show them in the ANSI code page */
    n = MultiByteToWideChar(CP_ACP, 0, s, len, NULL, 0);
    if (n > 0) {
        w.resize(n);
        MultiByteToWideChar(CP_ACP, 0, s, len, &w[0], n);
    }
    return w;
}

/* UAX #9 P2/P3: direction of the first strong character, skipping
   isolated runs (LRI/RLI/FSI ... PDI); 1 = RTL, 0 = LTR, -1 = none */
int
wide_direction(const WCHAR *w, int n)
{
    int depth = 0, i;

    for (i = 0; i < n; i++) {
        WCHAR c = w[i];
        WORD t = 0;

        if (c == 0x2066 || c == 0x2067 || c == 0x2068) {
            depth++;
            continue;
        }
        if (c == 0x2069) {
            if (depth)
                depth--;
            continue;
        }
        if (depth)
            continue;
        if (c == 0x200F) /* RLM */
            return 1;
        if (c == 0x200E) /* LRM */
            return 0;
        if (c >= 0xD800 && c <= 0xDFFF)
            continue; /* astral: treat as neutral here */
        if (!GetStringTypeW(CT_CTYPE2, &c, 1, &t))
            continue;
        if (t == C2_RIGHTTOLEFT)
            return 1;
        if (t == C2_LEFTTORIGHT)
            return 0;
    }
    return -1;
}

/* DrawText prefix processing: "&&" -> "&", lone "&" dropped */
void
strip_prefix(std::wstring &w)
{
    std::wstring o;
    size_t i;

    o.reserve(w.size());
    for (i = 0; i < w.size(); i++) {
        if (w[i] == L'&') {
            if (i + 1 < w.size() && w[i + 1] == L'&') {
                o.push_back(L'&');
                i++;
            }
            continue;
        }
        o.push_back(w[i]);
    }
    w.swap(o);
}

/* ---------------- text renderer ---------------- */

struct DrawCtx {
    COLORREF color;
    HDC memdc;
};

class GdiRenderer : public IDWriteTextRenderer
{
  public:
    HRESULT STDMETHODCALLTYPE
    QueryInterface(REFIID riid, void **ppv) override
    {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWritePixelSnapping)
            || riid == __uuidof(IDWriteTextRenderer)) {
            *ppv = static_cast<IDWriteTextRenderer *>(this);
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    HRESULT STDMETHODCALLTYPE
    IsPixelSnappingDisabled(void *, BOOL *d) override
    {
        *d = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    GetCurrentTransform(void *, DWRITE_MATRIX *m) override
    {
        if (g_bmrt)
            return g_bmrt->GetCurrentTransform(m);
        m->m11 = m->m22 = 1.0f;
        m->m12 = m->m21 = m->dx = m->dy = 0.0f;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    GetPixelsPerDip(void *, FLOAT *p) override
    {
        *p = 1.0f;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    DrawGlyphRun(void *ctx, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE mode,
                 const DWRITE_GLYPH_RUN *run,
                 const DWRITE_GLYPH_RUN_DESCRIPTION *,
                 IUnknown *) override
    {
        DrawCtx *c = (DrawCtx *) ctx;

        return g_bmrt->DrawGlyphRun(x, y, mode, run, g_params, c->color,
                                    NULL);
    }
    HRESULT STDMETHODCALLTYPE
    DrawUnderline(void *ctx, FLOAT x, FLOAT y, const DWRITE_UNDERLINE *u,
                  IUnknown *) override
    {
        DrawCtx *c = (DrawCtx *) ctx;
        float x0 = (u->readingDirection == DWRITE_READING_DIRECTION_RIGHT_TO_LEFT)
                       ? x - u->width : x;

        fill(c, x0, y + u->offset, u->width, u->thickness);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    DrawStrikethrough(void *ctx, FLOAT x, FLOAT y,
                      const DWRITE_STRIKETHROUGH *s, IUnknown *) override
    {
        DrawCtx *c = (DrawCtx *) ctx;
        float x0 = (s->readingDirection == DWRITE_READING_DIRECTION_RIGHT_TO_LEFT)
                       ? x - s->width : x;

        fill(c, x0, y + s->offset, s->width, s->thickness);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    DrawInlineObject(void *ctx, FLOAT x, FLOAT y, IDWriteInlineObject *obj,
                     BOOL sideways, BOOL rtl, IUnknown *effect) override
    {
        return obj->Draw(ctx, this, x, y, sideways, rtl, effect);
    }

  private:
    static void
    fill(DrawCtx *c, float x, float y, float w, float h)
    {
        RECT r;
        HBRUSH b = CreateSolidBrush(c->color);

        r.left = (LONG) floorf(x);
        r.top = (LONG) floorf(y);
        r.right = (LONG) ceilf(x + w);
        r.bottom = r.top + (LONG) ((h < 1.0f) ? 1.0f : ceilf(h));
        FillRect(c->memdc, &r, b);
        DeleteObject(b);
    }
};

GdiRenderer g_renderer;

/* ---------------- fonts ---------------- */

void
find_font_files(const char *dirs, std::vector<std::wstring> &out)
{
    static const WCHAR *const names[] = { L"Vazirmatn-Regular.ttf",
                                          L"Vazirmatn-Medium.ttf",
                                          L"Vazirmatn-Bold.ttf" };
    std::string all = dirs ? dirs : "";
    size_t pos = 0;

    while (pos <= all.size()) {
        size_t semi = all.find(';', pos);
        std::string d = all.substr(pos, (semi == std::string::npos)
                                            ? std::string::npos
                                            : semi - pos);
        pos = (semi == std::string::npos) ? all.size() + 1 : semi + 1;
        if (d.empty())
            continue;
        std::wstring wd = to_wide(d.c_str(), (int) d.size());
        if (!wd.empty() && wd[wd.size() - 1] != L'\\'
            && wd[wd.size() - 1] != L'/')
            wd += L'\\';
        bool found = false;
        for (size_t k = 0; k < sizeof names / sizeof names[0]; k++) {
            std::wstring p = wd + names[k];
            DWORD a = GetFileAttributesW(p.c_str());
            if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) {
                out.push_back(p);
                found = true;
            }
        }
        if (found)
            return; /* first directory that has the fonts wins */
    }
}

void
load_gdi_fonts(const std::vector<std::wstring> &files)
{
    for (size_t i = 0; i < files.size(); i++) {
        if (AddFontResourceExW(files[i].c_str(), FR_PRIVATE, 0) > 0) {
            g_gdi_files.push_back(files[i]);
            g_nfiles_gdi++;
        }
    }
}

void
load_dwrite_fonts(const std::vector<std::wstring> &files)
{
    IDWriteFontSetBuilder1 *b = NULL;
    IDWriteFontSet *set = NULL;

    if (!g_factory5 || files.empty())
        return;
    if (FAILED(g_factory5->CreateFontSetBuilder(&b)))
        return;
    for (size_t i = 0; i < files.size(); i++) {
        IDWriteFontFile *ff = NULL;

        if (SUCCEEDED(g_factory5->CreateFontFileReference(files[i].c_str(),
                                                          NULL, &ff))) {
            if (SUCCEEDED(b->AddFontFile(ff)))
                g_nfiles_dw++;
            ff->Release();
        }
    }
    if (SUCCEEDED(b->CreateFontSet(&set))) {
        if (FAILED(g_factory5->CreateFontCollectionFromFontSet(set,
                                                               &g_custom)))
            g_custom = NULL;
        set->Release();
    }
    b->Release();
    if (g_custom) {
        UINT32 idx = 0;
        BOOL exists = FALSE;

        if (FAILED(g_custom->FindFamilyName(kVazir, &idx, &exists))
            || !exists) {
            SafeRelease(g_custom);
        }
    }
}

void
build_fallback()
{
    static const DWRITE_UNICODE_RANGE arabic[] = {
        { 0x0600, 0x06FF }, { 0x0750, 0x077F }, { 0x0870, 0x08FF },
        { 0xFB50, 0xFDFF }, { 0xFE70, 0xFEFF }, { 0x200C, 0x200F },
        { 0x2066, 0x2069 }
    };
    const UINT32 nar = sizeof arabic / sizeof arabic[0];
    IDWriteFontFallbackBuilder *fb = NULL;
    IDWriteFontFallback *sysfb = NULL;

    if (!g_factory2)
        return;
    if (FAILED(g_factory2->CreateFontFallbackBuilder(&fb)))
        return;
    if (g_custom) {
        const WCHAR *vz[] = { kVazir };
        fb->AddMapping(arabic, nar, vz, 1, g_custom, NULL, NULL, 1.0f);
    }
    {
        const WCHAR *sys[] = { L"Segoe UI", L"Tahoma" };
        fb->AddMapping(arabic, nar, sys, 2, NULL, NULL, NULL, 1.0f);
    }
    if (SUCCEEDED(g_factory2->GetSystemFontFallback(&sysfb))) {
        fb->AddMappings(sysfb);
        sysfb->Release();
    }
    if (FAILED(fb->CreateFontFallback(&g_fallback)))
        g_fallback = NULL;
    fb->Release();
}

bool
system_has_family(const WCHAR *face)
{
    UINT32 idx = 0;
    BOOL exists = FALSE;

    if (!g_system || !face || !*face)
        return false;
    return SUCCEEDED(g_system->FindFamilyName(face, &idx, &exists))
           && exists;
}

IDWriteTextFormat *
get_format(HDC hdc, int rtl, TEXTMETRICW *tmout, LOGFONTW *lfout)
{
    HFONT hf = (HFONT) GetCurrentObject(hdc, OBJ_FONT);
    LOGFONTW lf;
    TEXTMETRICW tm;
    FmtKey key;
    IDWriteFontCollection *coll = NULL;
    IDWriteTextFormat *fmt = NULL;
    float size;
    UINT32 idx;
    BOOL exists;

    ZeroMemory(&lf, sizeof lf);
    if (!hf || !GetObjectW(hf, sizeof lf, &lf))
        lstrcpyW(lf.lfFaceName, L"Segoe UI");
    ZeroMemory(&tm, sizeof tm);
    GetTextMetricsW(hdc, &tm);
    size = (float) (tm.tmHeight - tm.tmInternalLeading);
    if (size < 4.0f)
        size = (lf.lfHeight < 0) ? (float) -lf.lfHeight : 12.0f;

    key.face = lf.lfFaceName;
    key.weight = lf.lfWeight ? lf.lfWeight : FW_NORMAL;
    key.italic = lf.lfItalic ? 1 : 0;
    key.size100 = (int) (size * 100.0f + 0.5f);
    key.rtl = rtl;
    if (tmout)
        *tmout = tm;
    if (lfout)
        *lfout = lf;

    std::map<FmtKey, IDWriteTextFormat *>::iterator it = g_formats.find(key);
    if (it != g_formats.end())
        return it->second;

    std::wstring face = key.face;
    if (g_custom && SUCCEEDED(g_custom->FindFamilyName(face.c_str(), &idx,
                                                       &exists))
        && exists) {
        coll = g_custom;
    } else if (!system_has_family(face.c_str())) {
        /* bitmap fonts such as Fixedsys, or an unset face */
        bool fixed = (lf.lfPitchAndFamily & 3) == FIXED_PITCH
                     || (tm.tmPitchAndFamily & TMPF_FIXED_PITCH) == 0;
        face = fixed ? L"Consolas" : L"Segoe UI";
        if (!system_has_family(face.c_str()))
            face = L"Tahoma";
    }
    if (FAILED(g_factory->CreateTextFormat(
            face.c_str(), coll, (DWRITE_FONT_WEIGHT) key.weight,
            key.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, rtl ? L"fa-IR" : L"en-US",
            &fmt)))
        return NULL;
    {
        IDWriteTextFormat1 *f1 = NULL;

        if (g_fallback
            && SUCCEEDED(fmt->QueryInterface(__uuidof(IDWriteTextFormat1),
                                             (void **) &f1))) {
            f1->SetFontFallback(g_fallback);
            f1->Release();
        }
    }
    if (tm.tmAveCharWidth > 0)
        fmt->SetIncrementalTabStop((float) (8 * tm.tmAveCharWidth));
    g_formats[key] = fmt;
    return fmt;
}

/* everything needed to lay out one DrawText call */
struct Prepared {
    std::wstring text;
    int rtl_para;        /* paragraph direction */
    IDWriteTextLayout *layout;
    TEXTMETRICW tm;
    float x, y;          /* layout origin in DC coordinates */
    float w, h;          /* layout box */
    DWRITE_TEXT_METRICS m;
};

inline bool
is_arabic_script(WCHAR c)
{
    return (c >= 0x0600 && c <= 0x06FF) || (c >= 0x0750 && c <= 0x077F)
           || (c >= 0x0870 && c <= 0x08FF) || (c >= 0xFB50 && c <= 0xFDFF)
           || (c >= 0xFE70 && c <= 0xFEFF);
}

/* give every run of Arabic-script text (with the joiners/non-joiners
   inside it) the Vazirmatn family; returns true if there was any */
bool
apply_vazir_runs(IDWriteTextLayout *layout, const std::wstring &t)
{
    size_t i = 0, n = t.size();
    bool any = false;

    while (i < n) {
        if (!is_arabic_script(t[i])) {
            i++;
            continue;
        }
        size_t j = i + 1;
        while (j < n
               && (is_arabic_script(t[j]) || t[j] == 0x200C || t[j] == 0x200D
                   || (t[j] == L' ' && j + 1 < n && is_arabic_script(t[j + 1]))))
            j++;
        any = true;
        if (g_custom) {
            DWRITE_TEXT_RANGE r;
            r.startPosition = (UINT32) i;
            r.length = (UINT32) (j - i);
            layout->SetFontCollection(g_custom, r);
            layout->SetFontFamilyName(kVazir, r);
        }
        i = j;
    }
    return any;
}

UINT
visual_halign(UINT flags, int rtl_para)
{
    /* returns DT_LEFT, DT_CENTER or DT_RIGHT in visual terms */
    if (flags & DT_CENTER)
        return DT_CENTER;
    if (flags & DT_RIGHT)
        return DT_RIGHT;
    if (flags & NHDW_NATURAL)
        return rtl_para ? DT_RIGHT : DT_LEFT;
    return DT_LEFT;
}

bool
prepare(HDC hdc, const char *utf8, int len, const RECT *rc, UINT flags,
        bool calc, Prepared &p)
{
    LOGFONTW lf;
    IDWriteTextFormat *fmt;
    int d;
    UINT ha;
    DWRITE_TEXT_RANGE all;

    p.layout = NULL;
    p.text = to_wide(utf8, len);
    if (!(flags & DT_NOPREFIX))
        strip_prefix(p.text);
    if (flags & DT_SINGLELINE) {
        for (size_t i = 0; i < p.text.size(); i++)
            if (p.text[i] == L'\r' || p.text[i] == L'\n')
                p.text[i] = L' ';
    }
    d = wide_direction(p.text.c_str(), (int) p.text.size());
    /* DT_RTLREADING here means "the interface is right-to-left": it only
       decides the direction of a paragraph without strong characters */
    p.rtl_para = (d == 1) || (d < 0 && (flags & DT_RTLREADING));

    fmt = get_format(hdc, p.rtl_para, &p.tm, &lf);
    if (!fmt)
        return false;

    p.w = (float) (rc->right - rc->left);
    p.h = (float) (rc->bottom - rc->top);
    if (calc) {
        if (!(flags & DT_WORDBREAK) || p.w <= 0.0f)
            p.w = 100000.0f;
        p.h = 100000.0f;
    }
    if (p.w < 1.0f)
        p.w = 1.0f;
    if (p.h < 1.0f)
        p.h = 1.0f;

    if (FAILED(g_factory->CreateGdiCompatibleTextLayout(
            p.text.c_str(), (UINT32) p.text.size(), fmt, p.w, p.h, 1.0f,
            NULL, TRUE, &p.layout)))
        return false;

    all.startPosition = 0;
    all.length = (UINT32) p.text.size();
    p.layout->SetReadingDirection(p.rtl_para
                                      ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT
                                      : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    p.layout->SetWordWrapping((flags & DT_WORDBREAK) && !(flags & DT_SINGLELINE)
                                  ? DWRITE_WORD_WRAPPING_WRAP
                                  : DWRITE_WORD_WRAPPING_NO_WRAP);
    ha = visual_halign(flags, p.rtl_para);
    if (ha == DT_CENTER)
        p.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    else if ((ha == DT_RIGHT) == (p.rtl_para != 0))
        p.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    else
        p.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    /* Persian/Arabic script is always set in Vazirmatn when it is loaded,
       whatever the window's (Latin) font is */
    bool arabic = apply_vazir_runs(p.layout, p.text);
    if (p.tm.tmHeight > 0 && !arabic)
        /* pure Latin text: line boxes exactly like GDI's */
        p.layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,
                                 (float) p.tm.tmHeight,
                                 (float) p.tm.tmAscent);
    if (lf.lfUnderline)
        p.layout->SetUnderline(TRUE, all);
    if (lf.lfStrikeOut)
        p.layout->SetStrikethrough(TRUE, all);
    if ((flags & DT_END_ELLIPSIS) && !calc) {
        DWRITE_TRIMMING trim = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        IDWriteInlineObject *sign = NULL;

        if (SUCCEEDED(g_factory->CreateEllipsisTrimmingSign(p.layout, &sign))) {
            p.layout->SetTrimming(&trim, sign);
            sign->Release();
        }
    }
    ZeroMemory(&p.m, sizeof p.m);
    p.layout->GetMetrics(&p.m);

    p.x = (float) rc->left;
    p.y = (float) rc->top;
    if (!calc) {
        float th = p.m.height;
        if (flags & DT_VCENTER)
            p.y = (float) rc->top + floorf(((float) (rc->bottom - rc->top) - th) / 2.0f);
        else if (flags & DT_BOTTOM)
            p.y = (float) rc->bottom - th;
    }
    return true;
}

bool
ensure_target(HDC hdc, int w, int h)
{
    if (g_bmrt && g_bmsz.cx >= w && g_bmsz.cy >= h)
        return true;
    if (w < g_bmsz.cx)
        w = g_bmsz.cx;
    if (h < g_bmsz.cy)
        h = g_bmsz.cy;
    if (g_bmrt) {
        if (SUCCEEDED(g_bmrt->Resize(w, h))) {
            g_bmsz.cx = w, g_bmsz.cy = h;
            return true;
        }
        SafeRelease(g_bmrt);
    }
    if (FAILED(g_gdi->CreateBitmapRenderTarget(hdc, w, h, &g_bmrt)))
        return false;
    g_bmrt->SetPixelsPerDip(1.0f);
    g_bmsz.cx = w, g_bmsz.cy = h;
    return true;
}

/* GDI fallback (no DirectWrite): DrawTextW + Uniscribe */
int
gdi_draw(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags)
{
    std::wstring w = to_wide(utf8, len);
    int d = wide_direction(w.c_str(), (int) w.size());
    int rtl = (d == 1) || (d < 0 && (flags & DT_RTLREADING));
    UINT f = flags & ~(NHDW_NATURAL | DT_LEFT | DT_CENTER | DT_RIGHT
                       | DT_RTLREADING);
    UINT ha = visual_halign(flags, rtl);

    f |= (ha == DT_CENTER) ? DT_CENTER : (ha == DT_RIGHT) ? DT_RIGHT : DT_LEFT;
    if (rtl)
        f |= DT_RTLREADING;
    return DrawTextW(hdc, w.c_str(), (int) w.size(), rc, f);
}

} /* namespace */

/* ================= C interface ================= */

extern "C" int
nhdw_init(const char *fontdirs)
{
    PFN_DWriteCreateFactory create;
    std::vector<std::wstring> files;

    if (g_ok || g_factory)
        return g_ok ? 1 : 0;
    find_font_files(fontdirs, files);
    load_gdi_fonts(files);
    if (g_nfiles_gdi > 0)
        strcpy(g_face, "Vazirmatn");

    g_dwrite_dll = LoadLibraryW(L"dwrite.dll");
    create = g_dwrite_dll ? (PFN_DWriteCreateFactory) (void *) GetProcAddress(
                                g_dwrite_dll, "DWriteCreateFactory")
                          : NULL;
    if (create
        && SUCCEEDED(create(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            (IUnknown **) &g_factory))) {
        g_factory->QueryInterface(__uuidof(IDWriteFactory2),
                                  (void **) &g_factory2);
        g_factory->QueryInterface(__uuidof(IDWriteFactory5),
                                  (void **) &g_factory5);
        if (SUCCEEDED(g_factory->GetGdiInterop(&g_gdi))
            && SUCCEEDED(g_factory->CreateRenderingParams(&g_params))
            && SUCCEEDED(g_factory->GetSystemFontCollection(&g_system, FALSE))) {
            load_dwrite_fonts(files);
            build_fallback();
            g_ok = true;
        }
    }
    _snprintf(g_status, sizeof g_status - 1,
              "renderer=%s; Vazirmatn files found=%u, GDI private=%d, "
              "DirectWrite font set=%d (%s); fallback=%s",
              g_ok ? "DirectWrite" : "GDI/Uniscribe",
              (unsigned) files.size(), g_nfiles_gdi, g_nfiles_dw,
              g_custom ? "collection ok" : "no collection",
              g_fallback ? "custom chain" : "system");
    g_status[sizeof g_status - 1] = '\0';
    return g_ok ? 1 : 0;
}

extern "C" void
nhdw_shutdown(void)
{
    std::map<FmtKey, IDWriteTextFormat *>::iterator it;

    for (it = g_formats.begin(); it != g_formats.end(); ++it)
        it->second->Release();
    g_formats.clear();
    SafeRelease(g_bmrt);
    SafeRelease(g_fallback);
    SafeRelease(g_custom);
    SafeRelease(g_system);
    SafeRelease(g_params);
    SafeRelease(g_gdi);
    SafeRelease(g_factory5);
    SafeRelease(g_factory2);
    SafeRelease(g_factory);
    for (size_t i = 0; i < g_gdi_files.size(); i++)
        RemoveFontResourceExW(g_gdi_files[i].c_str(), FR_PRIVATE, 0);
    g_gdi_files.clear();
    g_ok = false;
}

extern "C" int
nhdw_available(void)
{
    return g_ok ? 1 : 0;
}

extern "C" int
nhdw_fonts_loaded(void)
{
    return g_nfiles_gdi > g_nfiles_dw ? g_nfiles_gdi : g_nfiles_dw;
}

extern "C" const char *
nhdw_ui_face(void)
{
    return g_face;
}

extern "C" const char *
nhdw_status(void)
{
    return g_status;
}

extern "C" int
nhdw_utf8_direction(const char *utf8, int len)
{
    std::wstring w = to_wide(utf8, len);

    return wide_direction(w.c_str(), (int) w.size());
}

extern "C" int
nhdw_DrawText(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags)
{
    Prepared p;
    bool calc = (flags & DT_CALCRECT) != 0;
    int height;

    if (!rc || !utf8)
        return 0;
    if (!g_ok)
        return gdi_draw(hdc, utf8, len, rc, flags);
    if (!prepare(hdc, utf8, len, rc, flags, calc, p)) {
        SafeRelease(p.layout);
        return gdi_draw(hdc, utf8, len, rc, flags);
    }
    height = (int) ceilf(p.m.height);
    if (calc) {
        rc->right = rc->left + (int) ceilf(p.m.widthIncludingTrailingWhitespace);
        rc->bottom = rc->top + height;
        p.layout->Release();
        return height;
    }

    /* area to render: the rectangle (or the text box with DT_NOCLIP),
       limited to the DC's clip box */
    RECT area = *rc, clip;
    if (flags & DT_NOCLIP) {
        RECT tb;
        tb.left = (LONG) floorf(p.x + p.m.left) - 2;
        tb.top = (LONG) floorf(p.y + p.m.top) - 2;
        tb.right = (LONG) ceilf(p.x + p.m.left + p.m.widthIncludingTrailingWhitespace) + 2;
        tb.bottom = (LONG) ceilf(p.y + p.m.top + p.m.height) + 2;
        UnionRect(&area, &area, &tb);
    }
    if (GetClipBox(hdc, &clip) != ERROR && clip.right > clip.left)
        IntersectRect(&area, &area, &clip);
    int aw = area.right - area.left, ah = area.bottom - area.top;
    if (aw <= 0 || ah <= 0 || aw > 16384 || ah > 16384) {
        p.layout->Release();
        return height;
    }
    if (!ensure_target(hdc, aw, ah)) {
        p.layout->Release();
        return gdi_draw(hdc, utf8, len, rc, flags);
    }
    HDC mem = g_bmrt->GetMemoryDC();
    BitBlt(mem, 0, 0, aw, ah, hdc, area.left, area.top, SRCCOPY);
    if (GetBkMode(hdc) == OPAQUE) {
        RECT tb;
        HBRUSH br = CreateSolidBrush(GetBkColor(hdc));
        tb.left = (LONG) floorf(p.x + p.m.left) - area.left;
        tb.top = (LONG) floorf(p.y + p.m.top) - area.top;
        tb.right = (LONG) ceilf(p.x + p.m.left + p.m.widthIncludingTrailingWhitespace) - area.left;
        tb.bottom = (LONG) ceilf(p.y + p.m.top + p.m.height) - area.top;
        FillRect(mem, &tb, br);
        DeleteObject(br);
    }
    DrawCtx ctx;
    ctx.color = GetTextColor(hdc);
    ctx.memdc = mem;
    p.layout->Draw(&ctx, &g_renderer, p.x - (float) area.left,
                   p.y - (float) area.top);
    BitBlt(hdc, area.left, area.top, aw, ah, mem, 0, 0, SRCCOPY);
    p.layout->Release();
    return height;
}

extern "C" BOOL
nhdw_caret_pos(HDC hdc, const char *utf8, int len, const RECT *rc,
               UINT flags, POINT *pt)
{
    Prepared p;
    FLOAT x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS hm;
    RECT r = *rc;

    if (!pt)
        return FALSE;
    if (!g_ok) {
        std::wstring w = to_wide(utf8, len);
        SIZE sz = { 0, 0 };
        int d = wide_direction(w.c_str(), (int) w.size());
        GetTextExtentPoint32W(hdc, w.c_str(), (int) w.size(), &sz);
        if (visual_halign(flags, d == 1 || (d < 0 && (flags & DT_RTLREADING)))
            == DT_RIGHT)
            pt->x = rc->right - sz.cx;
        else
            pt->x = rc->left + sz.cx;
        pt->y = rc->top;
        return TRUE;
    }
    if (!prepare(hdc, utf8, len, &r, flags & ~DT_CALCRECT, false, p)) {
        SafeRelease(p.layout);
        return FALSE;
    }
    if (p.text.empty()) {
        p.layout->HitTestTextPosition(0, FALSE, &x, &y, &hm);
    } else {
        p.layout->HitTestTextPosition((UINT32) p.text.size() - 1, TRUE, &x,
                                      &y, &hm);
    }
    pt->x = (LONG) floorf(p.x + x + 0.5f);
    pt->y = (LONG) floorf(p.y + hm.top + 0.5f);
    p.layout->Release();
    return TRUE;
}

extern "C" BOOL
nhdw_text_extent(HDC hdc, const char *utf8, int len, SIZE *sz)
{
    RECT r = { 0, 0, 0, 0 };

    if (!sz)
        return FALSE;
    nhdw_DrawText(hdc, utf8, len, &r,
                  DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX | DT_LEFT);
    sz->cx = r.right - r.left;
    sz->cy = r.bottom - r.top;
    return TRUE;
}
