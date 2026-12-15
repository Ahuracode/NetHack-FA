/* NetHack-FA 5.0.0	mhrtl.c	UTF-8 / right-to-left glue for the GUI      */
/* Copyright (c) NetHack-FA contributors, 2026.                          */
/* NetHack may be freely redistributed.  See license for details.        */

/* See mhrtl.h.  Only compiled into NH_L10N builds. */

#include "winMS.h"
#include "mhrtl.h"
#include "mhfont.h"
#include "nhl10n.h"

#ifdef NH_L10N

/* ------------------------------------------------------------------ */
/* direction, fonts                                                   */

int
nhw_rtl(void)
{
    return nhl10n_rtl();
}

static void
add_dir(char *list, size_t sz, const char *dir, const char *sub)
{
    size_t n = strlen(list);

    if (!dir || !*dir)
        return;
    if (n && n + 1 < sz)
        list[n++] = ';', list[n] = '\0';
    (void) snprintf(list + n, sz - n, "%s%s%s", dir,
                    (dir[strlen(dir) - 1] == '\\' || dir[strlen(dir) - 1] == '/')
                        ? "" : "\\",
                    sub);
}

void
nhw_init_text_rendering(void)
{
    char dirs[4 * MAX_PATH + 64];
    WCHAR wexe[MAX_PATH];
    char *exe = NULL, *p;

    dirs[0] = '\0';
    if (GetModuleFileNameW(NULL, wexe, MAX_PATH) > 0) {
        exe = nhw_16to8(wexe);
        if (exe && (p = strrchr(exe, '\\')) != 0)
            *p = '\0';
    }
    add_dir(dirs, sizeof dirs, exe, "fonts");
    add_dir(dirs, sizeof dirs, gf.fqn_prefix[DATAPREFIX], "fonts");
    add_dir(dirs, sizeof dirs, gh.hackdir, "fonts");
    add_dir(dirs, sizeof dirs, exe, "");
    if (exe)
        free(exe);
    (void) nhdw_init(dirs);
}

const char *
nhw_default_face(int win_type)
{
    if (!nhw_rtl())
        return NULL;
    switch (win_type) {
    case NHW_MESSAGE:
    case NHW_MENU:
    case NHW_STATUS:
        return nhdw_ui_face();
    default:
        /* text windows keep upstream's fixed-pitch font so the English
           help tables stay aligned; Persian falls back to Vazirmatn */
        return NULL;
    }
}

/* ------------------------------------------------------------------ */
/* drawing                                                            */

UINT
nhw_dt_flags(UINT flags)
{
    if (nhw_rtl()) {
        if (!(flags & DT_CENTER)) {
            if (flags & DT_RIGHT)
                flags &= ~DT_RIGHT; /* -> DT_LEFT (0) */
            else
                flags |= DT_RIGHT;
        }
        flags |= DT_RTLREADING;
    } else if (!(flags & (DT_CENTER | DT_RIGHT))) {
        flags |= NHDW_NATURAL;
    }
    return flags;
}

int
nhw_DrawTextU8(HDC hdc, const char *s, int len, RECT *rc, UINT flags)
{
    if (!s)
        return 0;
    if (len < 0)
        len = (int) strlen(s);
    return nhdw_DrawText(hdc, s, len, rc, nhw_dt_flags(flags));
}

BOOL
nhw_GetTextExtentU8(HDC hdc, const char *s, int len, SIZE *sz)
{
    if (len < 0)
        len = (int) strlen(s);
    return nhdw_text_extent(hdc, s, len, sz);
}

void
nhw_mirror_rect(RECT *r, LONG left, LONG right)
{
    LONG l, rr;

    if (!nhw_rtl())
        return;
    l = left + (right - r->right);
    rr = left + (right - r->left);
    r->left = l;
    r->right = rr;
}

/* ------------------------------------------------------------------ */
/* conversions                                                        */

WCHAR *
nhw_u8to16(const char *s)
{
    int n;
    WCHAR *w;
    UINT cp = CP_UTF8;
    DWORD fl = MB_ERR_INVALID_CHARS;

    if (!s)
        s = "";
    n = MultiByteToWideChar(cp, fl, s, -1, NULL, 0);
    if (n <= 0) {
        /* not UTF-8: legacy 8-bit text (symbol sets) */
        cp = SYMHANDLING(H_IBM) ? GetOEMCP() : CP_ACP;
        fl = 0;
        n = MultiByteToWideChar(cp, fl, s, -1, NULL, 0);
    }
    if (n <= 0)
        n = 1;
    w = (WCHAR *) malloc(n * sizeof(WCHAR));
    if (!w)
        return NULL;
    w[0] = 0;
    (void) MultiByteToWideChar(cp, fl, s, -1, w, n);
    return w;
}

