/* NetHack-FA 5.0.0	mhselftest.c	automated RTL rendering test       */
/* Copyright (c) NetHack-FA contributors, 2026.                          */
/* NetHack may be freely redistributed.  See license for details.        */

/*
 * Only in NH_L10N builds, and only when the environment variable
 * NETHACKW_RTL_SELFTEST names an existing directory.  When the game first
 * waits for a command, this drives the real window-port code paths with
 * strings from the loaded catalog (normally tools/l10n/testdata/rtl-fa.po):
 *
 *   01-messages   message window: welcome line (real game text), mixed
 *                 Persian/Latin/number lines, isolated keys and a path,
 *                 a ZWNJ word, an over-long message cut by vpline()
 *   02-menu       PICK_ONE menu: header, prompt, items with letters
 *   03-text       text window: Persian, English and mixed lines
 *   04-yn         yn_function prompt with the isolated "[ynq] (n)"
 *   05-getlin     inline getlin with Persian typed text (UTF-8 key bytes)
 *   06-getlin-dlg getlin popup dialog (Unicode edit, mirrored dialog)
 *   07-spans      status-line spans (color, bold, underline, background,
 *                 hit point bar) measured with DirectWrite and with GDI
 *
 * Each step is captured while the game blocks in that window: a thread
 * timer fires inside the window's modal message loop, saves the window
 * (PrintWindow) and the screen area as 24-bit BMP files, then dismisses
 * the window the way a player would.  Keyboard handling under the Persian
 * layout (00000429) is exercised through the real WM_KEYDOWN path and
 * written to selftest.txt with the renderer status.  Then the game exits.
 */

#include "winMS.h"
#include "mhrtl.h"
#include "mhinput.h"
#include "mhmsg.h"
#include "resource.h"
#include "nhl10n.h"

#ifdef NH_L10N

static char st_dir[MAX_PATH];
static FILE *st_log;
static int st_step_done;
static const char *st_shot_name;
static int st_action; /* what the timer does after the capture */

enum { ACT_NONE, ACT_ESC_MENU, ACT_OK_TEXT, ACT_KEY_N, ACT_TYPE_NAME,
       ACT_DLG_TEXT };

static void
st_logf(const char *fmt, ...)
{
    va_list ap;

    if (!st_log)
        return;
    va_start(ap, fmt);
    vfprintf(st_log, fmt, ap);
    va_end(ap);
    fputc('\n', st_log);
    fflush(st_log);
}

