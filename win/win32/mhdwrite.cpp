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
#include <usp10.h>
#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>

#include "mhdwrite.h"

#ifdef _MSC_VER
#pragma comment(lib, "usp10.lib")
#endif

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
bool g_force_gdi; /* nhdw_force_gdi(): test the GDI path with DirectWrite */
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

/* number of well-formed multi-byte UTF-8 sequences in s */
int
utf8_sequences(const char *s, int len)
{
    int i = 0, n = 0;

    while (i < len) {
        unsigned char c = (unsigned char) s[i];
        int need = (c >= 0xF0 && c < 0xF5) ? 4 : (c >= 0xE0) ? 3
                   : (c >= 0xC2) ? 2 : 1;
        if (c < 0xC2 || c >= 0xF5 || i + need > len) {
            i++;
            continue;
        }
        int k;
        for (k = 1; k < need; k++)
            if ((((unsigned char) s[i + k]) & 0xC0) != 0x80)
                break;
        if (k == need) {
            n++;
            i += need;
        } else {
            i++;
        }
    }
    return n;
}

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
    /* an incomplete sequence at the very end (a character being typed)
       is not shown */
    {
        int i = len, back = 0;
        while (i > 0 && back < 3 && (((unsigned char) s[i - 1]) & 0xC0) == 0x80)
            i--, back++;
        if (i > 0) {
            unsigned char c = (unsigned char) s[i - 1];
            int need = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
            if (c >= 0xC0 && len - (i - 1) < need)
                len = i - 1;
        }
        if (!len)
            return w;
    }
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, len, NULL, 0);
    if (n > 0) {
        w.resize(n);
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, len, &w[0], n);
        return w;
    }
    /* mostly UTF-8 with a damaged sequence: decode it as UTF-8 anyway
       (U+FFFD for the bad bytes) rather than as a legacy code page */
    if (utf8_sequences(s, len) > 0) {
        n = MultiByteToWideChar(CP_UTF8, 0, s, len, NULL, 0);
        if (n > 0) {
            w.resize(n);
            MultiByteToWideChar(CP_UTF8, 0, s, len, &w[0], n);
            return w;
        }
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

/* any strong right-to-left character (outside isolates too) */
bool
has_rtl(const WCHAR *w, int n)
{
    for (int i = 0; i < n; i++) {
        WCHAR c = w[i];
        WORD t = 0;

        if (c < 0x0590)
            continue;
        if (c == 0x200F)
            return true;
        if (c >= 0xD800 && c <= 0xDFFF)
            continue;
        if (GetStringTypeW(CT_CTYPE2, &c, 1, &t) && t == C2_RIGHTTOLEFT)
            return true;
    }
    return false;
}

inline void
nhUnused(int) {}

int
para_rtl(const std::wstring &w, UINT flags)
{
    int d = wide_direction(w.c_str(), (int) w.size());

    return (d == 1)
           || ((flags & DT_RTLREADING)
               && (d < 0 || has_rtl(w.c_str(), (int) w.size())));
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
    int override_from, override_to; /* glyph runs of this text range ... */
    COLORREF override_color;        /* ... drawn in this color (bars) */
};

/* drawing effect carrying a text color for a range of a layout */
class ColorEffect : public IUnknown
{
  public:
    explicit ColorEffect(COLORREF c) : color(c), refs(1) {}
    virtual ~ColorEffect() {}
    COLORREF color;
    HRESULT STDMETHODCALLTYPE
    QueryInterface(REFIID riid, void **ppv) override
    {
        if (riid == __uuidof(IUnknown)) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE
    Release() override
    {
        ULONG r = --refs;
        if (!r)
            delete this;
        return r;
    }

  private:
    ULONG refs;
};

/* optional trace of every call (NETHACKW_DW_LOG=<file>) */
FILE *g_trace;
int g_trace_n;
void
trace(const char *fmt, ...)
{
    va_list ap;

    if (!g_trace || g_trace_n > 4000)
        return;
    g_trace_n++;
    va_start(ap, fmt);
    vfprintf(g_trace, fmt, ap);
    va_end(ap);
    fputc('\n', g_trace);
    fflush(g_trace);
}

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
                 const DWRITE_GLYPH_RUN_DESCRIPTION *desc,
                 IUnknown *effect) override
    {
        DrawCtx *c = (DrawCtx *) ctx;
        COLORREF col = effect ? static_cast<ColorEffect *>(effect)->color
                              : c->color;

        if (desc && c->override_to > c->override_from
            && (int) desc->textPosition >= c->override_from
            && (int) desc->textPosition < c->override_to)
            col = c->override_color;
        return g_bmrt->DrawGlyphRun(x, y, mode, run, g_params, col, NULL);
    }
    HRESULT STDMETHODCALLTYPE
    DrawUnderline(void *ctx, FLOAT x, FLOAT y, const DWRITE_UNDERLINE *u,
                  IUnknown *effect) override
    {
        DrawCtx *c = (DrawCtx *) ctx, cc = *c;

        if (effect)
            cc.color = static_cast<ColorEffect *>(effect)->color;
        c = &cc;
        float x0 = (u->readingDirection == DWRITE_READING_DIRECTION_RIGHT_TO_LEFT)
                       ? x - u->width : x;

        fill(c, x0, y + u->offset, u->width, u->thickness);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    DrawStrikethrough(void *ctx, FLOAT x, FLOAT y,
                      const DWRITE_STRIKETHROUGH *s, IUnknown *effect) override
    {
        DrawCtx *c = (DrawCtx *) ctx, cc = *c;

        if (effect)
            cc.color = static_cast<ColorEffect *>(effect)->color;
        c = &cc;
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
    /* DT_RTLREADING here means "the interface is right-to-left".  Then a
       paragraph is right-to-left if its first strong character is (UAX #9
       P2/P3), if it has none, or if it contains any right-to-left letter
       at all: translated messages often start with a Latin argument
       ("%s %s, ..." -> "Hello Agent, ...") and must still read as Persian
       sentences.  Pure Latin text stays left-to-right.  In a left-to-right
       interface the plain P2/P3 rule applies. */
    p.rtl_para = para_rtl(p.text, flags);
    nhUnused(d);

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
    int rtl = para_rtl(w, flags);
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
    {
        const char *tf = getenv("NETHACKW_DW_LOG");
        if (tf && *tf)
            g_trace = fopen(tf, "w");
    }
    find_font_files(fontdirs, files);
    load_gdi_fonts(files);
    if (g_nfiles_gdi > 0)
        strcpy(g_face, "Vazirmatn");

    {
        /* NETHACKW_NO_DWRITE=1: run as if DirectWrite were missing */
        const char *nd = getenv("NETHACKW_NO_DWRITE");
        g_dwrite_dll = (nd && *nd && *nd != '0') ? NULL
                                                 : LoadLibraryW(L"dwrite.dll");
    }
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
    trace("init: %s; dirs=%s", g_status, fontdirs ? fontdirs : "");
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

extern "C" void
nhdw_force_gdi(int on)
{
    g_force_gdi = on != 0;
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

/* UTF-16 index of a UTF-8 byte offset */
static UINT32
u16_index(const char *utf8, int byteoff)
{
    int n;

    if (byteoff <= 0)
        return 0;
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, byteoff,
                            NULL, 0);
    if (n <= 0)
        n = MultiByteToWideChar(CP_ACP, 0, utf8, byteoff, NULL, 0);
    return n > 0 ? (UINT32) n : 0;
}

/*
 * GDI fallback for text with per-range attributes (status lines without
 * DirectWrite).  Uniscribe lays the paragraph out once (bidi, shaping,
 * font fallback); ScriptStringCPtoX gives each character's box, and each
 * range is then drawn by redrawing the whole line clipped to that range's
 * boxes in its own color: background boxes, bold (overstrike), underline,
 * and the hit point bar (the bar's part of the range in bar_text color).
 */
struct GdiBox {
    int x0, x1; /* visual pixel range, x0 < x1 */
};

static void
range_boxes(SCRIPT_STRING_ANALYSIS ssa, int ox, UINT32 s, UINT32 l,
            std::vector<GdiBox> &out)
{
    out.clear();
    for (UINT32 i = s; i < s + l; i++) {
        int a = 0, b = 0;

        if (FAILED(ScriptStringCPtoX(ssa, (int) i, FALSE, &a))
            || FAILED(ScriptStringCPtoX(ssa, (int) i, TRUE, &b)))
            continue;
        GdiBox g;
        g.x0 = ox + (a < b ? a : b);
        g.x1 = ox + (a < b ? b : a);
        if (g.x1 <= g.x0)
            continue;
        /* merge with a touching box (characters of one visual run) */
        bool merged = false;
        for (size_t k = 0; k < out.size(); k++)
            if (g.x0 <= out[k].x1 && g.x1 >= out[k].x0) {
                if (g.x0 < out[k].x0)
                    out[k].x0 = g.x0;
                if (g.x1 > out[k].x1)
                    out[k].x1 = g.x1;
                merged = true;
                break;
            }
        if (!merged)
            out.push_back(g);
    }
}

static HRGN
boxes_region(const std::vector<GdiBox> &bx, int top, int bottom)
{
    HRGN r = CreateRectRgn(0, 0, 0, 0);

    for (size_t k = 0; k < bx.size(); k++) {
        HRGN b = CreateRectRgn(bx[k].x0, top, bx[k].x1, bottom);
        CombineRgn(r, r, b, RGN_OR);
        DeleteObject(b);
    }
    return r;
}

/* draw the laid-out line clipped to rgn (intersected with the DC's clip) */
static void
out_clipped(HDC hdc, SCRIPT_STRING_ANALYSIS ssa, int ox, int oy, HRGN rgn,
            COLORREF col, bool bold)
{
    int sv = SaveDC(hdc);

    ExtSelectClipRgn(hdc, rgn, RGN_AND);
    SetTextColor(hdc, col);
    SetBkMode(hdc, TRANSPARENT);
    ScriptStringOut(ssa, ox, oy, 0, NULL, 0, 0, FALSE);
    if (bold) /* overstrike: widths stay those of the normal font */
        ScriptStringOut(ssa, ox + 1, oy, 0, NULL, 0, 0, FALSE);
    RestoreDC(hdc, sv);
}

static int
gdi_draw_spans(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags,
               const nhdw_span *spans, int nspans)
{
    std::wstring w = to_wide(utf8, len);
    int rtl = para_rtl(w, flags);
    SCRIPT_STRING_ANALYSIS ssa = NULL;
    SCRIPT_CONTROL sc;
    SCRIPT_STATE ss;
    TEXTMETRICW tm;
    const SIZE *psz;
    int ox, oy, width, height, k, sv;
    COLORREF base = GetTextColor(hdc);
    std::vector<GdiBox> bx;

    if ((flags & DT_CALCRECT) || w.empty() || !(flags & DT_SINGLELINE))
        return gdi_draw(hdc, utf8, len, rc, flags);
    ZeroMemory(&sc, sizeof sc);
    ZeroMemory(&ss, sizeof ss);
    ss.uBidiLevel = rtl ? 1 : 0;
    if (FAILED(ScriptStringAnalyse(hdc, w.c_str(), (int) w.size(),
                                   (int) w.size() * 3 / 2 + 16, -1,
                                   SSA_GLYPHS | SSA_FALLBACK
                                       | (rtl ? SSA_RTL : 0),
                                   0, &sc, &ss, NULL, NULL, NULL, &ssa))
        || !ssa)
        return gdi_draw(hdc, utf8, len, rc, flags);
    psz = ScriptString_pSize(ssa);
    width = psz ? psz->cx : 0;
    GetTextMetricsW(hdc, &tm);
    height = tm.tmHeight;
    switch (visual_halign(flags, rtl)) {
    case DT_RIGHT:
        ox = rc->right - width;
        break;
    case DT_CENTER:
        ox = rc->left + (rc->right - rc->left - width) / 2;
        break;
    default:
        ox = rc->left;
        break;
    }
    oy = (flags & DT_VCENTER) ? rc->top + (rc->bottom - rc->top - height) / 2
         : (flags & DT_BOTTOM) ? rc->bottom - height
                               : rc->top;

    sv = SaveDC(hdc);
    if (!(flags & DT_NOCLIP))
        IntersectClipRect(hdc, rc->left, rc->top, rc->right, rc->bottom);
    if (GetBkMode(hdc) == OPAQUE) {
        RECT tb = { ox, oy, ox + width, oy + height };
        HBRUSH br = CreateSolidBrush(GetBkColor(hdc));
        FillRect(hdc, &tb, br);
        DeleteObject(br);
    }

    /* text outside every range: the DC's color */
    HRGN rest = CreateRectRgn(ox - 2, oy, ox + width + 2, oy + height);
    for (k = 0; k < nspans; k++) {
        UINT32 s16 = u16_index(utf8, spans[k].start);
        int e = spans[k].start + spans[k].len;
        UINT32 e16 = u16_index(utf8, e > len ? len : e);

        if (e16 <= s16)
            continue;
        range_boxes(ssa, ox, s16, e16 - s16, bx);
        HRGN r = boxes_region(bx, oy, oy + height);
        CombineRgn(rest, rest, r, RGN_DIFF);
        DeleteObject(r);
    }
    out_clipped(hdc, ssa, ox, oy, rest, base, false);
    DeleteObject(rest);

    for (k = 0; k < nspans; k++) {
        const nhdw_span &sp = spans[k];
        UINT32 s16 = u16_index(utf8, sp.start);
        int e = sp.start + sp.len;
        UINT32 e16 = u16_index(utf8, e > len ? len : e);

        if (e16 <= s16)
            continue;
        range_boxes(ssa, ox, s16, e16 - s16, bx);
        if (bx.empty())
            continue;
        HRGN r = boxes_region(bx, oy, oy + height);
        if (sp.opaque) {
            HBRUSH br = CreateSolidBrush(sp.bg);
            FillRgn(hdc, r, br);
            DeleteObject(br);
        }
        if (sp.bar_percent > 0) {
            /* the bar grows from the range's start edge: the right edge
               when its first character runs right-to-left */
            int a = 0, b = 0, lo = bx[0].x0, hi = bx[0].x1, bw;
            bool frtl;

            for (size_t q = 1; q < bx.size(); q++) {
                if (bx[q].x0 < lo)
                    lo = bx[q].x0;
                if (bx[q].x1 > hi)
                    hi = bx[q].x1;
            }
            ScriptStringCPtoX(ssa, (int) s16, FALSE, &a);
            ScriptStringCPtoX(ssa, (int) s16, TRUE, &b);
            frtl = a > b;
            bw = ((hi - lo) * (sp.bar_percent > 100 ? 100 : sp.bar_percent))
                 / 100;
            RECT brc = { frtl ? hi - bw : lo, oy, frtl ? hi : lo + bw,
                         oy + height };
            HRGN br = CreateRectRgnIndirect(&brc), outside;
            HBRUSH bb = CreateSolidBrush(sp.bar);

            CombineRgn(br, br, r, RGN_AND);
            FillRgn(hdc, br, bb);
            DeleteObject(bb);
            outside = CreateRectRgn(0, 0, 0, 0);
            CombineRgn(outside, r, br, RGN_DIFF);
            out_clipped(hdc, ssa, ox, oy, outside, sp.fg, sp.bold != 0);
            out_clipped(hdc, ssa, ox, oy, br, sp.bar_text, sp.bold != 0);
            DeleteObject(outside);
            DeleteObject(br);
        } else {
            out_clipped(hdc, ssa, ox, oy, r, sp.fg, sp.bold != 0);
        }
        if (sp.underline) {
            HPEN pen = CreatePen(PS_SOLID, 1, sp.fg);
            HGDIOBJ op = SelectObject(hdc, pen);
            int uy = oy + tm.tmAscent + 1;

            for (size_t q = 0; q < bx.size(); q++) {
                MoveToEx(hdc, bx[q].x0, uy, NULL);
                LineTo(hdc, bx[q].x1, uy);
            }
            SelectObject(hdc, op);
            DeleteObject(pen);
        }
        DeleteObject(r);
    }
    RestoreDC(hdc, sv);
    SetTextColor(hdc, base);
    ScriptStringFree(&ssa);
    return height;
}

static bool
fill_range_boxes(Prepared &p, HDC mem, const RECT &area, UINT32 start,
                 UINT32 len, COLORREF col, int percent, RECT *barrect = NULL)
{
    DWRITE_HIT_TEST_METRICS hm[16];
    UINT32 n = 0, i;
    HBRUSH br;
    float minx = 1e9f, maxx = -1e9f, top = 0, h = 0;
    bool rtlrun = false;

    if (!len)
        return false;
    if (FAILED(p.layout->HitTestTextRange(start, len, 0, 0, hm, 16, &n)))
        return false;
    br = CreateSolidBrush(col);
    for (i = 0; i < n && i < 16; i++) {
        if (hm[i].left < minx)
            minx = hm[i].left;
        if (hm[i].left + hm[i].width > maxx)
            maxx = hm[i].left + hm[i].width;
        top = hm[i].top;
        h = hm[i].height;
        if (hm[i].bidiLevel & 1)
            rtlrun = true;
        if (percent <= 0) {
            RECT r;
            r.left = (LONG) floorf(p.x + hm[i].left) - area.left;
            r.top = (LONG) floorf(p.y + hm[i].top) - area.top;
            r.right = (LONG) ceilf(p.x + hm[i].left + hm[i].width) - area.left;
            r.bottom = (LONG) ceilf(p.y + hm[i].top + hm[i].height) - area.top;
            FillRect(mem, &r, br);
        }
    }
    if (percent > 0 && n > 0) {
        /* a bar over the whole box of the range, growing from the
           range's start edge (right edge for right-to-left text) */
        float w = (maxx - minx) * (float) percent / 100.0f;
        RECT r;
        float l = rtlrun ? maxx - w : minx;
        r.left = (LONG) floorf(p.x + l) - area.left;
        r.right = (LONG) ceilf(p.x + l + w) - area.left;
        r.top = (LONG) floorf(p.y + top) - area.top;
        r.bottom = (LONG) ceilf(p.y + top + h) - area.top;
        FillRect(mem, &r, br);
        if (barrect)
            *barrect = r;
    }
    DeleteObject(br);
    return n > 0;
}

static int
draw_text_spans(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags,
                const nhdw_span *spans, int nspans)
{
    Prepared p;
    bool calc = (flags & DT_CALCRECT) != 0;
    int height, k;
    std::vector<UINT32> s16(nspans > 0 ? nspans : 1),
        l16(nspans > 0 ? nspans : 1);

    if (!rc || !utf8)
        return 0;
    if (len < 0)
        len = (int) strlen(utf8);
    if (!g_ok || g_force_gdi)
        return nspans > 0
                   ? gdi_draw_spans(hdc, utf8, len, rc, flags, spans, nspans)
                   : gdi_draw(hdc, utf8, len, rc, flags);
    if (!prepare(hdc, utf8, len, rc, flags, calc, p)) {
        trace("prepare failed len=%d", len);
        SafeRelease(p.layout);
        return nspans > 0
                   ? gdi_draw_spans(hdc, utf8, len, rc, flags, spans, nspans)
                   : gdi_draw(hdc, utf8, len, rc, flags);
    }
    /* per-range attributes (status fields) */
    for (k = 0; k < nspans; k++) {
        DWRITE_TEXT_RANGE r;
        int e = spans[k].start + spans[k].len;

        if (e > len)
            e = len;
        s16[k] = u16_index(utf8, spans[k].start);
        l16[k] = u16_index(utf8, e) - s16[k];
        r.startPosition = s16[k];
        r.length = l16[k];
        if (!r.length)
            continue;
        ColorEffect *ce = new ColorEffect(spans[k].fg);
        p.layout->SetDrawingEffect(ce, r);
        ce->Release();
        if (spans[k].bold)
            p.layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, r);
        if (spans[k].underline)
            p.layout->SetUnderline(TRUE, r);
    }
    if (nspans)
        p.layout->GetMetrics(&p.m);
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
    int cbr = GetClipBox(hdc, &clip);
    if (cbr != ERROR && cbr != NULLREGION)
        IntersectRect(&area, &area, &clip);
    int aw = area.right - area.left, ah = area.bottom - area.top;
    trace("draw len=%d flags=%08x rc=(%ld,%ld,%ld,%ld) clip=%d(%ld,%ld,%ld,%ld) "
          "area=%dx%d rtl=%d text_w=%.1f h=%.1f x=%.1f y=%.1f color=%06lx bk=%d",
          len, flags, rc->left, rc->top, rc->right, rc->bottom, cbr,
          clip.left, clip.top, clip.right, clip.bottom, aw, ah, p.rtl_para,
          p.m.widthIncludingTrailingWhitespace, p.m.height, p.x + p.m.left,
          p.y, (unsigned long) GetTextColor(hdc), GetBkMode(hdc));
    if (aw <= 0 || ah <= 0 || aw > 16384 || ah > 16384) {
        p.layout->Release();
        return height;
    }
    if (!ensure_target(hdc, aw, ah)) {
        p.layout->Release();
        return nspans > 0
                   ? gdi_draw_spans(hdc, utf8, len, rc, flags, spans, nspans)
                   : gdi_draw(hdc, utf8, len, rc, flags);
    }
    HDC mem = g_bmrt->GetMemoryDC();
    DrawCtx ctx;
    ctx.color = GetTextColor(hdc);
    ctx.memdc = mem;
    ctx.override_from = ctx.override_to = 0;
    ctx.override_color = 0;

    /* bars (hit point bar over the title): render the range over its bar
       in the bar text color first and keep just the bar rectangle; the
       bitmap render target ignores GDI clipping, so this is composed with
       BitBlt rather than clipped */
    std::vector<RECT> bar_rects;
    std::vector<HBITMAP> bar_bmps;
    HDC bardc = NULL;
    for (k = 0; k < nspans; k++) {
        RECT brc;

        if (spans[k].bar_percent <= 0 || !l16[k])
            continue;
        BitBlt(mem, 0, 0, aw, ah, hdc, area.left, area.top, SRCCOPY);
        if (!fill_range_boxes(p, mem, area, s16[k], l16[k], spans[k].bar,
                              spans[k].bar_percent, &brc)
            || brc.right <= brc.left || brc.bottom <= brc.top)
            continue;
        ctx.override_from = (int) s16[k];
        ctx.override_to = (int) (s16[k] + l16[k]);
        ctx.override_color = spans[k].bar_text;
        p.layout->Draw(&ctx, &g_renderer, p.x - (float) area.left,
                       p.y - (float) area.top);
        ctx.override_from = ctx.override_to = 0;
        if (!bardc)
            bardc = CreateCompatibleDC(mem);
        HBITMAP bb = CreateCompatibleBitmap(mem, brc.right - brc.left,
                                            brc.bottom - brc.top);
        HGDIOBJ o = SelectObject(bardc, bb);
        BitBlt(bardc, 0, 0, brc.right - brc.left, brc.bottom - brc.top, mem,
               brc.left, brc.top, SRCCOPY);
        SelectObject(bardc, o);
        bar_rects.push_back(brc);
        bar_bmps.push_back(bb);
    }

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
    for (k = 0; k < nspans; k++)
        if (spans[k].opaque && l16[k])
            fill_range_boxes(p, mem, area, s16[k], l16[k], spans[k].bg, 0);
    p.layout->Draw(&ctx, &g_renderer, p.x - (float) area.left,
                   p.y - (float) area.top);
    for (size_t b = 0; b < bar_rects.size(); b++) {
        const RECT &brc = bar_rects[b];
        HGDIOBJ o = SelectObject(bardc, bar_bmps[b]);
        BitBlt(mem, brc.left, brc.top, brc.right - brc.left,
               brc.bottom - brc.top, bardc, 0, 0, SRCCOPY);
        SelectObject(bardc, o);
        DeleteObject(bar_bmps[b]);
    }
    if (bardc)
        DeleteDC(bardc);
    BitBlt(hdc, area.left, area.top, aw, ah, mem, 0, 0, SRCCOPY);
    p.layout->Release();
    return height;
}

extern "C" int
nhdw_DrawText(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags)
{
    return draw_text_spans(hdc, utf8, len, rc, flags, NULL, 0);
}

extern "C" int
nhdw_DrawSpans(HDC hdc, const char *utf8, int len, RECT *rc, UINT flags,
               const nhdw_span *spans, int nspans)
{
    return draw_text_spans(hdc, utf8, len, rc, flags, spans, nspans);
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
    if (!g_ok || g_force_gdi) {
        std::wstring w = to_wide(utf8, len);
        SIZE sz = { 0, 0 };
        GetTextExtentPoint32W(hdc, w.c_str(), (int) w.size(), &sz);
        if (visual_halign(flags, para_rtl(w, flags)) == DT_RIGHT)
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