char *
nhw_16to8(const WCHAR *w)
{
    int n;
    char *s;

    if (!w)
        w = L"";
    n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0)
        n = 1;
    s = (char *) malloc(n);
    if (!s)
        return NULL;
    s[0] = '\0';
    (void) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

BOOL
nhw_SetWindowTextU8(HWND hwnd, const char *s)
{
    WCHAR *w = nhw_u8to16(s);
    BOOL ok;

    if (!w)
        return FALSE;
    if (IsWindowUnicode(hwnd))
        ok = SetWindowTextW(hwnd, w);
    else
        /* ANSI window: SetWindowTextW would be thunked through the ANSI
           code page; set the (Unicode) caption directly */
        ok = (BOOL) DefWindowProcW(hwnd, WM_SETTEXT, 0, (LPARAM) w);
    free(w);
    return ok;
}

int
nhw_GetWindowTextU8(HWND hwnd, char *buf, int bufsz)
{
    int n = GetWindowTextLengthW(hwnd);
    WCHAR *w;
    char *s;

    if (!buf || bufsz <= 0)
        return 0;
    buf[0] = '\0';
    w = (WCHAR *) malloc((n + 1) * sizeof(WCHAR));
    if (!w)
        return 0;
    w[0] = 0;
    GetWindowTextW(hwnd, w, n + 1);
    s = nhw_16to8(w);
    free(w);
    if (!s)
        return 0;
    (void) strncpy(buf, s, bufsz - 1);
    buf[bufsz - 1] = '\0';
    free(s);
    return (int) nhl10n_utf8_trim_partial(buf);
}

int
nhw_MessageBoxU8(HWND hwnd, const char *text, const char *title, UINT type)
{
    WCHAR *wt = nhw_u8to16(text), *wc = nhw_u8to16(title);
    int r;

    if (nhw_rtl())
        type |= MB_RTLREADING | MB_RIGHT;
    r = MessageBoxW(hwnd, wt ? wt : L"", wc ? wc : L"NetHack", type);
    free(wt);
    free(wc);
    return r;
}

void
nhw_utf8_fix_end(char *s)
{
    (void) nhl10n_utf8_trim_partial(s);
}

/* ------------------------------------------------------------------ */
/* keyboard                                                           */

/* US layout, by set-1 scan code: unshifted, shifted */
static const struct {
    unsigned char sc;
    char n, s;
} us_keys[] = {
    { 0x02, '1', '!' },  { 0x03, '2', '@' },  { 0x04, '3', '#' },
    { 0x05, '4', '$' },  { 0x06, '5', '%' },  { 0x07, '6', '^' },
    { 0x08, '7', '&' },  { 0x09, '8', '*' },  { 0x0A, '9', '(' },
    { 0x0B, '0', ')' },  { 0x0C, '-', '_' },  { 0x0D, '=', '+' },
    { 0x10, 'q', 'Q' },  { 0x11, 'w', 'W' },  { 0x12, 'e', 'E' },
    { 0x13, 'r', 'R' },  { 0x14, 't', 'T' },  { 0x15, 'y', 'Y' },
    { 0x16, 'u', 'U' },  { 0x17, 'i', 'I' },  { 0x18, 'o', 'O' },
    { 0x19, 'p', 'P' },  { 0x1A, '[', '{' },  { 0x1B, ']', '}' },
    { 0x1E, 'a', 'A' },  { 0x1F, 's', 'S' },  { 0x20, 'd', 'D' },
    { 0x21, 'f', 'F' },  { 0x22, 'g', 'G' },  { 0x23, 'h', 'H' },
    { 0x24, 'j', 'J' },  { 0x25, 'k', 'K' },  { 0x26, 'l', 'L' },
    { 0x27, ';', ':' },  { 0x28, '\'', '"' }, { 0x29, '`', '~' },
    { 0x2B, '\\', '|' }, { 0x2C, 'z', 'Z' },  { 0x2D, 'x', 'X' },
    { 0x2E, 'c', 'C' },  { 0x2F, 'v', 'V' },  { 0x30, 'b', 'B' },
    { 0x31, 'n', 'N' },  { 0x32, 'm', 'M' },  { 0x33, ',', '<' },
    { 0x34, '.', '>' },  { 0x35, '/', '?' },  { 0x56, '\\', '|' },
};

