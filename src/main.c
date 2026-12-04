/* SPDX-License-Identifier: GPL-3.0-or-later */
/* EarBear (C): window, message loop and the glue between the pure modules (app, view, engine) and Windows (audio, tray,
 * hotkeys, files). The window shows the player drawn by view.c at 860 px wide; when the window is resized by hand the
 * picture is scaled as a whole (docs/DECISIONS.md, point 9). */
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "audio.h"
#include "export.h"
#include "hotkeys.h"
#include "log.h"
#include "paths.h"
#include "settings.h"
#include "tray.h"
#include "view.h"
#include "win_text.h"

#define TIMER_TICK 1
#define TICK_MS 60
#define WM_AUDIO_EVENT (WM_APP + 4)
#define MAX_HITS 160
#define CLASS_NAME L"EarBearCWindow"
#define EB_TIME_HELP "Time not understood.\nAccepted formats: 1:30 or 1:30:00 (hours:minutes), 2h, 1h30, 1h 30m, 90m."

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

typedef struct {
    HINSTANCE inst;
    HWND hwnd;
    HICON icon;
    eb_app app;
    eb_prefs prefs;
    eb_audio *audio;
    LARGE_INTEGER freq;
    double last_tick;
    HDC mem;
    HBITMAP dib, old_bmp;
    void *bits;
    int cw, ch;                             /* canvas size = logical client size (width is always EB_VIEW_W) */
    eb_win_text text;
    double scale;                           /* window client width / EB_VIEW_W */
    eb_hit hits[MAX_HITS];
    int n_hits;
    int drag_band, drag_vol, mouse_x, mouse_y, mouse_in;      /* mouse in logical coordinates */
    int naming;
    int dlg_user;                           /* index of the user preset the delete question is about, -1 = no question */
    char dlg_name[EB_MAX_NAME + 1], dlg_text[96];
    wchar_t name_buf[EB_NAME_MAX + 1];
    char name_utf8[EB_NAME_MAX * 4 + 1];
    char msg_buf[160];
    double msg_until;
    HWND edit;
    WNDPROC edit_proc;
    HBRUSH edit_brush;
    int resizing_self, keep_state, export_pct;
    int need_render;
    int cfg_dirty;
    double cfg_t;                           /* time of the last write to disk */
} state;

static state G;

static double now_s(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)G.freq.QuadPart;
}

static COLORREF cref(eb_rgb c) { return RGB(c.r, c.g, c.b); }
static const eb_theme *theme(void) { return G.prefs.light ? &EB_THEME_LIGHT : &EB_THEME_DARK; }

/* ---------------------------------------------------------------- settings file */
static void flush_settings(void)
{
    static char buf[65536];
    wchar_t path[EB_PATH_MAX], tmp[EB_PATH_MAX];
    size_t n = eb_settings_format(&G.app, &G.prefs, buf, sizeof buf);
    HANDLE f;
    DWORD wrote;
    if (!n || eb_paths_ensure() || eb_paths_file(L"settings.ini", path) || eb_paths_file(L"settings.ini.tmp", tmp))
        return;
    f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        eb_log("cannot write settings, error %lu", (unsigned long)GetLastError());
        return;
    }
    if (!WriteFile(f, buf, (DWORD)n, &wrote, NULL) || wrote != n) {
        CloseHandle(f);
        DeleteFileW(tmp);
        eb_log("settings write incomplete");
        return;
    }
    FlushFileBuffers(f);
    CloseHandle(f);
    if (!MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING))     /* a half-written file never replaces the good one */
        eb_log("cannot replace settings, error %lu", (unsigned long)GetLastError());
}

/* Settings reach the disk at most once a minute (the same rule as the Python EarBear) and always on quit, hide and log-off. */
static void save_settings(void) { G.cfg_dirty = 1; }

static void write_now(void)
{
    if (G.cfg_dirty) {
        G.cfg_dirty = 0;
        G.cfg_t = now_s();
        flush_settings();
    }
}

static void load_settings(void)
{
    static char buf[65536];
    wchar_t path[EB_PATH_MAX];
    HANDLE f;
    DWORD got = 0;
    if (eb_paths_file(L"settings.ini", path))
        return;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    if (ReadFile(f, buf, sizeof buf - 1, &got, NULL))
        eb_settings_parse(buf, got, &G.app, &G.prefs);
    CloseHandle(f);
}

static void say(const char *text, double secs, int level) { eb_app_say(&G.app, text, secs, level, now_s()); }

/* ---------------------------------------------------------------- drawing */
static void free_canvas(void)
{
    if (G.mem && G.old_bmp)
        SelectObject(G.mem, G.old_bmp);
    if (G.dib)
        DeleteObject(G.dib);
    G.dib = NULL; G.old_bmp = NULL; G.bits = NULL;
}

static int make_canvas(int w, int h)
{
    BITMAPINFO bi;
    free_canvas();
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    G.dib = CreateDIBSection(G.mem, &bi, DIB_RGB_COLORS, &G.bits, NULL, 0);
    if (!G.dib || !G.bits)
        return 1;
    G.old_bmp = (HBITMAP)SelectObject(G.mem, G.dib);
    G.cw = w;
    G.ch = h;
    return 0;
}