static void
save_bmp(HBITMAP bmp, HDC dc, int w, int h, const char *name)
{
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER bf;
    int stride = ((w * 3 + 3) & ~3);
    DWORD sz = (DWORD) stride * h;
    unsigned char *bits = (unsigned char *) malloc(sz);
    char path[MAX_PATH + 64];
    FILE *f;

    if (!bits)
        return;
    ZeroMemory(&bi, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = w;
    bi.biHeight = h;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    bi.biCompression = BI_RGB;
    if (!GetDIBits(dc, bmp, 0, h, bits, (BITMAPINFO *) &bi, DIB_RGB_COLORS)) {
        free(bits);
        return;
    }
    Snprintf(path, sizeof path, "%s\\%s.bmp", st_dir, name);
    f = fopen(path, "wb");
    if (f) {
        ZeroMemory(&bf, sizeof bf);
        bf.bfType = 0x4D42;
        bf.bfOffBits = sizeof bf + sizeof bi;
        bf.bfSize = bf.bfOffBits + sz;
        fwrite(&bf, sizeof bf, 1, f);
        fwrite(&bi, sizeof bi, 1, f);
        fwrite(bits, 1, sz, f);
        fclose(f);
        st_logf("shot %s (%dx%d)", name, w, h);
    }
    free(bits);
}

/* capture the main window: PrintWindow (works off-screen) and the
   screen area it covers (includes popup dialogs on top of it) */
static void
take_shot(const char *name)
{
    HWND hw = GetNHApp()->hMainWnd;
    RECT r;
    HDC sdc, mdc;
    HBITMAP bmp, old;
    int w, h;
    char n2[64];

    RedrawWindow(hw, NULL, NULL,
                 RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    GdiFlush();
    GetWindowRect(hw, &r);
    w = r.right - r.left;
    h = r.bottom - r.top;
    if (w <= 0 || h <= 0)
        return;
    sdc = GetDC(NULL);
    mdc = CreateCompatibleDC(sdc);
    bmp = CreateCompatibleBitmap(sdc, w, h);
    old = SelectObject(mdc, bmp);
    if (PrintWindow(hw, mdc, 2 /* PW_RENDERFULLCONTENT */)) {
        SelectObject(mdc, old);
        Snprintf(n2, sizeof n2, "%s-window", name);
        save_bmp(bmp, mdc, w, h, n2);
        old = SelectObject(mdc, bmp);
    }
    BitBlt(mdc, 0, 0, w, h, sdc, r.left, r.top, SRCCOPY | CAPTUREBLT);
    SelectObject(mdc, old);
    Snprintf(n2, sizeof n2, "%s-screen", name);
    save_bmp(bmp, mdc, w, h, n2);
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
}

static void
push_key(int c)
{
    NHEVENT_KBD(c & 0xFF);
}

static void
push_utf8(const char *s)
{
    while (*s)
        push_key((unsigned char) *s++);
}

static void CALLBACK
st_timer(HWND hw, UINT msg, UINT_PTR id, DWORD t)
{
    HWND pop = GetNHApp()->hPopupWnd;
    HWND dlg;

    nhUse(hw), nhUse(msg), nhUse(t);
    KillTimer(NULL, id);
    if (st_action == ACT_TYPE_NAME) {
        /* type a Persian name (as the Persian layout would deliver it)
           and capture it before pressing Enter */
        push_utf8("\xD8\xB4\xD9\x85\xD8\xB4\xDB\x8C\xD8\xB1 "
                  "\xD9\x85\xD9\x86"); /* شمشیر من */
        st_action = ACT_NONE;
        SetTimer(NULL, 0, 700, st_timer);
        st_shot_name = "05-getlin";
        st_step_done = -1; /* next timer: shot + Enter */
        return;
    }
    if (st_step_done == -1) {
        take_shot(st_shot_name);
        push_key('\r');
        st_step_done = 1;
        return;
    }
    if (st_action == ACT_DLG_TEXT) {
        dlg = GetActiveWindow();
        if (dlg && dlg != GetNHApp()->hMainWnd) {
            SetDlgItemTextW(dlg, IDC_GETLIN_EDIT,
                            L"\x0634\x0645\x0634\x06CC\x0631 "
                            L"\x0646\x0627\x0645\x200C\x062F\x0627\x0631");
            UpdateWindow(dlg);
        }
        take_shot(st_shot_name);
        if (dlg && dlg != GetNHApp()->hMainWnd)
            PostMessage(dlg, WM_COMMAND, MAKEWPARAM(IDOK, 0), 0);
        st_step_done = 1;
        return;
    }
    take_shot(st_shot_name);
    switch (st_action) {
    case ACT_ESC_MENU:
    case ACT_OK_TEXT:
        if (pop)
            PostMessage(pop, WM_COMMAND,
                        MAKEWPARAM(st_action == ACT_ESC_MENU ? IDCANCEL
                                                             : IDOK, 0),
                        0);
        break;
    case ACT_KEY_N:
        push_key('n');
        break;
    default:
        break;
    }
    st_step_done = 1;
}

static void
arm(const char *shot, int action, UINT ms)
{
    st_shot_name = shot;
    st_action = action;
    st_step_done = 0;
    SetTimer(NULL, 0, ms, st_timer);
}

/* let pending paints happen, then capture without blocking */
static void
settle_and_shoot(const char *shot)
{
    DWORD until = GetTickCount() + 800;
    MSG m;

    while (GetTickCount() < until) {
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
        Sleep(20);
    }
    take_shot(shot);
}

static const char *
T(const char *s)
{
    return nhl10n_gettext(s);
}

/* keyboard: Persian layout through the real main-window path */
static void
keyboard_test(void)
{
    static const struct {
        UINT sc;
        char expect;
    } keys[] = { { 0x17, 'i' }, { 0x23, 'h' }, { 0x1F, 's' },
                 { 0x34, '.' }, { 0x35, '/' }, { 0x10, 'q' } };
    HKL old = GetKeyboardLayout(0), fa;
    HWND hw = GetNHApp()->hMainWnd;
    int i, ok = 0, n = 0;
    MSG m;

    fa = LoadKeyboardLayoutW(L"00000429", KLF_NOTELLSHELL);
    if (!fa || !ActivateKeyboardLayout(fa, 0)) {
        st_logf("keyboard: Persian layout 00000429 not available (%lu)",
                GetLastError());
        return;
    }
    st_logf("keyboard: active layout %p (Persian requested), was %p",
            (void *) GetKeyboardLayout(0), (void *) old);
    for (i = 0; i < SIZE(keys); i++) {
        UINT vk = MapVirtualKeyExW(keys[i].sc, MAPVK_VSC_TO_VK, fa);
        BYTE st[256];
        WCHAR wb[4] = { 0 };
        int r, got = -1;

        ZeroMemory(st, sizeof st);
        r = ToUnicodeEx(vk, keys[i].sc, st, wb, 3, 0x4, fa);
        while (mswin_have_input())
            (void) mswin_nhgetch();
        SendMessage(hw, WM_KEYDOWN, vk, (LPARAM) (1 | (keys[i].sc << 16)));
        while (PeekMessage(&m, NULL, WM_CHAR, WM_CHAR, PM_REMOVE))
            ;
        if (mswin_have_input())
            got = mswin_nhgetch();
        n++;
        if (got == keys[i].expect)
            ok++;
        st_logf("keyboard: scan 0x%02X vk 0x%02X: layout types U+%04X "
                "(%d), command key -> '%c' (0x%02X) expected '%c' %s",
                keys[i].sc, vk, (unsigned) wb[0], r,
                (got > 32 && got < 127) ? got : '?', got & 0xFF,
                keys[i].expect, got == keys[i].expect ? "PASS" : "FAIL");
    }
    /* text entry keeps Persian: scan 0x1E is "ش" (U+0634) */
    {
        UINT vk = MapVirtualKeyExW(0x1E, MAPVK_VSC_TO_VK, fa);
        int b1 = -1, b2 = -1;

        while (mswin_have_input())
            (void) mswin_nhgetch();
        nhw_text_entry = 1;
        SendMessage(hw, WM_KEYDOWN, vk, (LPARAM) (1 | (0x1E << 16)));
        nhw_text_entry = 0;
        if (mswin_have_input())
            b1 = mswin_nhgetch() & 0xFF;
        if (mswin_have_input())
            b2 = mswin_nhgetch() & 0xFF;
        n++;
        if (b1 == 0xD8 && b2 == 0xB4)
            ok++;
        st_logf("keyboard: text entry scan 0x1E -> bytes %02X %02X "
                "(expected D8 B4 = U+0634) %s", b1 & 0xFF, b2 & 0xFF,
                (b1 == 0xD8 && b2 == 0xB4) ? "PASS" : "FAIL");
    }
    ActivateKeyboardLayout(old, 0);
    if (fa != old)
        UnloadKeyboardLayout(fa);
    st_logf("keyboard: %d/%d PASS", ok, n);
}

/* 07: status-line spans (nhdw_DrawSpans) under each renderer: colors,
   bold, underline, opaque background and the hit point bar are measured
   in an off-screen bitmap.  Round 2 (2026-12-16): the GDI path (no
   DirectWrite) dropped every span attribute. */
static int
spans_draw_count(int gdi, int bold, int *red, int *blue, int *green,
                 int *uline, const char *shot)
{
    static const char txt[] = "\xD9\x82\xD8\xAF\xD8\xB1\xD8\xAA:18 " /* قدرت */
                              "\xD8\xAC\xD8\xA7\xD9\x86:16(16) "     /* جان */
                              "\xD8\xB2\xD8\xB1\xD9\x87:6";          /* زره */
    const int W = 420, H = 40;
    nhdw_span sp[3];
    BITMAPINFO bi;
    void *bits = NULL;
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bmp;
    HGDIOBJ ob, of;
    HFONT fnt;
    RECT rc = { 4, 4, 416, 36 }, all = { 0, 0, 420, 40 };
    int x, y, run, a, b, c, d;
    const char *p2;

    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits) {
        DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return 0;
    }
    ob = SelectObject(dc, bmp);
    fnt = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                      ANTIALIASED_QUALITY, 0, L"Tahoma");
    of = SelectObject(dc, fnt);
    FillRect(dc, &all, (HBRUSH) GetStockObject(WHITE_BRUSH));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    ZeroMemory(sp, sizeof sp);
    /* byte ranges of the three fields */
    p2 = strchr(txt, ' ');
    a = (int) (p2 - txt);
    b = a + 1;
    p2 = strchr(txt + b, ' ');
    c = (int) (p2 - txt);
    d = c + 1;
    sp[0].start = 0, sp[0].len = a;
    sp[0].fg = RGB(220, 0, 0), sp[0].bold = bold;
    sp[1].start = b, sp[1].len = c - b;
    sp[1].fg = RGB(0, 0, 0), sp[1].bar_percent = 50;
    sp[1].bar = RGB(0, 0, 230), sp[1].bar_text = RGB(255, 255, 255);
    sp[2].start = d, sp[2].len = (int) strlen(txt) - d;
    sp[2].fg = RGB(255, 255, 255), sp[2].bg = RGB(0, 150, 0);
    sp[2].opaque = 1, sp[2].underline = 1;
    nhdw_force_gdi(gdi);
    nhdw_DrawSpans(dc, txt, -1, &rc,
                   DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_RTLREADING
                       | NHDW_NATURAL,
                   sp, 3);
    nhdw_force_gdi(0);
    GdiFlush();
    *red = *blue = *green = *uline = 0;
    for (y = 0; y < H; y++) {
        const unsigned char *row = (const unsigned char *) bits + y * W * 4;

        run = 0;
        for (x = 0; x < W; x++) {
            int B = row[x * 4], G = row[x * 4 + 1], R = row[x * 4 + 2];

            if (R > 150 && G < 100 && B < 100)
                (*red)++;
            if (B > 150 && R < 90 && G < 90)
                (*blue)++;
            if (G > 100 && R < 70 && B < 70)
                (*green)++;
            /* underline: a white run inside the green box */
            if (R > 200 && G > 200 && B > 200 && x > 0
                && row[(x - 1) * 4 + 1] > 100 && row[(x - 1) * 4 + 2] < 70)
                run = 1;
            else if (run && R > 200 && G > 200 && B > 200)
                run++;
            else {
                if (run >= 12)
                    (*uline)++;
                run = 0;
            }
        }
    }
    if (shot) {
        SelectObject(dc, ob);
        save_bmp(bmp, dc, W, H, shot);
        ob = SelectObject(dc, bmp);
    }
    SelectObject(dc, of);
    DeleteObject(fnt);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return 1;
}