/* character the active layout produces for this key, without changing
   the dead-key state; 0 if none */
static WCHAR
layout_char(UINT vk, UINT sc, const BYTE *state)
{
    WCHAR wb[8];
    int n;
    HKL hkl = GetKeyboardLayout(0);

    if (!vk)
        vk = MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK, hkl);
    n = ToUnicodeEx(vk, sc, state, wb, SIZE(wb), 0x4, hkl);
    return (n == 1) ? wb[0] : 0;
}

/* US-layout character for scan code sc with the given modifier state */
static int
us_char(UINT sc, BOOL extended, const BYTE *state)
{
    int i;
    BOOL shift = (state[VK_SHIFT] & 0x80) != 0;
    BOOL ctrl = (state[VK_CONTROL] & 0x80) != 0;
    BOOL alt = (state[VK_MENU] & 0x80) != 0;
    BOOL caps = (state[VK_CAPITAL] & 0x01) != 0;
    char c;

    if (extended)
        return -1;
    for (i = 0; i < SIZE(us_keys); i++) {
        if (us_keys[i].sc != sc)
            continue;
        c = shift ? us_keys[i].s : us_keys[i].n;
        if (caps && us_keys[i].n >= 'a' && us_keys[i].n <= 'z')
            c = shift ? us_keys[i].n : us_keys[i].s;
        if (ctrl && !alt) {
            if (c >= 'a' && c <= 'z')
                return c & 0x1f;
            if (c >= 'A' && c <= 'Z')
                return c & 0x1f;
            if (c == '[' || c == '\\' || c == ']')
                return c & 0x1f;
            return -1;
        }
        return (unsigned char) c;
    }
    return -1;
}

/* WM_KEYDOWN in the main window.  Returns 1 and the command character in
   *out when the active keyboard layout produces a non-ASCII character
   for this key (e.g. Persian): the key is then read as on a US keyboard,
   so command keys keep their Latin bindings.  Returns 0 when the layout
   produces ASCII (upstream behavior is kept) or the key is not mapped. */
int
nhw_kbd_command_key(WPARAM vk, LPARAM lParam, const BYTE *kbd_state,
                    WORD *out)
{
    UINT sc = (UINT) ((lParam >> 16) & 0xFF);
    BOOL ext = (lParam & (1L << 24)) != 0;
    BYTE plain[256];
    WCHAR wc;
    int c;

    /* what does the key give without Ctrl/Alt (Ctrl+letter gives a
       control code in every layout)? */
    memcpy(plain, kbd_state, sizeof plain);
    plain[VK_CONTROL] = plain[VK_LCONTROL] = plain[VK_RCONTROL] = 0;
    plain[VK_MENU] = plain[VK_LMENU] = plain[VK_RMENU] = 0;
    wc = layout_char((UINT) vk, sc, plain);
    if (wc < 0x80)
        return 0; /* Latin layout or not a character key */
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        *out = (WORD) ('0' + (vk - VK_NUMPAD0));
        return 1;
    }
    if (vk == VK_MULTIPLY) {
        *out = '*';
        return 1;
    }
    if (vk == VK_DIVIDE) {
        *out = '/';
        return 1;
    }
    c = us_char(sc, ext, kbd_state);
    if (c < 0)
        return 0;
    *out = (WORD) c;
    return 1;
}

/* WM_CHAR / WM_SYSCHAR in menus and text windows: replace a character
   typed on a non-Latin layout by the US-layout character of the same key
   (menu accelerators and window commands are Latin).  Text entry
   (getlin edit controls) does not use this. */
WPARAM
nhw_kbd_fix_char(WPARAM ch, LPARAM lParam)
{
    UINT sc = (UINT) ((lParam >> 16) & 0xFF);
    BOOL ext = (lParam & (1L << 24)) != 0;
    BYTE state[256];
    WCHAR wc;
    int c;

    if (!sc || ch < 0x20)
        return ch;
    if (!GetKeyboardState(state))
        return ch;
    state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = 0;
    state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = 0;
    wc = layout_char(0, sc, state);
    if (wc < 0x80)
        return ch;
    c = us_char(sc, ext, state);
    return (c < 0) ? ch : (WPARAM) c;
}