static int hit_at(int x, int y)
{
    int i;
    for (i = G.n_hits - 1; i >= 0; i--)
        if (x >= G.hits[i].x0 && x <= G.hits[i].x1 && y >= G.hits[i].y0 && y <= G.hits[i].y1)
            return i;
    return -1;
}

static void build_state(eb_view_state *st)
{
    double now = now_s();
    int h;
    eb_app_view_state(&G.app, now, theme(), st);
    st->hits = G.hits;
    st->max_hits = MAX_HITS;
    st->naming = G.naming;
    if (G.naming) {
        WideCharToMultiByte(CP_UTF8, 0, G.name_buf, -1, G.name_utf8, sizeof G.name_utf8, NULL, NULL);
        st->name_text = G.name_utf8;
    }
    st->squash = G.drag_band >= 0 ? G.drag_band : (G.drag_vol ? EB_SQUASH_VOL : -1);
    st->sett = 0;
    st->about = 0;
    if (G.dlg_user >= 0) {
        st->dlg_title = "DELETE PRESET";
        st->dlg_text = G.dlg_text;
        st->dlg_yes = "Delete";
    }
    if (G.msg_buf[0] && now < G.msg_until) {
        st->msg = G.msg_buf;
        st->msg_col = theme()->red;
    }
    h = G.mouse_in && G.drag_band < 0 && !G.drag_vol && G.dlg_user < 0 ? hit_at(G.mouse_x, G.mouse_y) : -1;
    if (h >= 0 && G.hits[h].tip && G.hits[h].tip[0]) {
        static char tip[48];
        int w;
        snprintf(tip, sizeof tip, "%s", G.hits[h].tip);
        w = eb_win_text_measure(&G.text, EB_FONT_SMALL, tip) + 18;
        st->tip = tip;
        st->tip_w = w;
        st->tip_x0 = G.mouse_x - w / 2 < 4 ? 4 : (G.mouse_x - w / 2 > EB_VIEW_W - w - 4 ? EB_VIEW_W - w - 4 : G.mouse_x - w / 2);
        st->tip_y0 = G.mouse_y + 24;
    }
}

static void fit_window(void)
{
    RECT r;
    int w, h;
    DWORD style = (DWORD)GetWindowLongPtrW(G.hwnd, GWL_STYLE), ex = (DWORD)GetWindowLongPtrW(G.hwnd, GWL_EXSTYLE);
    if (IsIconic(G.hwnd) || IsZoomed(G.hwnd))
        return;
    r.left = 0; r.top = 0;
    r.right = (int)(EB_VIEW_W * G.scale + 0.5);
    r.bottom = (int)(G.ch * G.scale + 0.5);
    AdjustWindowRectEx(&r, style, FALSE, ex);
    w = r.right - r.left;
    h = r.bottom - r.top;
    G.resizing_self = 1;
    SetWindowPos(G.hwnd, NULL, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    G.resizing_self = 0;
}

static void render(void)
{
    eb_view_state st;
    eb_canvas *cv;
    int h;
    build_state(&st);
    h = eb_view_height(&G.text.ops, &st);
    if (h <= 0)
        return;
    if (!G.dib || G.ch != h) {
        int old = G.ch;
        if (make_canvas(EB_VIEW_W, h))
            return;
        if (old && G.hwnd)
            fit_window();
    }
    cv = eb_cv_attach(EB_VIEW_W, h, (uint8_t *)G.bits, &G.text.ops);
    if (!cv)
        return;
    eb_view_player(cv, &st);
    G.n_hits = st.n_hits;
    eb_cv_free(cv);
    GdiFlush();
    G.need_render = 0;
}

static void paint(HDC dc)
{
    RECT rc;
    if (!G.dib || G.need_render)
        render();
    if (!G.dib)
        return;
    GetClientRect(G.hwnd, &rc);
    if (rc.right == G.cw && rc.bottom == G.ch) {
        BitBlt(dc, 0, 0, G.cw, G.ch, G.mem, 0, 0, SRCCOPY);
    } else {
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, 0, 0, rc.right, rc.bottom, G.mem, 0, 0, G.cw, G.ch, SRCCOPY);
    }
}

static void redraw(void)
{
    G.need_render = 1;
    if (G.hwnd)
        InvalidateRect(G.hwnd, NULL, FALSE);
}

static void to_logical(int px, int py, int *lx, int *ly)
{
    RECT rc;
    GetClientRect(G.hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) {
        *lx = px; *ly = py;
        return;
    }
    *lx = (int)((double)px * G.cw / rc.right);
    *ly = (int)((double)py * G.ch / rc.bottom);
}