static void
spans_test(void)
{
    int m;

    for (m = 0; m < 2; m++) {
        int gdi = (m == 0), r = 0, bl = 0, g = 0, u = 0, r0 = 0, x1, x2, x3,
            ok;

        if (!gdi && !nhdw_available())
            continue;
        if (!spans_draw_count(gdi, 1, &r, &bl, &g, &u,
                              gdi ? "07-spans-gdi" : "07-spans-dwrite")
            || !spans_draw_count(gdi, 0, &r0, &x1, &x2, &x3, NULL)) {
            st_logf("spans %s: could not draw FAIL", gdi ? "gdi" : "dwrite");
            continue;
        }
        ok = r > 20 && bl > 40 && g > 40 && u > 0 && r > r0;
        st_logf("spans %s: color=%d bold=%d(>%d) bar=%d background=%d "
                "underline=%d %s",
                gdi ? "gdi" : "dwrite", r, r, r0, bl, g, u,
                ok ? "PASS" : "FAIL");
    }
}

void
nhw_selftest_maybe_run(void)
{
    static int once = 0;
    const char *dir;
    char path[MAX_PATH + 32], buf[BUFSZ], iso1[64], iso2[64], iso3[160];
    winid win;
    anything any;
    MENU_ITEM_P *sel = NULL;
    long loaded = 0, bu = 0, bf = 0;
    int k;

    if (once)
        return;
    /* wait until the game proper runs (not at a --More-- or an early
       prompt) */
    if (!program_state.in_moveloop)
        return;
    once = 1;
    dir = getenv("NETHACKW_RTL_SELFTEST");
    if (!dir || !*dir)
        return;
    (void) strncpy(st_dir, dir, sizeof st_dir - 1);
    Snprintf(path, sizeof path, "%s\\selftest.txt", st_dir);
    st_log = fopen(path, "w");
    nhl10n_stats(&loaded, &bu, &bf);
    st_logf("NetHack-FA RTL selftest");
    st_logf("renderer: %s", nhdw_status());
    st_logf("ui face: %s; language: %s; rtl: %d; catalog entries: %ld",
            nhdw_ui_face(), nhl10n_lang(), nhw_rtl(), loaded);

    /* 01: message window (the welcome line is already there).  Each
       message starts a new "turn" so no --More-- interrupts the test. */
    clear_nhwindow(WIN_MESSAGE);
    pline("You see here %d gold pieces and a scroll labeled %s.", 42,
          "READ ME");
    clear_nhwindow(WIN_MESSAGE);
    pline("Press %s to continue, or %s for help.",
          nhl10n_isolate(iso1, sizeof iso1, "Enter", NHL_ISO_LTR),
          nhl10n_isolate(iso2, sizeof iso2, "?", NHL_ISO_LTR));
    clear_nhwindow(WIN_MESSAGE);
    pline("Saved to %s.",
          nhl10n_isolate(iso3, sizeof iso3,
                         "C:\\Games\\NetHack\\save\\agent.sav", NHL_ISO_LTR));
    /* over-long message: vpline() must cut it on a character boundary
       ("...") and the message window wraps it */
    buf[0] = '\0';
    for (k = 0; k < 40; k++)
        Strcat(buf, "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 "); /* "سلام " */
    clear_nhwindow(WIN_MESSAGE);
    pline("%s%s", buf, buf);
    settle_and_shoot("01-messages");
    clear_nhwindow(WIN_MESSAGE);
    pline("Do you want to keep the save file?");

    /* 02: menu */
    win = create_nhwindow(NHW_MENU);
    start_menu(win, MENU_BEHAVE_STANDARD);
    any = cg.zeroany;
    add_menu(win, &nul_glyphinfo, &any, 0, 0, ATR_BOLD, NO_COLOR,
             T("Weapons"), MENU_ITEMFLAGS_NONE);
    any.a_int = 1;
    add_menu(win, &nul_glyphinfo, &any, 'a', 0, ATR_NONE, NO_COLOR,
             T("a +1 long sword (weapon in hand)"), MENU_ITEMFLAGS_NONE);
    any.a_int = 2;
    add_menu(win, &nul_glyphinfo, &any, 'b', 0, ATR_NONE, NO_COLOR,
             T("an uncursed dagger"), MENU_ITEMFLAGS_NONE);
    any.a_int = 3;
    add_menu(win, &nul_glyphinfo, &any, 'c', 0, ATR_NONE, NO_COLOR,
             T("2 daggers (alternate weapon; not wielded)"),
             MENU_ITEMFLAGS_NONE);
    any.a_int = 4;
    add_menu(win, &nul_glyphinfo, &any, 'd', 0, ATR_NONE, NO_COLOR,
             "an elven mithril-coat", MENU_ITEMFLAGS_NONE);
    end_menu(win, T("What do you want to wield?"));
    arm("02-menu", ACT_ESC_MENU, 1200);
    (void) select_menu(win, PICK_ONE, &sel);
    if (sel)
        free((genericptr_t) sel);
    destroy_nhwindow(win);
    st_logf("step 02 done=%d", st_step_done);

    /* 03: text window */
    win = create_nhwindow(NHW_TEXT);
    putstr(win, ATR_BOLD, T("NetHack-FA rendering test"));
    putstr(win, 0, "");
    putstr(win, 0, T("This line is Persian; the next one stays English."));
    putstr(win, 0, "The quick brown fox jumps over the lazy dog (LTR).");
    putstr(win, 0, T("You have 3 lives and 1,250 gold coins on level 7."));
    putstr(win, 0, T("Do you want to keep the save file?"));
    putstr(win, 0, T("A long paragraph wraps on word boundaries and keeps "
                     "its right-to-left order on every line of the text "
                     "window, without reversing any word."));
    arm("03-text", ACT_OK_TEXT, 1200);
    display_nhwindow(win, TRUE);
    destroy_nhwindow(win);
    st_logf("step 03 done=%d", st_step_done);

    /* 04: yn prompt */
    arm("04-yn", ACT_KEY_N, 1000);
    (void) yn_function(T("Really attack the guard?"), ynqchars, 'n', TRUE);
    st_logf("step 04 done=%d", st_step_done);

    /* 05: inline getlin, Persian typed */
    st_shot_name = "05-getlin";
    st_action = ACT_TYPE_NAME;
    st_step_done = 0;
    SetTimer(NULL, 0, 800, st_timer);
    buf[0] = '\0';
    getlin(T("What do you want to name this dagger?"), buf);
    st_logf("step 05 done=%d, typed %d bytes, valid UTF-8: %d", st_step_done,
            (int) strlen(buf), nhl10n_utf8_valid(buf, strlen(buf)));

    /* 06: popup getlin dialog */
    {
        boolean was = iflags.wc_popup_dialog;

        iflags.wc_popup_dialog = TRUE;
        arm("06-getlin-dlg", ACT_DLG_TEXT, 1200);
        buf[0] = '\0';
        getlin(T("What do you want to name this dagger?"), buf);
        iflags.wc_popup_dialog = was;
        st_logf("step 06 done=%d, dialog returned %d bytes, valid UTF-8: %d",
                st_step_done, (int) strlen(buf),
                nhl10n_utf8_valid(buf, strlen(buf)));
    }

    keyboard_test();

    /* 07: status line spans with DirectWrite and with plain GDI */
    spans_test();
    nhdw_force_gdi(1);
    take_shot("07-status-gdi");
    nhdw_force_gdi(0);

    st_logf("selftest finished");
    if (st_log)
        fclose(st_log), st_log = NULL;
    Snprintf(path, sizeof path, "%s\\selftest.done", st_dir);
    {
        FILE *f = fopen(path, "w");
        if (f)
            fclose(f);
    }
    clearlocks();
    ExitProcess(0);
}

#else /* !NH_L10N */

typedef int mhselftest_unused_t;

#endif /* NH_L10N */