int nhw_text_entry = 0;

int
nhw_kbd_text_input(WPARAM vk, LPARAM lParam, const BYTE *kbd_state,
                   char *out, int outsz)
{
    WCHAR wb[8];
    int n, i, ascii = 1;
    UINT sc = (UINT) ((lParam >> 16) & 0xFF);

    n = ToUnicodeEx((UINT) vk, sc, kbd_state, wb, SIZE(wb) - 1, 0,
                    GetKeyboardLayout(0));
    if (n < 0)
        return 0; /* dead key stored for the next key */
    if (n == 0)
        return -1;
    for (i = 0; i < n; i++)
        if (wb[i] >= 0x80)
            ascii = 0;
    if (ascii) {
        /* same as upstream's ToAscii() result */
        if (n > outsz)
            n = outsz;
        for (i = 0; i < n; i++)
            out[i] = (char) wb[i];
        return n;
    }
    wb[n] = 0;
    n = WideCharToMultiByte(CP_UTF8, 0, wb, n, out, outsz, NULL, NULL);
    return n > 0 ? n : -1;
}

/* ------------------------------------------------------------------ */
/* read-only text view (replaces the EDIT control of text windows)     */

#define TV_CLASS "NHFATextView"

typedef struct {
    char **lines;   /* UTF-8, no line terminators */
    int *heights;   /* wrapped height of each line, 0 = not measured */
    int nlines;
    int top;        /* first visible line */
    HFONT font;
    int line_h;
} textview_t;

static void
tv_free_lines(textview_t *tv)
{
    int i;

    for (i = 0; i < tv->nlines; i++)
        free(tv->lines[i]);
    free(tv->lines);
    free(tv->heights);
    tv->lines = NULL;
    tv->heights = NULL;
    tv->nlines = 0;
}

static void
tv_set_text(textview_t *tv, const char *s)
{
    const char *p, *e;
    int n = 0, cap = 64;

    tv_free_lines(tv);
    if (!s)
        return;
    tv->lines = (char **) malloc(cap * sizeof(char *));
    if (!tv->lines)
        return;
    for (p = s; *p;) {
        size_t l;

        e = p;
        while (*e && *e != '\n' && *e != '\r')
            e++;
        l = (size_t) (e - p);
        if (n == cap) {
            char **nl = (char **) realloc(tv->lines, 2 * cap * sizeof(char *));
            if (!nl)
                break;
            tv->lines = nl;
            cap *= 2;
        }
        tv->lines[n] = (char *) malloc(l + 1);
        if (!tv->lines[n])
            break;
        memcpy(tv->lines[n], p, l);
        tv->lines[n][l] = '\0';
        n++;
        if (*e == '\r' && e[1] == '\n')
            e++;
        p = *e ? e + 1 : e;
    }
    tv->nlines = n;
    tv->heights = (int *) calloc(n ? n : 1, sizeof(int));
    if (tv->top > n - 1)
        tv->top = max(0, n - 1);
}

static HDC
tv_dc(HWND hwnd, textview_t *tv, HGDIOBJ *saved)
{
    HDC hdc = GetDC(hwnd);

    *saved = SelectObject(hdc, tv->font ? tv->font
                                        : GetStockObject(DEFAULT_GUI_FONT));
    return hdc;
}

static int
tv_line_height(HWND hwnd, textview_t *tv, HDC hdc, int i, int width)
{
    RECT r;

    if (tv->heights[i] > 0)
        return tv->heights[i];
    SetRect(&r, 0, 0, max(width, 1), 0);
    if (!*tv->lines[i]) {
        tv->heights[i] = tv->line_h;
    } else {
        nhdw_DrawText(hdc, tv->lines[i], -1, &r,
                      DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX
                          | DT_EXPANDTABS);
        tv->heights[i] = max(r.bottom - r.top, tv->line_h);
    }
    nhUse(hwnd);
    return tv->heights[i];
}

#define TV_MARGIN 4

/* number of lines that fit from line 'from' */
static int
tv_page(HWND hwnd, textview_t *tv, int from)
{
    RECT cr;
    HGDIOBJ saved;
    HDC hdc;
    int i, y = 0, n = 0, w;

    GetClientRect(hwnd, &cr);
    w = cr.right - cr.left - 2 * TV_MARGIN;
    hdc = tv_dc(hwnd, tv, &saved);
    for (i = from; i < tv->nlines; i++) {
        y += tv_line_height(hwnd, tv, hdc, i, w);
        if (y > cr.bottom - cr.top)
            break;
        n++;
    }
    SelectObject(hdc, saved);
    ReleaseDC(hwnd, hdc);
    return max(n, 1);
}