static void apply_titlebar(void)
{
    BOOL dark = !G.prefs.light;
    DwmSetWindowAttribute(G.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
}

/* ---------------------------------------------------------------- engine link */
static void push_audio(double now)
{
    eb_engine_params p;
    if (!G.audio)
        return;
    memset(&p, 0, sizeof p);
    eb_app_engine_params(&G.app, now, &p);
    p.duck_media = 0;
    eb_audio_set_params(G.audio, &p);
}

static void keep_awake(void)
{
    int want = G.app.playing ? G.prefs.awake : 0;
    if (want == G.keep_state)
        return;
    G.keep_state = want;
    SetThreadExecutionState(ES_CONTINUOUS | (want >= 1 ? ES_SYSTEM_REQUIRED : 0) | (want >= 2 ? ES_DISPLAY_REQUIRED : 0));
}

static void audio_notify(void *ctx, int event)
{
    (void)ctx;
    PostMessageW(G.hwnd, WM_AUDIO_EVENT, (WPARAM)event, 0);
}

/* ---------------------------------------------------------------- actions */
static void set_play(int v)
{
    eb_app_set_play(&G.app, v);
    save_settings();
}

static void pick_start(void)
{
    if (!G.app.playing)
        eb_app_set_play(&G.app, 1);
}

static void register_hotkeys(void)
{
    int bad = eb_hotkeys_apply(G.hwnd, G.prefs.hotkey, G.prefs.media_keys);
    if (bad & 1)
        say("Ctrl+Alt hotkey is taken by another program", 6, 1);
    else if (bad & 2)
        say("Media keys are taken by another program", 6, 1);
}

static void sync_tray(void)
{
    if (G.prefs.tray)
        eb_tray_add(G.hwnd, G.icon, L"EarBear");
    else
        eb_tray_remove(G.hwnd);
}

static void show_window(void)
{
    ShowWindow(G.hwnd, SW_SHOW);
    if (IsIconic(G.hwnd))
        ShowWindow(G.hwnd, SW_RESTORE);
    SetForegroundWindow(G.hwnd);
}

static void do_export(void)
{
    OPENFILENAMEW o;
    wchar_t path[MAX_PATH * 2] = L"earbear.wav";
    eb_export_job job;
    int i;
    if (eb_export_running()) {
        say("An export is already running: wait for it to finish", 5, 1);
        return;
    }
    ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = G.hwnd;
    o.lpstrFilter = L"WAV\0*.wav\0";
    o.lpstrFile = path;
    o.nMaxFile = ARRAYSIZE(path);
    o.lpstrDefExt = L"wav";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&o))
        return;
    memset(&job, 0, sizeof job);
    for (i = 0; i < EB_BANDS; i++)
        job.db[i] = G.app.db[i];
    job.tape = G.app.tape;
    job.width = G.app.width;
    job.bin = G.app.bin; job.sw = G.app.sw; job.rh = G.app.rh;
    job.minutes = G.prefs.export_min;
    job.loud = G.app.loud_on;
    if (eb_export_start(G.hwnd, path, &job))
        say("Export could not start", 5, 2);
    else
        say("Exporting WAV... 0%", 3, 0);
}

static void quit_app(void)
{
    save_settings();
    write_now();
    DestroyWindow(G.hwnd);
}

static void cancel_name(void)
{
    if (G.naming) {
        G.naming = 0;
        G.name_buf[0] = 0;
        redraw();
    }
}

static void commit_name(void)
{
    char u[EB_NAME_MAX * 4 + 1];
    WideCharToMultiByte(CP_UTF8, 0, G.name_buf, -1, u, sizeof u, NULL, NULL);
    eb_app_save_user(&G.app, u, now_s());
    G.naming = 0;
    G.name_buf[0] = 0;
    save_settings();
    redraw();
}

static void end_edit(int commit)
{
    wchar_t t[64];
    char u[128];
    HWND e = G.edit;
    if (!e)
        return;
    G.edit = NULL;
    GetWindowTextW(e, t, ARRAYSIZE(t));
    SetWindowLongPtrW(e, GWLP_WNDPROC, (LONG_PTR)G.edit_proc);
    DestroyWindow(e);
    SetFocus(G.hwnd);
    if (commit) {
        int m;
        WideCharToMultiByte(CP_UTF8, 0, t, -1, u, sizeof u, NULL, NULL);
        m = eb_parse_minutes(u);
        if (m < 1) {
            snprintf(G.msg_buf, sizeof G.msg_buf, "%s", EB_TIME_HELP);
            G.msg_until = now_s() + 8.0;
        } else {
            eb_app_set_sleep_minutes(&G.app, m, now_s());
            save_settings();
        }
    }
    redraw();
}

static LRESULT CALLBACK edit_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_KEYDOWN && (w == VK_RETURN)) { end_edit(1); return 0; }
    if (m == WM_KEYDOWN && w == VK_ESCAPE) { end_edit(0); return 0; }
    if (m == WM_CHAR && (w == '\r' || w == 0x1b))
        return 0;
    if (m == WM_KILLFOCUS) {
        PostMessageW(GetParent(h), WM_APP + 5, 0, 0);
        return CallWindowProcW(G.edit_proc, h, m, w, l);
    }
    return CallWindowProcW(G.edit_proc, h, m, w, l);
}