static void
tv_update_scroll(HWND hwnd, textview_t *tv)
{
    SCROLLINFO si;

    ZeroMemory(&si, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = max(tv->nlines - 1, 0);
    si.nPage = (UINT) tv_page(hwnd, tv, tv->top);
    si.nPos = tv->top;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
}

static void
tv_scroll(HWND hwnd, textview_t *tv, int code, int thumb)
{
    int page = tv_page(hwnd, tv, tv->top);
    int top = tv->top;

    switch (code) {
    case SB_LINEUP:
        top--;
        break;
    case SB_LINEDOWN:
        top++;
        break;
    case SB_PAGEUP:
        top -= page;
        break;
    case SB_PAGEDOWN:
        top += page;
        break;
    case SB_TOP:
        top = 0;
        break;
    case SB_BOTTOM:
        top = tv->nlines;
        break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION:
        top = thumb;
        break;
    default:
        return;
    }
    /* do not scroll past the point where the last page is full */
    {
        int lastTop = tv->nlines - 1, k;

        for (k = tv->nlines - 1; k >= 0; k--) {
            if (tv_page(hwnd, tv, k) < tv->nlines - k)
                break;
            lastTop = k;
        }
        if (top > lastTop)
            top = lastTop;
    }
    if (top < 0)
        top = 0;
    if (top != tv->top) {
        tv->top = top;
        InvalidateRect(hwnd, NULL, TRUE);
    }
    tv_update_scroll(hwnd, tv);
}

static void
tv_paint(HWND hwnd, textview_t *tv)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT cr, r;
    HBRUSH bg;
    HGDIOBJ saved;
    int i, y, w;

    GetClientRect(hwnd, &cr);
    SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
    SetBkColor(hdc, GetSysColor(COLOR_WINDOW));
    /* the parent dialog picks colors as for its read-only edit control */
    bg = (HBRUSH) SendMessage(GetParent(hwnd), WM_CTLCOLORSTATIC,
                              (WPARAM) hdc, (LPARAM) hwnd);
    if (!bg)
        bg = GetSysColorBrush(COLOR_WINDOW);
    FillRect(hdc, &ps.rcPaint, bg);
    SetBkMode(hdc, TRANSPARENT);
    saved = SelectObject(hdc, tv->font ? tv->font
                                       : GetStockObject(DEFAULT_GUI_FONT));
    w = cr.right - cr.left - 2 * TV_MARGIN;
    y = cr.top;
    for (i = tv->top; i < tv->nlines && y < cr.bottom; i++) {
        int h = tv_line_height(hwnd, tv, hdc, i, w);

        SetRect(&r, cr.left + TV_MARGIN, y, cr.right - TV_MARGIN, y + h);
        if (r.bottom >= ps.rcPaint.top && *tv->lines[i]) {
            /* each line is its own paragraph: its first strong letter
               decides direction and alignment (English help stays
               left-aligned in a Persian interface, Persian lines are
               right-aligned); neutral lines follow the interface */
            nhdw_DrawText(hdc, tv->lines[i], -1, &r,
                          DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS
                              | NHDW_NATURAL
                              | (nhw_rtl() ? DT_RTLREADING : 0));
        }
        y += h;
    }
    SelectObject(hdc, saved);
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK
tv_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    textview_t *tv = (textview_t *) GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg) {
    case WM_NCCREATE:
        tv = (textview_t *) calloc(1, sizeof(textview_t));
        if (!tv)
            return FALSE;
        tv->line_h = 16;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR) tv);
        break;
    case WM_NCDESTROY:
        if (tv) {
            tv_free_lines(tv);
            free(tv);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
        }
        break;
    case WM_SETTEXT:
        if (tv) {
            /* ANSI window class: lParam is the game's UTF-8 text */
            tv_set_text(tv, (const char *) lParam);
            tv_update_scroll(hwnd, tv);
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return TRUE;
    case WM_GETTEXTLENGTH:
    case WM_GETTEXT:
        return 0;
    case WM_SETFONT:
        if (tv) {
            TEXTMETRIC tm;
            HDC hdc = GetDC(hwnd);
            HGDIOBJ o = SelectObject(hdc, (HFONT) wParam);

            GetTextMetrics(hdc, &tm);
            SelectObject(hdc, o);
            ReleaseDC(hwnd, hdc);
            tv->font = (HFONT) wParam;
            tv->line_h = tm.tmHeight + tm.tmExternalLeading;
            if (tv->heights)
                ZeroMemory(tv->heights, max(tv->nlines, 1) * sizeof(int));
            if (LOWORD(lParam))
                InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;
    case WM_GETFONT:
        return (LRESULT) (tv ? tv->font : NULL);
    case WM_SIZE:
        if (tv && tv->heights) {
            ZeroMemory(tv->heights, max(tv->nlines, 1) * sizeof(int));
            tv_update_scroll(hwnd, tv);
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1; /* WM_PAINT fills the background */
    case WM_PAINT:
        if (tv) {
            tv_paint(hwnd, tv);
            return 0;
        }
        break;
    case EM_SCROLL:
        if (tv)
            tv_scroll(hwnd, tv, (int) wParam, 0);
        return 0;
    case EM_FMTLINES:
    case EM_SETSEL:
        return 0;
    case WM_VSCROLL:
        if (tv)
            tv_scroll(hwnd, tv, LOWORD(wParam), HIWORD(wParam));
        return 0;
    case WM_MOUSEWHEEL:
        if (tv) {
            int k, d = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;

            for (k = 0; k < 3 * abs(d); k++)
                tv_scroll(hwnd, tv, d > 0 ? SB_LINEUP : SB_LINEDOWN, 0);
        }
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

HWND
nhw_replace_with_textview(HWND dlg, int id)
{
    static BOOL registered = FALSE;
    HWND old = GetDlgItem(dlg, id), tv;
    RECT r;
    DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL;

    if (!registered) {
        WNDCLASSA wc;

        ZeroMemory(&wc, sizeof wc);
        wc.lpfnWndProc = tv_proc;
        wc.hInstance = GetNHApp()->hApp;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = TV_CLASS;
        if (!RegisterClassA(&wc))
            return old;
        registered = TRUE;
    }
    if (!old)
        return NULL;
    GetWindowRect(old, &r);
    MapWindowPoints(HWND_DESKTOP, dlg, (LPPOINT) &r, 2);
    if (!(GetWindowLong(old, GWL_STYLE) & WS_VISIBLE))
        style &= ~WS_VISIBLE;
    tv = CreateWindowExA(0, TV_CLASS, "", style, r.left, r.top,
                         r.right - r.left, r.bottom - r.top, dlg,
                         (HMENU) (INT_PTR) id, GetNHApp()->hApp, NULL);
    if (!tv)
        return old;
    SetWindowPos(tv, old, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    DestroyWindow(old);
    return tv;
}

/* ------------------------------------------------------------------ */
/* dialogs                                                            */

INT_PTR
nhw_DialogBoxParamU(HINSTANCE inst, LPCSTR tmpl, HWND parent, DLGPROC proc,
                    LPARAM param)
{
    HRSRC res = FindResourceA(inst, tmpl, (LPCSTR) RT_DIALOG);
    HGLOBAL h = res ? LoadResource(inst, res) : NULL;
    const void *src = h ? LockResource(h) : NULL;
    DWORD sz = res ? SizeofResource(inst, res) : 0;
    INT_PTR ret;
    void *copy;

    if (!src || !sz)
        return DialogBoxParamW(inst, (LPCWSTR) tmpl, parent, proc, param);
    copy = malloc(sz);
    if (!copy)
        return -1;
    memcpy(copy, src, sz);
    if (nhw_rtl()) {
        /* DLGTEMPLATEEX starts with dlgVer=1, signature=0xFFFF */
        WORD *wp = (WORD *) copy;

        if (wp[0] == 1 && wp[1] == 0xFFFF)
            ((DWORD *) copy)[2] |= WS_EX_LAYOUTRTL; /* exStyle */
        else
            ((DLGTEMPLATE *) copy)->dwExtendedStyle |= WS_EX_LAYOUTRTL;
    }
    ret = DialogBoxIndirectParamW(inst, (LPCDLGTEMPLATEW) copy, parent, proc,
                                  param);
    free(copy);
    return ret;
}

#else /* !NH_L10N */

typedef int mhrtl_unused_t;

#endif /* NH_L10N */