static void start_edit(const eb_hit *hh)
{
    RECT rc;
    int x, y, w, h;
    wchar_t init[16];
    if (G.edit)
        return;
    GetClientRect(G.hwnd, &rc);
    x = (int)(hh->x0 * G.scale); y = (int)(hh->y0 * G.scale);
    w = (int)((hh->x1 - hh->x0) * G.scale); h = (int)((hh->y1 - hh->y0) * G.scale);
    G.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_AUTOHSCROLL, x, y, w, h, G.hwnd, NULL, G.inst, NULL);
    if (!G.edit)
        return;
    SendMessageW(G.edit, WM_SETFONT, (WPARAM)G.text.font[EB_FONT_VAL], TRUE);
    SendMessageW(G.edit, EM_LIMITTEXT, 12, 0);
    G.edit_proc = (WNDPROC)SetWindowLongPtrW(G.edit, GWLP_WNDPROC, (LONG_PTR)edit_proc);
    swprintf(init, ARRAYSIZE(init), L"%d:%02d", G.app.sleep_minutes / 60, G.app.sleep_minutes % 60);
    SetWindowTextW(G.edit, init);
    SendMessageW(G.edit, EM_SETSEL, 0, -1);
    SetFocus(G.edit);
}

static void settings_menu(void)
{
    HMENU m = CreatePopupMenu(), hk = CreatePopupMenu(), aw = CreatePopupMenu(), ch = CreatePopupMenu(), ex = CreatePopupMenu();
    POINT pt;
    int cmd;
    static const wchar_t *hknames[4] = {L"None", L"Ctrl+Alt+N", L"Ctrl+Alt+P", L"Ctrl+Alt+Space"};
    static const wchar_t *awnames[3] = {L"Off", L"System", L"Screen"};
    static const wchar_t *chnames[4] = {L"Bell", L"Glass", L"Marimba", L"Bowl"};
    int i;
    for (i = 0; i < 4; i++) AppendMenuW(hk, MF_STRING | (G.prefs.hotkey == i ? MF_CHECKED : 0), 100 + i, hknames[i]);
    for (i = 0; i < 3; i++) AppendMenuW(aw, MF_STRING | (G.prefs.awake == i ? MF_CHECKED : 0), 110 + i, awnames[i]);
    for (i = 0; i < 4; i++) AppendMenuW(ch, MF_STRING | (G.app.chime_kind == i ? MF_CHECKED : 0), 120 + i, chnames[i]);
    AppendMenuW(ex, MF_STRING | (G.prefs.export_min == 5 ? MF_CHECKED : 0), 130, L"5 min");
    AppendMenuW(ex, MF_STRING | (G.prefs.export_min == 10 ? MF_CHECKED : 0), 131, L"10 min");
    AppendMenuW(ex, MF_STRING | (G.prefs.export_min == 30 ? MF_CHECKED : 0), 132, L"30 min");
    AppendMenuW(m, MF_STRING | (G.prefs.light ? 0 : MF_CHECKED), 1, L"Dark theme");
    AppendMenuW(m, MF_STRING | (G.prefs.light ? MF_CHECKED : 0), 2, L"Light theme");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (G.prefs.topmost ? MF_CHECKED : 0), 3, L"Always on top");
    AppendMenuW(m, MF_STRING | (G.prefs.tray ? MF_CHECKED : 0), 4, L"Tray icon");
    AppendMenuW(m, MF_STRING | (G.prefs.media_keys ? MF_CHECKED : 0), 5, L"Media keys and headphone buttons");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)hk, L"Hotkey");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)aw, L"Keep awake while playing");
    AppendMenuW(m, MF_STRING | (G.app.fade_on ? MF_CHECKED : 0), 6, L"Fade in and out");
    AppendMenuW(m, MF_STRING | (G.app.wind_on ? MF_CHECKED : 0), 7, L"Wind down at the end of the sleep timer");
    AppendMenuW(m, MF_STRING | (G.app.glide_on ? MF_CHECKED : 0), 14, L"Smooth transitions between presets");
    AppendMenuW(m, MF_STRING | (G.app.loud_on ? MF_CHECKED : 0), 15, L"Even out loudness between presets");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (G.app.cue_on ? MF_CHECKED : 0), 8, L"Awareness chime");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ch, L"Chime sound");
    AppendMenuW(m, MF_STRING, 9, L"Test chime");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ex, L"Export length");
    AppendMenuW(m, MF_STRING, 10, L"Export WAV...");
    AppendMenuW(m, MF_STRING, 11, L"Open log");
    AppendMenuW(m, MF_STRING, 12, L"Open settings folder");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 13, L"Quit");
    GetCursorPos(&pt);
    cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, G.hwnd, NULL);
    DestroyMenu(m);                                  /* destroys the submenus too */
    if (cmd == 1 || cmd == 2) { G.prefs.light = cmd == 2; apply_titlebar(); }
    else if (cmd == 3) { G.prefs.topmost = !G.prefs.topmost; SetWindowPos(G.hwnd, G.prefs.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    else if (cmd == 4) { G.prefs.tray = !G.prefs.tray; sync_tray(); }
    else if (cmd == 5) { G.prefs.media_keys = !G.prefs.media_keys; register_hotkeys(); }
    else if (cmd >= 100 && cmd < 104) { G.prefs.hotkey = cmd - 100; register_hotkeys(); }
    else if (cmd >= 110 && cmd < 113) { G.prefs.awake = cmd - 110; keep_awake(); }
    else if (cmd == 6) G.app.fade_on = !G.app.fade_on;
    else if (cmd == 7) G.app.wind_on = !G.app.wind_on;
    else if (cmd == 14) G.app.glide_on = !G.app.glide_on;
    else if (cmd == 15) G.app.loud_on = !G.app.loud_on;
    else if (cmd == 8) G.app.cue_on = !G.app.cue_on;
    else if (cmd >= 120 && cmd < 124) { G.app.chime_kind = cmd - 120; eb_audio_set_chime_kind(G.audio, G.app.chime_kind); eb_audio_request_chime(G.audio); }
    else if (cmd == 9) eb_audio_request_chime(G.audio);
    else if (cmd >= 130 && cmd <= 132) G.prefs.export_min = cmd == 130 ? 5 : (cmd == 131 ? 10 : 30);
    else if (cmd == 10) do_export();
    else if (cmd == 11 || cmd == 12) {
        wchar_t p[EB_PATH_MAX];
        if (cmd == 11 ? eb_paths_file(L"earbear.log", p) : eb_paths_dir(p))
            say("Nothing to open yet", 3, 1);
        else {
            if (cmd == 12) eb_paths_ensure();
            ShellExecuteW(G.hwnd, L"open", p, NULL, NULL, SW_SHOWNORMAL);
        }
    }
    else if (cmd == 13) { quit_app(); return; }
    if (cmd) {
        save_settings();
        redraw();
    }
}

static void press_hit(const eb_hit *h, int lx, int ly)
{
    double now = now_s();
    switch (h->kind) {
    case EB_HIT_BAND:
        G.drag_band = h->a;
        break;
    case EB_HIT_VOL:
        G.drag_vol = 1;
        break;
    case EB_HIT_BTN:
        switch (h->a) {
        case EB_BTN_GEAR: settings_menu(); return;
        case EB_BTN_HELP:
            {
                char t[300];
                snprintf(t, sizeof t, "EarBear %s\n\nAmbient noise generator. Single executable; settings are kept in %%LOCALAPPDATA%%\\earbearc.\nGPL-3.0-or-later.", EB_VERSION);
                MessageBoxA(G.hwnd, t, "About EarBear", MB_OK | MB_ICONINFORMATION);
            }
            return;
        case EB_BTN_MINI: say("Compact view is not built yet", 4, 1); break;
        case EB_BTN_RESET: eb_app_reset(&G.app, now); break;
        case EB_BTN_DOWN: eb_app_level(&G.app, -1, 5.0, now); break;
        case EB_BTN_UP: eb_app_level(&G.app, 1, 5.0, now); break;
        case EB_BTN_PLAY: eb_app_set_play(&G.app, !G.app.playing); break;
        case EB_BTN_WAVE: eb_app_toggle_anim(&G.app); break;
        case EB_BTN_TUNE: say("Extended options are not built yet", 4, 1); break;
        }
        save_settings();
        break;
    case EB_HIT_PRESET:
        if (h->b == 1) eb_app_randomize(&G.app, now);
        else if (h->b == 0 && !strcmp(EB_PRESET_NAMES[h->a], "Sweep")) eb_app_sweep(&G.app, now);
        else if (h->b == 0) eb_app_use_preset(&G.app, EB_PRESET_NAMES[h->a], now);
        else if (h->a < G.app.n_user) eb_app_use_preset(&G.app, G.app.user[h->a].name, now);
        pick_start();
        save_settings();
        break;
    case EB_HIT_DLG_YES:
        if (G.dlg_user >= 0) {
            eb_app_delete_user(&G.app, G.dlg_name, now_s());     /* by name: the list cannot have changed under a modal question */
            save_settings();
        }
        G.dlg_user = -1;
        break;
    case EB_HIT_DLG_NO:
        G.dlg_user = -1;
        break;
    case EB_HIT_PLUS:
        G.naming = !G.naming;
        G.name_buf[0] = 0;
        break;
    case EB_HIT_SLEEP_PLAY: eb_app_toggle_sleep(&G.app, now); save_settings(); break;
    case EB_HIT_SLEEP_ADD: eb_app_add_sleep(&G.app, h->a, now); save_settings(); break;
    case EB_HIT_SLEEP_RESET: eb_app_reset_sleep(&G.app, now); save_settings(); break;
    case EB_HIT_CLOCK: start_edit(h); break;
    }
    (void)lx; (void)ly;
}

static void drag_to(int lx, int ly)
{
    if (G.drag_band >= 0) {
        double v = EB_DB_MIN * (double)(ly - EB_BAND_TOP) / (EB_BAND_BOT - EB_BAND_TOP);
        v = v > 0.0 ? 0.0 : (v < EB_DB_MIN ? EB_DB_MIN : v);
        eb_app_set_band(&G.app, G.drag_band, floor(v * 2 + 0.5) / 2);
    } else if (G.drag_vol) {
        double t = (double)(lx - EB_VOL_X0) / (EB_VOL_X1 - EB_VOL_X0);
        eb_app_set_vol(&G.app, t < 0 ? 0 : (t > 1 ? 1 : t));
    }
}

/* ---------------------------------------------------------------- tick */
static void on_tick(void)
{
    double now = now_s(), dt = now - G.last_tick;
    int ev;
    G.last_tick = now;
    ev = eb_app_tick(&G.app, now, dt);
    if (ev & EB_EV_CUE)
        eb_audio_request_chime(G.audio);
    if (ev & EB_EV_TIMER_ENDED)
        save_settings();
    if (G.cfg_dirty && now - G.cfg_t > 60.0)
        write_now();
    if (G.msg_buf[0] && now >= G.msg_until) {
        G.msg_buf[0] = 0;
        G.app.dirty = 1;
    }
    push_audio(now);
    keep_awake();
    if (G.app.dirty && IsWindowVisible(G.hwnd) && !IsIconic(G.hwnd)) {
        G.app.dirty = 0;
        redraw();
    }
}

/* ---------------------------------------------------------------- window procedure */
static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            paint(dc);
            EndPaint(h, &ps);
        }
        return 0;
    case WM_TIMER:
        if (w == TIMER_TICK)
            on_tick();
        return 0;
    case WM_SIZING:
        {   /* keep the picture's proportions: the height follows the width */
            RECT *r = (RECT *)l, fr = {0, 0, 0, 0};
            DWORD style = (DWORD)GetWindowLongPtrW(h, GWL_STYLE), ex = (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE);
            int ncw, nch, cw, chh;
            AdjustWindowRectEx(&fr, style, FALSE, ex);
            ncw = (fr.right - fr.left);
            nch = (fr.bottom - fr.top);
            cw = (r->right - r->left) - ncw;
            if (cw < EB_VIEW_W / 2) cw = EB_VIEW_W / 2;
            chh = (int)((double)cw * G.ch / EB_VIEW_W + 0.5);
            if (w == WMSZ_LEFT || w == WMSZ_TOPLEFT || w == WMSZ_BOTTOMLEFT) r->left = r->right - (cw + ncw);
            else r->right = r->left + cw + ncw;
            if (w == WMSZ_TOP || w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - (chh + nch);
            else r->bottom = r->top + chh + nch;
        }
        return TRUE;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) {
            RECT rc;
            GetClientRect(h, &rc);
            if (rc.right > 0 && G.cw > 0)
                G.scale = (double)rc.right / EB_VIEW_W;
            if (G.edit)
                end_edit(0);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_GETMINMAXINFO:
        {
            MINMAXINFO *mm = (MINMAXINFO *)l;
            RECT fr = {0, 0, EB_VIEW_W / 2, 200};
            AdjustWindowRectEx(&fr, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE));
            mm->ptMinTrackSize.x = fr.right - fr.left;
            mm->ptMinTrackSize.y = 200;
        }
        return 0;
    case WM_LBUTTONDOWN:
        {
            int lx, ly, i;
            to_logical(GET_X_LPARAM(l), GET_Y_LPARAM(l), &lx, &ly);
            SetFocus(h);
            if (G.naming) { /* a click anywhere else ends the name entry; the + chip toggles it below */ }
            i = hit_at(lx, ly);
            if (i >= 0) {
                SetCapture(h);
                press_hit(&G.hits[i], lx, ly);
                drag_to(lx, ly);
                G.mouse_in = 0;
            } else if (G.naming) {
                cancel_name();
            }
            redraw();
        }
        return 0;
    case WM_MOUSEMOVE:
        {
            int lx, ly;
            TRACKMOUSEEVENT t;
            to_logical(GET_X_LPARAM(l), GET_Y_LPARAM(l), &lx, &ly);
            G.mouse_x = lx; G.mouse_y = ly;
            if (!G.mouse_in) {
                ZeroMemory(&t, sizeof t);
                t.cbSize = sizeof t; t.dwFlags = TME_LEAVE; t.hwndTrack = h;
                TrackMouseEvent(&t);
            }
            G.mouse_in = 1;
            if (G.drag_band >= 0 || G.drag_vol)
                drag_to(lx, ly);
            redraw();
        }
        return 0;
    case WM_MOUSELEAVE:
        G.mouse_in = 0;
        redraw();
        return 0;
    case WM_LBUTTONUP:
        {
            int was = G.drag_band >= 0 || G.drag_vol;
            G.drag_band = -1;
            G.drag_vol = 0;
            if (GetCapture() == h)
                ReleaseCapture();
            if (was) {
                save_settings();
                redraw();
            }
        }
        return 0;
    case WM_CAPTURECHANGED:
        G.drag_band = -1;
        G.drag_vol = 0;
        return 0;
    case WM_RBUTTONDOWN:
        {
            int lx, ly, i;
            to_logical(GET_X_LPARAM(l), GET_Y_LPARAM(l), &lx, &ly);
            i = hit_at(lx, ly);
            if (i >= 0 && G.dlg_user < 0 && G.hits[i].kind == EB_HIT_SLEEP_ADD) {       /* right click on +5m ... subtracts */
                eb_app_add_sleep(&G.app, -G.hits[i].a, now_s());
                save_settings();
                redraw();
            } else if (i >= 0 && G.dlg_user < 0 && G.hits[i].kind == EB_HIT_PRESET && G.hits[i].b == 2 && G.hits[i].a < G.app.n_user) {
                /* right click on a user preset: always asks first, inside the window */
                G.dlg_user = G.hits[i].a;
                snprintf(G.dlg_name, sizeof G.dlg_name, "%s", G.app.user[G.hits[i].a].name);
                snprintf(G.dlg_text, sizeof G.dlg_text, "Delete \"%s\"? This cannot be undone.", G.dlg_name);
                G.naming = 0;
                redraw();
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (!G.naming && G.dlg_user < 0) {
            eb_app_set_vol(&G.app, G.app.vol + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? 0.03 : -0.03));
            save_settings();
            redraw();
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p;
            int lx, ly;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            to_logical(p.x, p.y, &lx, &ly);
            if (hit_at(lx, ly) >= 0) {
                SetCursor(LoadCursorW(NULL, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_KEYDOWN:
        {
            int ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
            double vs = ctrl ? 0.01 : (shift ? 0.10 : 0.05), ls = ctrl ? 1.0 : (shift ? 10.0 : 5.0);
            if (G.dlg_user >= 0) {
                if (w == VK_ESCAPE) { G.dlg_user = -1; redraw(); }
                else if (w == 'Y') { eb_app_delete_user(&G.app, G.dlg_name, now_s()); G.dlg_user = -1; save_settings(); redraw(); }
                return 0;
            }
            if (G.naming)
                return 0;
            if (ctrl && w == 'Q') { quit_app(); return 0; }
            switch (w) {
            case VK_SPACE: set_play(!G.app.playing); break;
            case VK_RIGHT: eb_app_set_vol(&G.app, G.app.vol + vs); break;
            case VK_LEFT: eb_app_set_vol(&G.app, G.app.vol - vs); break;
            case VK_UP: eb_app_level(&G.app, 1, ls, now_s()); break;
            case VK_DOWN: eb_app_level(&G.app, -1, ls, now_s()); break;
            default: return 0;
            }
            save_settings();
            redraw();
        }
        return 0;
    case WM_CHAR:
        if (G.naming) {
            size_t n = wcslen(G.name_buf);
            if (w == '\r') commit_name();
            else if (w == 0x1b) cancel_name();
            else if (w == '\b') { if (n) G.name_buf[n - 1] = 0; redraw(); }
            else if (w >= 32 && w != 127 && !(w >= 0xD800 && w <= 0xDFFF) && n < EB_NAME_MAX) { G.name_buf[n] = (wchar_t)w; G.name_buf[n + 1] = 0; redraw(); }
        }
        return 0;
    case WM_KILLFOCUS:
        cancel_name();
        return 0;
    case WM_APP + 5:                                    /* the time entry lost the focus */
        end_edit(0);
        return 0;
    case WM_CTLCOLOREDIT:
        {
            const eb_theme *t = theme();
            SetTextColor((HDC)w, cref(t->fg));
            SetBkColor((HDC)w, cref(t->chip));
            if (G.edit_brush) DeleteObject(G.edit_brush);
            G.edit_brush = CreateSolidBrush(cref(t->chip));
            return (LRESULT)G.edit_brush;
        }
    case WM_HOTKEY:
        if (w == EB_HK_TOGGLE || w == EB_HK_MEDIA_TOGGLE) set_play(!G.app.playing);
        else if (w == EB_HK_MEDIA_STOP) set_play(0);
        redraw();
        return 0;
    case WM_AUDIO_EVENT:
        if (w == EB_AUDIO_DEVICE_CHANGED) say("Audio device changed", 4, 0);
        else if (w == EB_AUDIO_FAILED) say("Audio unavailable: no output device could be opened", 6, 2);
        redraw();
        return 0;
    case EB_WM_EXPORT_PROGRESS:
        {
            char t[48];
            snprintf(t, sizeof t, "Exporting WAV... %d%%", (int)w);
            say(t, 3, 0);
        }
        return 0;
    case EB_WM_EXPORT_DONE:
        if (w) say("Exported", 8, 0);
        else {
            char t[64];
            snprintf(t, sizeof t, "Export failed (error %lu)", (unsigned long)l);
            say(t, 10, 2);
        }
        return 0;
    case EB_WM_TRAY:
        if (LOWORD(l) == WM_LBUTTONUP) {
            if (IsWindowVisible(h) && !IsIconic(h)) ShowWindow(h, SW_HIDE); else show_window();
        } else if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_CONTEXTMENU) {
            switch (eb_tray_menu(h, G.app.playing)) {
            case EB_CMD_OPEN: show_window(); break;
            case EB_CMD_PLAY: set_play(1); break;
            case EB_CMD_PAUSE: set_play(0); break;
            case EB_CMD_EXPORT: do_export(); break;
            case EB_CMD_QUIT: quit_app(); break;
            }
        }
        return 0;
    case WM_MOVE:
        if (!IsIconic(h) && !IsZoomed(h)) {
            RECT r;
            if (GetWindowRect(h, &r)) { G.prefs.win_x = r.left; G.prefs.win_y = r.top; G.prefs.has_pos = 1; }
        }
        return 0;
    case WM_CLOSE:
        if (eb_tray_present()) {
            ShowWindow(h, SW_HIDE);                      /* keeps playing in the tray; Quit is in the tray menu */
            save_settings();
            write_now();
            return 0;
        }
        quit_app();
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (w) {
            save_settings();
            write_now();
        }
        return 0;
    case WM_DESTROY:
        KillTimer(h, TIMER_TICK);
        eb_hotkeys_remove(h);
        eb_tray_remove(h);
        SetThreadExecutionState(ES_CONTINUOUS);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

/* ---------------------------------------------------------------- start */
static int on_screen(int x, int y)
{
    POINT p = {x + 40, y + 20};
    return MonitorFromPoint(p, MONITOR_DEFAULTTONULL) != NULL;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc;
    HANDLE mutex;
    MSG msg;
    HDC sdc;
    int dpi, w, hgt, x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    RECT r;
    DWORD style = WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME;   /* static size like the Python EarBear (decision 8) */
    eb_view_state st;
    (void)prev; (void)cmd;

    mutex = CreateMutexW(NULL, FALSE, L"Local\\earbearc-single-instance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(CLASS_NAME, NULL);
        if (other) {
            ShowWindow(other, SW_SHOW);
            if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }
    G.inst = inst;
    QueryPerformanceFrequency(&G.freq);
    G.drag_band = -1;
    G.dlg_user = -1;
    eb_app_init(&G.app, now_s(), (uint64_t)GetTickCount64() * 6364136223846793005ull + (uint64_t)GetCurrentProcessId());
    eb_prefs_default(&G.prefs);
    load_settings();
    G.app.timer_end = -1.0;                              /* a timer never survives a restart */
    G.app.playing = 0;

    sdc = GetDC(NULL);
    dpi = GetDeviceCaps(sdc, LOGPIXELSX);
    G.mem = CreateCompatibleDC(sdc);
    ReleaseDC(NULL, sdc);
    if (!G.mem || eb_win_text_init(&G.text, G.mem, 1.0)) {
        MessageBoxW(NULL, L"EarBear could not set up its fonts.", L"EarBear", MB_OK | MB_ICONERROR);
        return 1;
    }
    G.scale = dpi > 96 ? dpi / 96.0 : 1.0;
    G.icon = LoadIconW(inst, MAKEINTRESOURCEW(1));

    G.audio = eb_audio_create(audio_notify, NULL);
    if (!G.audio) {
        eb_log("audio could not be created");
        MessageBoxW(NULL, L"EarBear could not start its audio engine.", L"EarBear", MB_OK | MB_ICONERROR);
        return 1;
    }
    eb_audio_set_chime_kind(G.audio, G.app.chime_kind);

    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hIcon = G.icon;
    wc.hIconSm = G.icon;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;
    if (!RegisterClassExW(&wc))
        return 1;

    build_state(&st);
    hgt = eb_view_height(&G.text.ops, &st);
    if (hgt <= 0)
        hgt = 799;
    G.ch = 0;                                            /* the first render creates the canvas without resizing */
    r.left = 0; r.top = 0;
    r.right = (int)(EB_VIEW_W * G.scale + 0.5);
    r.bottom = (int)(hgt * G.scale + 0.5);
    AdjustWindowRectEx(&r, style, FALSE, 0);
    w = r.right - r.left;
    hgt = r.bottom - r.top;
    if (G.prefs.has_pos && on_screen(G.prefs.win_x, G.prefs.win_y)) {
        x = G.prefs.win_x;
        y = G.prefs.win_y;
    }
    G.hwnd = CreateWindowExW(G.prefs.topmost ? WS_EX_TOPMOST : 0, CLASS_NAME, L"EarBear", style, x, y, w, hgt, NULL, NULL, inst, NULL);
    if (!G.hwnd)
        return 1;
    apply_titlebar();
    sync_tray();
    register_hotkeys();
    G.last_tick = now_s();
    G.cfg_t = G.last_tick;
    SetTimer(G.hwnd, TIMER_TICK, TICK_MS, NULL);
    ShowWindow(G.hwnd, show);
    UpdateWindow(G.hwnd);
    G.need_render = 1;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    eb_audio_destroy(G.audio);
    eb_win_text_free(&G.text);
    free_canvas();
    return (int)msg.wParam;
}
