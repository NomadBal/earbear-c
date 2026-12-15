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
#include "bear.h"
#include "export.h"
#include "hotkeys.h"
#include "log.h"
#include "panel.h"
#include "paths.h"
#include "settings.h"
#include "smtc.h"
#include "duck.h"
#include "pomo_win.h"
#include <mmsystem.h>
#include "tray.h"
#include "view.h"
#include "win_text.h"

#define TIMER_TICK 1
#define TIMER_ANIM 2
#define MAX_FX 16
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
    int cw, ch;                             /* canvas size = logical client size (EB_VIEW_W, plus EB_PANEL_W while a panel is open) */
    eb_win_text text;
    double scale;                           /* window client width / cw */
    eb_hit hits[MAX_HITS];
    int n_hits;
    int mini, vol_x0, vol_x1;               /* compact view; the volume track under the mouse press (logical x) */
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
    int resizing_self, keep_state;
    int need_render;
    double last_media;
    /* side panel */
    int panel, scroll, log_scroll, edit_kind;       /* EB_PANEL_*, scroll in px, first changelog line, 0 sleep clock / 1 cue clock */
    unsigned open;
    int advx, panel_h, drag_slider, slider_x0;
    /* the timer panel (left): its own picture, hits and scroll; while it is open the window is 440 px wider on the left */
    struct { double pos, vel; int target, moving; } sc[2];   /* smooth scroll of the right (0) and left (1) panel: spring towards the wheel's target */
    int left, lscroll, lpanel_h, left_shift;         /* left_shift: how far the window really moved when the panel opened (the screen edge can stop it) */
    eb_hit lhits[300];
    int n_lhits;
    HBITMAP ldib;
    void *lbits;
    int ldib_h;
    HBITMAP fdib, old_bmp2;                 /* the finished picture (left panel + canvas) while the left panel is open */
    void *fbits;
    int fdib_w, fdib_h;
    HDC mem2;
    double lgrow_t0;
    int edit_field;                         /* edit_kind 2: which timer number the box types */
    int dlg_kind;                           /* the question inside the window: 0 delete a user preset, 1 overwrite a timer preset */
    int pomo_sec;                           /* the second the timer showed last, to redraw once a second */
    int grow_arm, lgrow_arm;                /* the opening animation of a panel starts after its first drawing, which can take longer than the animation */
    int dev_paused;                         /* paused because the output device changed; resumes when that device is back */
    unsigned resume_hash;
    uint8_t *xprev;                         /* picture shown just before a click or a move, for the quick cross-fade */
    size_t xprev_cap;
    int xprev_w, xprev_h;
    double xf_t0;
    int view_switch;                        /* the next fit_window moves the window to the place of the view just entered */
    int hover_key;                          /* what the pointer was over at the last redraw (see on_mousemove) */
    uint64_t pkey, lkey;                    /* what each panel picture was drawn from (see panel_key) */
    char pomo_clock[16];
    eb_hit phits[400];
    int n_phits;
    HBITMAP pdib;
    void *pbits;
    int pdib_h;
    char *log_text;
    char about[4][300];
    /* animations */
    struct { eb_hit r; int panel; double t0; } fx[MAX_FX];
    int n_fx;
    double sqv[EB_BANDS + 1], last_anim;      /* squash of the knobs, 0..1 */
    double grow_t0; int grow_oy;               /* panel growing out of its button (t0 = 0: not running) */
    double egg_t0, egg_last; int egg_clicks;   /* easter egg */
    unsigned char egg_buf[EB_LOGO_SIZE * EB_LOGO_SIZE * 4];
    int anim_on, egg_hole;                     /* egg_hole: the last full render left the logo out, so the egg can be pasted alone */
    int cfg_dirty;
    double cfg_t;                           /* time of the last write to disk */
} state;

static state G;

static int lw(void) { return G.left && !G.mini ? EB_PANEL_W : 0; }           /* width of the timer panel while it is open */
static int tw(void) { return G.cw + lw(); }                                   /* width of everything in the window */

static double spring(double t);
static void redraw(void);
static void anim_kick(void);

/* Smooth scroll: the wheel sets a target and the panel follows it like a spring with a little overshoot (damping 0.65: about 7%). */
static void scroll_reset(int i) { G.sc[i].pos = G.sc[i].vel = 0.0; G.sc[i].target = 0; G.sc[i].moving = 0; }

static void scroll_wheel(int i, int delta, int max)
{
    int t;
    if (!G.sc[i].moving) {                                  /* start from what is shown now */
        G.sc[i].pos = i ? G.lscroll : G.scroll;
        G.sc[i].vel = 0.0;
        G.sc[i].target = (int)G.sc[i].pos;
    }
    t = G.sc[i].target - (int)(40 * delta / 120.0);
    G.sc[i].target = t > max ? max : (t < 0 ? 0 : t);
    G.sc[i].moving = 1;
}

/* one frame; returns the pixel offset to show */
static int scroll_step(int i, double dt, int max)
{
    const double w = 24.0, z = 0.65;
    double *p = &G.sc[i].pos, *v = &G.sc[i].vel;
    int n;
    if (max < 0) max = 0;
    if (G.sc[i].target > max) G.sc[i].target = max;
    if (G.sc[i].moving) {
        dt = dt < 0.0 ? 0.0 : (dt > 0.05 ? 0.05 : dt);
        for (n = 0; n < 3; n++) {
            double h = dt / 3.0;
            *v += (w * w * (G.sc[i].target - *p) - 2.0 * z * w * *v) * h;
            *p += *v * h;
        }
        if (fabs(*p - G.sc[i].target) < 0.4 && fabs(*v) < 6.0) {
            *p = G.sc[i].target;
            *v = 0.0;
            G.sc[i].moving = 0;
        }
    }
    return (int)lround(*p < 0.0 ? 0.0 : (*p > max ? max : *p));
}

static double now_s(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)G.freq.QuadPart;
}

static COLORREF cref(eb_rgb c) { return RGB(c.r, c.g, c.b); }
static const eb_theme *theme(void) { return G.prefs.theme_mode == 2 ? &EB_THEME_OLED : (G.prefs.light ? &EB_THEME_LIGHT : &EB_THEME_DARK); }

/* theme_mode 3 follows the Windows app mode (read only) */
static void resolve_theme(void)
{
    if (G.prefs.theme_mode == 3) {
        DWORD v = 0, n = sizeof v;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &n) == ERROR_SUCCESS)
            G.prefs.light = v != 0;
        else
            G.prefs.light = 0;
    } else {
        G.prefs.light = G.prefs.theme_mode == 1;
    }
}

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

static int lphit_at(int x, int y)      /* the timer panel: x is negative over it (logical coordinates); returns an index in lhits or -1 */
{
    int i, px, py;
    if (!lw() || x >= 0)
        return -1;
    px = x + lw();
    py = y + G.lscroll;
    for (i = G.n_lhits - 1; i >= 0; i--)
        if (px >= G.lhits[i].x0 && px <= G.lhits[i].x1 && py >= G.lhits[i].y0 && py <= G.lhits[i].y1)
            return i;
    return -1;
}

static int phit_at(int x, int y)       /* x, y in window coordinates; returns an index in phits or -1 */
{
    int i, px, py;
    if (!G.panel || x < EB_VIEW_W)
        return -1;
    px = x - EB_VIEW_W;
    py = y + G.scroll;
    for (i = G.n_phits - 1; i >= 0; i--)
        if (px >= G.phits[i].x0 && px <= G.phits[i].x1 && py >= G.phits[i].y0 && py <= G.phits[i].y1)
            return i;
    return -1;
}

static void build_state(eb_view_state *st)
{
    double now = now_s();
    int h;
    eb_app_view_state(&G.app, now, theme(), st);
    st->hits = G.hits;
    st->mini = G.mini;
    st->max_hits = MAX_HITS;
    st->naming = G.naming;
    if (G.naming) {
        WideCharToMultiByte(CP_UTF8, 0, G.name_buf, -1, G.name_utf8, sizeof G.name_utf8, NULL, NULL);
        st->name_text = G.name_utf8;
    }
    {
        static eb_fx fxv[MAX_FX];
        int i, n = 0;
        for (i = 0; i <= EB_BANDS; i++) {
            double u = G.sqv[i], e = u * u * (3 - 2 * u);
            st->squash_u[i] = floor(8 * e + 0.5) / 8.0;
        }
        for (i = 0; i < G.n_fx; i++)
            if (!G.fx[i].panel) {
                int step = (int)((now - G.fx[i].t0) / 0.3 * 6);
                fxv[n].x0 = G.fx[i].r.x0; fxv[n].y0 = G.fx[i].r.y0; fxv[n].x1 = G.fx[i].r.x1; fxv[n].y1 = G.fx[i].r.y1; fxv[n].step = step;
                n++;
            }
        st->fx = fxv; st->n_fx = n;
    }
    st->sett = G.panel == EB_PANEL_SETT;
    st->about = G.panel == EB_PANEL_ABOUT;
    st->ext = G.panel == EB_PANEL_EXT;
    if (G.dlg_user >= 0) {
        st->dlg_title = G.dlg_kind ? "OVERWRITE PRESET" : "DELETE PRESET";
        st->dlg_text = G.dlg_text;
        st->dlg_yes = G.dlg_kind ? "Overwrite" : "Delete";
    }
    {   /* the Pomodoro timer: the button, and the references in the compact view (only once it has been started) */
        const eb_pomo *pm = &G.prefs.pomo;
        st->timer_open = G.left;
        st->pomo_refs = eb_pomo_active(pm) && (pm->cy.running || pm->cy.index > 0 || eb_cycle_progress_permille(&pm->cy) > 0);
        st->pomo_numbers = pm->show_numbers;
        st->pomo_running = pm->cy.running;
        st->pomo_permille = eb_cycle_progress_permille(&pm->cy);
        st->pomo_phase = eb_pomo_phase_name(eb_cycle_cur_phase(&pm->cy));
        eb_pomo_clock(pm, G.pomo_clock, sizeof G.pomo_clock);
        snprintf(st->pomo_clock, sizeof st->pomo_clock, "%s", G.pomo_clock);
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

/* Fits the window to the picture. dx moves the left edge: the timer panel opens and closes on the left, so the player stays where it was. */
static int fit_window(int dx)
{
    RECT r, wr;
    int w, h, x, y;
    DWORD style = (DWORD)GetWindowLongPtrW(G.hwnd, GWL_STYLE), ex = (DWORD)GetWindowLongPtrW(G.hwnd, GWL_EXSTYLE);
    if (IsIconic(G.hwnd) || IsZoomed(G.hwnd))
        return 0;
    r.left = 0; r.top = 0;
    r.right = (int)(tw() * G.scale + 0.5);
    r.bottom = (int)(G.ch * G.scale + 0.5);
    AdjustWindowRectEx(&r, style, FALSE, ex);
    w = r.right - r.left;
    h = r.bottom - r.top;
    GetWindowRect(G.hwnd, &wr);
    x = wr.left + dx;
    y = wr.top;
    if (G.view_switch) {                                        /* compact <-> full: the view goes where it was last left */
        G.view_switch = 0;
        if (G.mini ? G.prefs.has_mini : G.prefs.has_pos) {
            x = G.mini ? G.prefs.mini_x : G.prefs.win_x;
            y = G.mini ? G.prefs.mini_y : G.prefs.win_y;
        }
    }
    {                                                           /* the whole window stays on the screen */
        MONITORINFO mi;
        POINT pt = {x + w / 2, y + 20};
        mi.cbSize = sizeof mi;
        if (GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi)) {
            if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
            if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
            if (x < mi.rcWork.left) x = mi.rcWork.left;
            if (y < mi.rcWork.top) y = mi.rcWork.top;
        }
    }
    G.resizing_self = 1;
    SetWindowPos(G.hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    G.resizing_self = 0;
    return x - wr.left;                                         /* how far the left edge really moved */
}

static void build_panel_state(eb_panel_state *ps, int main_h, int kind)
{
    const eb_app *a = &G.app;
    const eb_prefs *p = &G.prefs;
    memset(ps, 0, sizeof *ps);
    ps->th = theme();
    ps->kind = kind;
    eb_panel_timer_view(&p->pomo, &ps->tm);
    ps->open = G.open;
    ps->advx = G.advx;
    ps->main_h = main_h;
    ps->focus_f = a->focus_f; ps->focus_slope = a->focus_slope; ps->spread = a->width;
    ps->cycle = a->cycle; ps->cycle_every = a->cycle_every; ps->tape_mode = a->tape_mode;
    ps->anim = a->anim; ps->bin = a->bin; ps->sw = a->sw; ps->rh = a->rh;
    ps->cue_on = a->cue_on;
    ps->cue_secs = a->cue_on ? (int)ceil(a->cue_every_min * 60.0 - a->cue_acc) : a->cue_every_min * 60;
    ps->chime_kind = a->chime_kind; ps->playing = a->playing;
    ps->theme_light = p->theme_mode; ps->autostart = p->autostart; ps->tray = p->tray; ps->topmost = p->topmost;
    ps->fade = a->fade_on; ps->media = p->media_keys; ps->duck = a->duck; ps->pause_dev = p->pause_dev; ps->awake = p->awake; ps->wind = a->wind_on;
    ps->hotkey = p->hotkey; ps->export_min = p->export_min; ps->debug = p->debug;
    ps->version = EB_VERSION;
    {
        int i;
        for (i = 0; i < 4; i++)
            ps->about_lines[i] = G.about[i];
        ps->n_about = 4;
    }
    {
        static eb_fx pfx[MAX_FX];
        int i, n = 0;
        double now = now_s();
        for (i = 0; i < G.n_fx; i++)
            if (G.fx[i].panel == (kind == EB_PANEL_TIMER ? 2 : 1)) {
                pfx[n].x0 = G.fx[i].r.x0; pfx[n].y0 = G.fx[i].r.y0; pfx[n].x1 = G.fx[i].r.x1; pfx[n].y1 = G.fx[i].r.y1;
                pfx[n].step = (int)((now - G.fx[i].t0) / 0.3 * 6);
                n++;
            }
        ps->fx = pfx; ps->n_fx = n;
        {
            double g0 = kind == EB_PANEL_TIMER ? G.lgrow_t0 : G.grow_t0;
            if (g0 > 0) {
                ps->growing = 1;
                ps->grow_e = spring(now - g0);
                ps->grow_oy = kind == EB_PANEL_TIMER ? 340 : G.grow_oy;
            }
        }
        if (kind != EB_PANEL_TIMER) {   /* while the egg plays the panel is drawn without the bear; the live frames are pasted over it (see egg_fast) */
            static unsigned char blank[EB_LOGO_SIZE * EB_LOGO_SIZE * 4];
            ps->egg = G.egg_t0 > 0 ? blank : NULL;
            G.egg_hole = G.egg_t0 > 0;
        }
    }
    ps->log_text = G.log_text;
    ps->log_scroll = G.log_scroll;
    ps->hits = kind == EB_PANEL_TIMER ? G.lhits : G.phits;
    ps->max_hits = kind == EB_PANEL_TIMER ? 300 : 400;
}

static void fill_about(void)
{
    char dev[200];
    wchar_t dir[EB_PATH_MAX];
    char dir8[EB_PATH_MAX * 3] = "n/a";
    eb_audio_device_name(G.audio, dev, sizeof dev);
    snprintf(G.about[0], sizeof G.about[0], "Engine: 10-band spectral synthesis, %d Hz", eb_audio_rate());
    snprintf(G.about[1], sizeof G.about[1], "Output: %s @ %d Hz", dev, eb_audio_rate());
    snprintf(G.about[2], sizeof G.about[2], "C, Win32, GDI, WASAPI");
    if (!eb_paths_dir(dir))
        WideCharToMultiByte(CP_UTF8, 0, dir, -1, dir8, sizeof dir8, NULL, NULL);
    snprintf(G.about[3], sizeof G.about[3], "Data: %s", dir8);
}

/* a panel picture (440 px wide, h tall) in *dib; recreated only when the height changes */
static int make_panel_dib(HBITMAP *dib, void **bits, int *cur_h, int h)
{
    BITMAPINFO bi;
    if (*dib && *cur_h == h)
        return 0;
    if (*dib)
        DeleteObject(*dib);
    *dib = NULL; *bits = NULL;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = EB_PANEL_W;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    *dib = CreateDIBSection(G.mem, &bi, DIB_RGB_COLORS, bits, NULL, 0);
    *cur_h = h;
    return *dib && *bits ? 0 : 1;
}

/* A panel is drawn again only when what it shows has changed: drawing one takes 30 to 130 ms, and the window is redrawn on every mouse move. */
static uint64_t fnv(const void *p, size_t n, uint64_t h)
{
    const unsigned char *b = (const unsigned char *)p;
    size_t i;
    for (i = 0; i < n; i++)
        h = (h ^ b[i]) * 1099511628211ULL;
    return h;
}

static uint64_t panel_key(const eb_panel_state *ps, HBITMAP dib, int total)
{
    eb_panel_state t = *ps;
    uint64_t h = 1469598103934665603ULL;
    int i;
    t.hits = NULL; t.n_hits = 0; t.max_hits = 0; t.fx = NULL;
    t.growing = 0; t.grow_e = 0; t.grow_oy = 0;             /* the opening animation is applied afterwards, on the picture */
    h = fnv(&t, sizeof t, h);
    if (ps->fx && ps->n_fx > 0)
        h = fnv(ps->fx, (size_t)ps->n_fx * sizeof *ps->fx, h);
    for (i = 0; i < ps->n_about; i++)
        if (ps->about_lines[i]) h = fnv(ps->about_lines[i], strlen(ps->about_lines[i]), h);
    if (ps->log_text) h = fnv(ps->log_text, strlen(ps->log_text), h);
    h = fnv(&dib, sizeof dib, h);
    return fnv(&total, sizeof total, h);
}

static int make_pdib(int h) { return make_panel_dib(&G.pdib, &G.pbits, &G.pdib_h, h); }

/* the finished picture while the left panel is open: w x h, in its own device context */
static int make_fdib(int w, int h)
{
    BITMAPINFO bi;
    if (G.fdib && G.fdib_w == w && G.fdib_h == h)
        return 0;
    if (G.fdib) {
        SelectObject(G.mem2, G.old_bmp2);
        DeleteObject(G.fdib);
    }
    G.fdib = NULL; G.fbits = NULL;
    if (!G.mem2)
        G.mem2 = CreateCompatibleDC(G.mem);
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    G.fdib = CreateDIBSection(G.mem, &bi, DIB_RGB_COLORS, &G.fbits, NULL, 0);
    if (!G.fdib || !G.fbits || !G.mem2) {
        G.fdib = NULL;
        return 1;
    }
    G.old_bmp2 = (HBITMAP)SelectObject(G.mem2, G.fdib);
    G.fdib_w = w; G.fdib_h = h;
    return 0;
}

/* ---- animations: one 16 ms timer runs while anything moves ---- */
static int anim_busy(void)
{
    int i;
    if (G.n_fx || G.grow_t0 > 0 || G.lgrow_t0 > 0 || G.egg_t0 > 0 || G.sc[0].moving || G.sc[1].moving || G.xf_t0 > 0)
        return 1;
    for (i = 0; i <= EB_BANDS; i++)
        if (G.sqv[i] > 0.0)
            return 1;
    return G.drag_band >= 0 || G.drag_vol;
}

static void anim_kick(void)
{
    if (!G.anim_on && G.hwnd) {
        G.anim_on = 1;
        G.last_anim = now_s();
        timeBeginPeriod(1);
        SetTimer(G.hwnd, TIMER_ANIM, 16, NULL);
    }
}

/* the panel frame: an under-damped spring (damping 0.5, 16 rad/s): quick, with a small bounce, settled in 0.6 s */
static double spring(double t)
{
    const double z = 0.5, w = 16.0, wd = w * sqrt(1 - z * z);
    t *= 2.4;                                   /* the 0.6 s curve played in 0.25 s */
    return 1.0 - exp(-z * w * t) * (cos(wd * t) + z / sqrt(1 - z * z) * sin(wd * t));
}
#define GROW_SECS 0.25

static void spawn_fx(const eb_hit *h, int panel)
{
    if (h->x1 - h->x0 > 300 || h->y1 - h->y0 > 80 || h->x1 <= h->x0)
        return;
    if (G.n_fx >= MAX_FX)
        memmove(&G.fx[0], &G.fx[1], sizeof G.fx[0] * (MAX_FX - 1)), G.n_fx = MAX_FX - 1;
    G.fx[G.n_fx].r = *h;
    G.fx[G.n_fx].panel = panel;
    G.fx[G.n_fx].t0 = now_s();
    G.n_fx++;
    anim_kick();
}

/* One frame of the easter egg without redrawing the whole window: the frame is blended over the panel image (drawn without the bear). */
static int egg_fast(void)
{
    int i, x, y, x0, y0, w = G.cw;
    if (!G.egg_hole || !G.bits || !G.pbits)
        return 0;
    for (i = 0; i < G.n_phits; i++)
        if (G.phits[i].kind == EB_PH_LOGO)
            break;
    if (i >= G.n_phits)
        return 0;
    x0 = G.phits[i].x0;
    y0 = G.phits[i].y0;
    for (y = 0; y < EB_LOGO_SIZE; y++) {
        int py = y0 + y, wy = py - G.scroll;
        if (py < 0 || py >= G.panel_h || wy < 0 || wy >= G.ch)
            continue;
        for (x = 0; x < EB_LOGO_SIZE; x++) {
            const unsigned char *s = G.egg_buf + ((size_t)y * EB_LOGO_SIZE + x) * 4;
            const unsigned char *bg = (const unsigned char *)G.pbits + ((size_t)py * EB_PANEL_W + x0 + x) * 4;
            unsigned char *d = (unsigned char *)G.bits + ((size_t)wy * w + EB_VIEW_W + x0 + x) * 4;
            int a = s[3];
            d[0] = (unsigned char)((bg[0] * (255 - a) + s[2] * a + 127) / 255);
            d[1] = (unsigned char)((bg[1] * (255 - a) + s[1] * a + 127) / 255);
            d[2] = (unsigned char)((bg[2] * (255 - a) + s[0] * a + 127) / 255);
        }
    }
    return 1;
}

static void anim_step(void)
{
    double now = now_s(), dt = now - G.last_anim;
    int i, k, held = G.drag_band >= 0 ? G.drag_band : (G.drag_vol ? EB_BANDS : -1);
    G.last_anim = now;
    for (i = 0; i <= EB_BANDS; i++) {           /* knobs flatten in 0.12 s while held and round out in 0.18 s */
        if (i == held) G.sqv[i] = fmin(1.0, G.sqv[i] + dt / 0.12);
        else G.sqv[i] = fmax(0.0, G.sqv[i] - dt / 0.18);
    }
    for (i = 0, k = 0; i < G.n_fx; i++)
        if (now - G.fx[i].t0 < 0.3)
            G.fx[k++] = G.fx[i];
    G.n_fx = k;
    if (G.sc[0].moving) G.scroll = scroll_step(0, dt, G.panel_h - G.ch);
    if (G.sc[1].moving) G.lscroll = scroll_step(1, dt, G.lpanel_h - G.ch);
    if (G.grow_t0 > 0 && now - G.grow_t0 >= GROW_SECS)
        G.grow_t0 = 0;
    if (G.lgrow_t0 > 0 && now - G.lgrow_t0 >= GROW_SECS)
        G.lgrow_t0 = 0;
    if (G.egg_t0 > 0) {
        if (now - G.egg_t0 >= EB_EGG_SECS) { G.egg_t0 = 0; G.egg_hole = 0; G.need_render = 1; }       /* the plain logo is drawn again */
        else eb_bear_frame(G.egg_buf, EB_LOGO_SIZE, now - G.egg_t0);
    }
    if (G.egg_t0 > 0 && !G.n_fx && G.grow_t0 <= 0 && G.lgrow_t0 <= 0 && !G.need_render && egg_fast()) {
        InvalidateRect(G.hwnd, NULL, FALSE);
    } else {
        redraw();
    }
    if (!anim_busy()) {
        KillTimer(G.hwnd, TIMER_ANIM);
        timeEndPeriod(1);
        G.anim_on = 0;
    }
}

static void render_inner(void);

/* With the debug option on, a redraw that takes 30 ms or more is written to the log. */
/* Quick cross-fade: a click or a move leaves the picture shown just before it, and the next frames blend from it to the new one (0.09 s,
 * about 5 frames at 60 fps). Blending is skipped while something else moves (panel opening, easter egg, scrolling). */
#define XF_SECS 0.07
#define XF_START 0.45                      /* how much of the old picture is still there at the first frame: a light touch, not a ghost */

static uint8_t *final_bits(int *w)
{
    if (lw() && G.fdib) { *w = G.cw + EB_PANEL_W; return (uint8_t *)G.fbits; }
    *w = G.cw;
    return (uint8_t *)G.bits;
}

/* bars and the volume change under the pointer all the time: a fade on top of them looks like a ghost */
static int continuous_at(int lx, int ly)
{
    int i;
    for (i = G.n_hits - 1; i >= 0; i--)
        if (lx >= G.hits[i].x0 - 70 && lx <= G.hits[i].x1 + 100 && ly >= G.hits[i].y0 - 8 && ly <= G.hits[i].y1 + 8 &&
            (G.hits[i].kind == EB_HIT_VOL || (G.hits[i].kind == EB_HIT_BAND && lx >= G.hits[i].x0 && lx <= G.hits[i].x1 && ly >= G.hits[i].y0 && ly <= G.hits[i].y1)))
            return 1;
    return 0;
}

static void xfade_begin(void)
{
    int w;
    uint8_t *src = G.dib || G.fdib ? final_bits(&w) : NULL;
    size_t n;
    if (!src || G.ch <= 0 || G.grow_t0 > 0 || G.lgrow_t0 > 0 || G.egg_t0 > 0)
        return;
    n = (size_t)w * (size_t)G.ch * 4;
    if (G.xprev_cap < n) {
        uint8_t *nb = (uint8_t *)realloc(G.xprev, n);
        if (!nb)
            return;
        G.xprev = nb;
        G.xprev_cap = n;
    }
    memcpy(G.xprev, src, n);
    G.xprev_w = w;
    G.xprev_h = G.ch;
    G.xf_t0 = now_s();
    anim_kick();
}

static void xfade_apply(void)
{
    int w, e;
    size_t i, n;
    uint8_t *dst;
    double t;
    if (G.xf_t0 <= 0)
        return;
    t = (now_s() - G.xf_t0) / XF_SECS;
    dst = final_bits(&w);
    if (t >= 1.0 || !G.xprev || w != G.xprev_w || G.ch != G.xprev_h || G.grow_t0 > 0 || G.lgrow_t0 > 0 || G.egg_t0 > 0 || G.sc[0].moving || G.sc[1].moving) {
        G.xf_t0 = 0;
        return;
    }
    e = (int)((1.0 - XF_START * (1.0 - t * t * (3.0 - 2.0 * t))) * 256.0);       /* weight of the NEW picture */
    n = (size_t)w * (size_t)G.ch * 4;
    for (i = 0; i < n; i++) {
        int p = G.xprev[i], c = dst[i];
        dst[i] = (uint8_t)(p + (((c - p) * e) >> 8));
    }
}

static void render(void)
{
    ULONGLONG t0 = GetTickCount64(), dt;
    if (G.grow_arm && G.grow_t0 > 0) G.grow_t0 = now_s();
    if (G.lgrow_arm && G.lgrow_t0 > 0) G.lgrow_t0 = now_s();
    render_inner();
    if (G.grow_arm) { if (G.grow_t0 > 0) G.grow_t0 = now_s(); G.grow_arm = 0; }        /* count from the end of the first drawing */
    if (G.lgrow_arm) { if (G.lgrow_t0 > 0) G.lgrow_t0 = now_s(); G.lgrow_arm = 0; }
    xfade_apply();
    dt = GetTickCount64() - t0;
    if (G.prefs.debug && dt >= 30)
        eb_log("slow redraw: %lu ms", (unsigned long)dt);
}

static void render_inner(void)
{
    eb_view_state st;
    eb_canvas *cv;
    int h, w;
    build_state(&st);
    h = eb_view_height(&G.text.ops, &st);
    if (h <= 0)
        return;
    w = G.mini ? EB_MINI_W : EB_VIEW_W + (G.panel ? EB_PANEL_W : 0);
    if (!G.dib || G.ch != h || G.cw != w) {
        int old = G.ch;
        if (make_canvas(w, h))
            return;
        if (old && G.hwnd)
            fit_window(0);
    }
    cv = eb_cv_attach(w, h, (uint8_t *)G.bits, &G.text.ops);
    if (!cv)
        return;
    eb_view_player(cv, &st);
    G.n_hits = st.n_hits;
    eb_cv_free(cv);
    if (G.panel && !G.mini) {
        eb_panel_state ps;
        eb_canvas *pcv;
        int total, y, maxs;
        build_panel_state(&ps, h, G.panel);
        total = eb_panel_height(&G.text.ops, &ps);
        if (total > 0 && !make_pdib(total)) {
            uint64_t key = panel_key(&ps, G.pdib, total);
            if (key != G.pkey) {
                HGDIOBJ prev = SelectObject(G.mem, G.pdib);       /* the text backend draws into the bitmap selected in the DC */
                pcv = eb_cv_attach(EB_PANEL_W, total, (uint8_t *)G.pbits, &G.text.ops);
                if (pcv) {
                    eb_panel_draw(pcv, &ps);
                    eb_cv_free(pcv);
                }
                GdiFlush();
                SelectObject(G.mem, prev);
                G.n_phits = ps.n_hits;
                G.pkey = key;
            }
            G.panel_h = total;
            maxs = total - h;
            if (G.scroll > maxs) G.scroll = maxs;
            if (G.scroll < 0) G.scroll = 0;
            for (y = 0; y < h; y++)
                memcpy((uint8_t *)G.bits + ((size_t)y * w + EB_VIEW_W) * 4, (uint8_t *)G.pbits + ((size_t)(y + G.scroll) * EB_PANEL_W) * 4, (size_t)EB_PANEL_W * 4);
            if (ps.growing && (pcv = eb_cv_attach(w, h, (uint8_t *)G.bits, &G.text.ops)) != NULL) {
                eb_panel_grow_mask(pcv, &ps, EB_VIEW_W, -G.scroll, total);
                eb_cv_free(pcv);
            }
        }
    }
    if (G.egg_t0 > 0 && G.panel == EB_PANEL_ABOUT)
        egg_fast();                                       /* the panel was drawn without the bear: put the live frame in */
    if (lw()) {                                           /* the timer panel, left of everything: drawn on its own, then joined to the canvas */
        eb_panel_state ps;
        eb_canvas *pcv;
        int total, y, fw = G.cw + EB_PANEL_W;
        build_panel_state(&ps, h, EB_PANEL_TIMER);
        total = eb_panel_height(&G.text.ops, &ps);
        if (total > 0 && !make_panel_dib(&G.ldib, &G.lbits, &G.ldib_h, total) && !make_fdib(fw, h)) {
            uint64_t key = panel_key(&ps, G.ldib, total);
            if (key != G.lkey) {
                HGDIOBJ prev = SelectObject(G.mem, G.ldib);
                pcv = eb_cv_attach(EB_PANEL_W, total, (uint8_t *)G.lbits, &G.text.ops);
                if (pcv) {
                    eb_panel_draw(pcv, &ps);
                    eb_cv_free(pcv);
                }
                GdiFlush();
                SelectObject(G.mem, prev);
                G.n_lhits = ps.n_hits;
                G.lkey = key;
            }
            G.lpanel_h = total;
            if (G.lscroll > total - h) G.lscroll = total - h;
            if (G.lscroll < 0) G.lscroll = 0;
            for (y = 0; y < h; y++) {
                memcpy((uint8_t *)G.fbits + (size_t)y * fw * 4, (uint8_t *)G.lbits + (size_t)(y + G.lscroll) * EB_PANEL_W * 4, (size_t)EB_PANEL_W * 4);
                memcpy((uint8_t *)G.fbits + ((size_t)y * fw + EB_PANEL_W) * 4, (uint8_t *)G.bits + (size_t)y * G.cw * 4, (size_t)G.cw * 4);
            }
            if (ps.growing && (pcv = eb_cv_attach(fw, h, (uint8_t *)G.fbits, &G.text.ops)) != NULL) {
                eb_panel_grow_mask(pcv, &ps, 0, -G.lscroll, total);
                eb_cv_free(pcv);
            }
        }
    }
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
    {
        HDC src = lw() && G.fdib ? G.mem2 : G.mem;                  /* with the left panel open the finished picture is the joined one */
        int w = lw() && G.fdib ? G.cw + EB_PANEL_W : G.cw;
        if (rc.right == w && rc.bottom == G.ch) {
            BitBlt(dc, 0, 0, w, G.ch, src, 0, 0, SRCCOPY);
        } else {
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, NULL);
            StretchBlt(dc, 0, 0, rc.right, rc.bottom, src, 0, 0, w, G.ch, SRCCOPY);
        }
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
    *lx = (int)((double)px * tw() / rc.right) - lw();          /* negative over the timer panel */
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
    p.duck_media = G.app.duck && G.app.playing && eb_duck_active();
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

/* The media session follows the media keys option; its commands are the headphones' play, pause and stop. */
static void sync_smtc(void)
{
    if (G.prefs.media_keys) {
        if (!eb_smtc_active()) {
            long hr = eb_smtc_start(G.hwnd);
            if (hr)
                eb_log("media session could not start, HRESULT 0x%08lx; the headphone buttons will not reach EarBear", (unsigned long)hr);
        }
    } else {
        eb_smtc_stop();
    }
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
    char suggest[128];
    eb_export_job job;
    int i;
    if (eb_export_running()) {
        say("An export is already running: wait for it to finish", 5, 1);
        return;
    }
    if (eb_app_export_name(&G.app, G.prefs.export_min, suggest, sizeof suggest))
        MultiByteToWideChar(CP_UTF8, 0, suggest, -1, path, ARRAYSIZE(path));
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
        m = G.edit_kind == 2 ? atoi(u) : eb_parse_minutes(u);
        if (G.edit_kind == 2) {
            if (m < 1) say("Type a whole number, 1 or more", 4, 1);
            else { eb_pomo_set_field(&G.prefs.pomo, G.edit_field, m); save_settings(); }
        } else if (m < 1 && G.edit_kind == 1) {
            say("Time not understood. Try 30, 1:30 or 2h", 5, 1);
        } else if (m < 1) {
            snprintf(G.msg_buf, sizeof G.msg_buf, "%s", EB_TIME_HELP);
            G.msg_until = now_s() + 8.0;
        } else if (G.edit_kind == 1) {
            G.app.cue_every_min = m > 720 ? 720 : m;
            G.app.cue_acc = 0.0;
            save_settings();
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
    x = (int)((hh->x0 + (G.edit_kind == 2 ? 0 : lw())) * G.scale); y = (int)(hh->y0 * G.scale);
    w = (int)((hh->x1 - hh->x0) * G.scale); h = (int)((hh->y1 - hh->y0) * G.scale);
    G.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_CENTER | ES_AUTOHSCROLL, x, y, w, h, G.hwnd, NULL, G.inst, NULL);
    if (!G.edit)
        return;
    SendMessageW(G.edit, WM_SETFONT, (WPARAM)G.text.font[EB_FONT_VAL], TRUE);
    SendMessageW(G.edit, EM_LIMITTEXT, 12, 0);
    G.edit_proc = (WNDPROC)SetWindowLongPtrW(G.edit, GWLP_WNDPROC, (LONG_PTR)edit_proc);
    {
        int mm = G.edit_kind == 1 ? G.app.cue_every_min : G.app.sleep_minutes;
        if (G.edit_kind == 2)
            swprintf(init, ARRAYSIZE(init), L"%d", eb_pomo_field(&G.prefs.pomo, G.edit_field));
        else
            swprintf(init, ARRAYSIZE(init), L"%d:%02d", mm / 60, mm % 60);
    }
    SetWindowTextW(G.edit, init);
    SendMessageW(G.edit, EM_SETSEL, 0, -1);
    SetFocus(G.edit);
}

/* The timer panel opens on the left: the window grows to the left by 440 px, so the player stays where it is. */
static void set_left(int on)
{
    if (on && G.mini)
        on = 0;
    if (on == G.left)
        return;
    if (G.edit)
        end_edit(0);
    G.left = on;
    G.lscroll = 0;
    scroll_reset(1);
    G.lgrow_t0 = on ? now_s() : 0;
    G.lgrow_arm = on;
    G.need_render = 1;
    render();                                                   /* the new picture (player + panel) is ready before the window moves: the player stays put */
    if (on)
        G.left_shift = fit_window(-EB_PANEL_W);
    else
        fit_window(-G.left_shift);                              /* back to where the window was */
    if (on)
        anim_kick();
    redraw();
}

static void toggle_panel(int kind)
{
    if (G.mini)
        return;
    G.panel = G.panel == kind ? EB_PANEL_NONE : kind;   /* the open panel's own button closes it completely (decision 7) */
    G.scroll = 0;
    scroll_reset(0);
    G.egg_t0 = 0;
    if (G.panel) {
        G.grow_t0 = now_s();
        G.grow_arm = 1;
        G.grow_oy = kind == EB_PANEL_EXT ? 346 : 30;
        anim_kick();
    } else {
        G.grow_t0 = 0;
    }
    if (G.panel == EB_PANEL_ABOUT) {
        G.log_scroll = 0;
        fill_about();
    }
    if (G.edit)
        end_edit(0);
}

/* The compact view: the window becomes 360 x 92 (client), no panel; "always on top: Compact" floats it only while it is shown. */
static void apply_topmost(void);
static void set_mini(int on)
{
    if (on == G.mini)
        return;
    if (G.edit)
        end_edit(0);
    if (on && G.left)
        set_left(0);
    G.mini = on;
    G.view_switch = 1;
    if (on) {
        G.panel = EB_PANEL_NONE;
        G.egg_t0 = 0;
        G.grow_t0 = 0;
        cancel_name();
    }
    G.need_render = 1;
    apply_topmost();
    redraw();
}

static void apply_topmost(void)
{
    int top = G.prefs.topmost == 1 || (G.prefs.topmost == 2 && G.mini);
    SetWindowPos(G.hwnd, top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (G.prefs.debug)
        eb_log("always on top: wanted %d, window has %d (mode %d, compact %d)", top, (GetWindowLongW(G.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0, G.prefs.topmost, G.mini);
}

static void set_autostart(int on)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS) {
        say("Could not change the start with Windows entry", 5, 1);
        return;
    }
    if (on) {
        wchar_t exe[MAX_PATH + 2], q[MAX_PATH + 4];
        DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            swprintf(q, ARRAYSIZE(q), L"\"%ls\"", exe);
            RegSetValueExW(k, L"EarBear", 0, REG_SZ, (const BYTE *)q, (DWORD)((wcslen(q) + 1) * sizeof(wchar_t)));
        }
    } else {
        RegDeleteValueW(k, L"EarBear");
    }
    RegCloseKey(k);
}

static void copy_info(void)
{
    char text[1500];
    wchar_t w[1500];
    HGLOBAL g;
    int n;
    snprintf(text, sizeof text, "EarBear %s\r\n%s\r\n%s\r\n%s\r\n%s", EB_VERSION, G.about[0], G.about[1], G.about[2], G.about[3]);
    n = MultiByteToWideChar(CP_UTF8, 0, text, -1, w, ARRAYSIZE(w));
    if (n <= 0 || !OpenClipboard(G.hwnd))
        return;
    EmptyClipboard();
    g = GlobalAlloc(GMEM_MOVEABLE, (size_t)n * sizeof(wchar_t));
    if (g) {
        void *p = GlobalLock(g);
        if (p) {
            memcpy(p, w, (size_t)n * sizeof(wchar_t));
            GlobalUnlock(g);
            if (!SetClipboardData(CF_UNICODETEXT, g))
                GlobalFree(g);
        } else {
            GlobalFree(g);
        }
    }
    CloseClipboard();
    say("Copied", 3, 0);
}

static void open_path(int which)
{
    wchar_t p[EB_PATH_MAX];
    if (which == 0) {
        if (eb_paths_file(L"earbear.log", p) || GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) {
            say("There is no log yet", 3, 1);
            return;
        }
    } else if (which == 1) {
        if (eb_paths_dir(p))
            return;
        eb_paths_ensure();
    } else {
        DWORD n = GetModuleFileNameW(NULL, p, EB_PATH_MAX);
        wchar_t *sl;
        if (n == 0 || n >= EB_PATH_MAX)
            return;
        sl = wcsrchr(p, L'\\');
        if (sl)
            *sl = 0;
    }
    ShellExecuteW(G.hwnd, L"open", p, NULL, NULL, SW_SHOWNORMAL);
}

static void anim_changed(void)
{
    G.app.n_dips = 0;
    memset(G.app.mod, 0, sizeof G.app.mod);
    G.app.dirty = 1;
}

/* A phase ended: a sound, and a bubble from the tray icon (it also tells you when the window is hidden). */
static void pomo_phase_done(eb_phase done)
{
    eb_pomo *p = &G.prefs.pomo;
    static const wchar_t *const body[3] = {L"Focus session done. Time for a break.", L"Break over. Back to focus.", L"Long break over. Back to focus."};
    eb_pomo_sound_stop();
    eb_pomo_sound_play(p->sound, p->sound_repeat && !p->cy.cfg.auto_next && !p->cy.running);
    eb_tray_balloon(G.hwnd, L"EarBear timer", body[done]);
    G.app.dirty = 1;
}

/* One press on the timer panel or on the compact view's timer. */
static void pomo_act(int what)
{
    eb_pomo *p = &G.prefs.pomo;
    switch (what) {
    case 0: eb_pomo_toggle(p); break;
    case 1: eb_pomo_skip(p); break;
    case 2: eb_pomo_reset(p); break;
    case 3: eb_pomo_defaults(p); break;
    }
    save_settings();
}

static void panel_opt(int opt, int idx)
{
    double now = now_s(), v = eb_opt_value(opt, idx);
    eb_app *a = &G.app;
    switch (opt) {
    case EB_OPT_FOCUS_W: eb_app_set_focus(a, a->focus_f, v, now); break;
    case EB_OPT_SPREAD: a->width = v; break;
    case EB_OPT_PITCH: eb_app_set_tape_mode(a, (int)v, now); break;
    case EB_OPT_CYCLE: eb_app_set_cycle(a, (int)v, now); break;
    case EB_OPT_CYCLE_EVERY: eb_app_set_cycle_every(a, (int)v, now); break;
    case EB_OPT_ANIM_ON: a->anim.on = (int)v; anim_changed(); break;
    case EB_OPT_ANIM_PAT: a->anim.wave = (int)v; anim_changed(); break;
    case EB_OPT_ANIM_DEPTH: a->anim.depth = v; anim_changed(); break;
    case EB_OPT_ANIM_COUNT: a->anim.count = (int)v; anim_changed(); break;
    case EB_OPT_ANIM_SPEED: a->anim.speed = v; anim_changed(); break;
    case EB_OPT_ANIM_DIR:
        if (idx == 0) a->anim.down = !a->anim.down; else a->anim.up = !a->anim.up;
        if (!a->anim.down && !a->anim.up)
            a->anim.down = 1;
        anim_changed();
        break;
    case EB_OPT_BIN_ON: a->bin.on = (int)v; break;
    case EB_OPT_BIN_PRESET: a->bin.on = 1; a->bin.beat = v; break;
    case EB_OPT_CUE_SOUND:
        a->chime_kind = idx;
        eb_audio_set_chime_kind(G.audio, idx);
        if (a->playing) eb_audio_request_chime(G.audio); else say("Start playback to hear the chime", 4, 1);
        break;
    case EB_OPT_SW_ON: a->sw.on = (int)v; break;
    case EB_OPT_RH_ON: a->rh.on = (int)v; break;
    case EB_OPT_RH_PAT: a->rh.pattern = (int)v; break;
    case EB_OPT_THEME: G.prefs.theme_mode = (int)v; resolve_theme(); apply_titlebar(); break;
    case EB_OPT_AUTOSTART: G.prefs.autostart = (int)v; set_autostart((int)v); break;
    case EB_OPT_TRAY: G.prefs.tray = (int)v; sync_tray(); break;
    case EB_OPT_TOPMOST: G.prefs.topmost = (int)v; if (v == 2) set_mini(1); apply_topmost(); break;
    case EB_OPT_FADE: a->fade_on = (int)v; break;
    case EB_OPT_MEDIA: G.prefs.media_keys = (int)v; register_hotkeys(); sync_smtc(); break;
    case EB_OPT_PAUSE_DEV: G.prefs.pause_dev = (int)v; eb_audio_set_pause_on_change(G.audio, (int)v); break;
    case EB_OPT_DUCK: a->duck = (int)v; eb_duck_enable(a->duck); break;
    case EB_OPT_AWAKE: G.prefs.awake = (int)v; keep_awake(); break;
    case EB_OPT_WIND: a->wind_on = (int)v; break;
    case EB_OPT_HOTKEY: G.prefs.hotkey = (int)v; register_hotkeys(); break;
    case EB_OPT_EXPORT_MIN: G.prefs.export_min = (int)v; break;
    case EB_OPT_EXPORT_GO: do_export(); break;
    case EB_OPT_DEBUG: G.prefs.debug = (int)v; break;
    case EB_OPT_POMO_ON: eb_pomo_set_on(&G.prefs.pomo, idx); break;
    case EB_OPT_POMO_AUTO: eb_pomo_set_auto(&G.prefs.pomo, (int)v); break;
    case EB_OPT_POMO_NUMBERS: G.prefs.pomo.show_numbers = (int)v; break;
    case EB_OPT_POMO_SOUND: eb_pomo_set_sound(&G.prefs.pomo, (int)v); eb_pomo_sound_play(G.prefs.pomo.sound, 0); break;      /* a preview */
    case EB_OPT_POMO_REPEAT: G.prefs.pomo.sound_repeat = (int)v; break;
    case EB_OPT_POMO_ACT: pomo_act(idx); return;
    case EB_OPT_POMO_STEP: eb_pomo_step_field(&G.prefs.pomo, idx / 2, (idx & 1 ? 1 : -1) * (GetKeyState(VK_SHIFT) < 0 ? 5 : 1)); break;
    case EB_OPT_POMO_PRESET:
        if (idx & 1) {                                       /* save: asks first, inside the window, because it replaces a preset */
            G.dlg_user = idx / 2;
            G.dlg_kind = 1;
            snprintf(G.dlg_name, sizeof G.dlg_name, "%d", idx / 2);
            snprintf(G.dlg_text, sizeof G.dlg_text, "Replace timer preset %d with the current durations?", idx / 2 + 1);
            return;
        }
        eb_pomo_load_preset(&G.prefs.pomo, idx / 2);
        break;
    case EB_OPT_POMO_TYPE: return;                           /* handled where the hit rectangle is known (press_left) */
    case EB_OPT_ABOUT_TOOL:
        if (idx == 3) copy_info(); else open_path(idx);
        return;
    }
    save_settings();
}

static void slider_set(int id, double t)
{
    double v = eb_slider_value(id, t), now = now_s();
    eb_app *a = &G.app;
    switch (id) {
    case EB_SL_FOCUS_F: eb_app_set_focus(a, v, a->focus_slope, now); break;
    case EB_SL_BIN_CARRIER: a->bin.carrier = v; break;
    case EB_SL_BIN_BEAT: a->bin.beat = v; break;
    case EB_SL_BIN_LEVEL: a->bin.level = v; break;
    case EB_SL_SW_DEPTH: a->sw.depth = v; break;
    case EB_SL_SW_PERIOD: a->sw.period = v; break;
    case EB_SL_RH_RATE: a->rh.bpm = v; break;
    case EB_SL_RH_DENS: a->rh.drops = v; break;
    case EB_SL_RH_TONE: a->rh.tone = v; break;
    case EB_SL_RH_DECAY: a->rh.decay = v; break;
    case EB_SL_RH_LEVEL: a->rh.level = v; break;
    }
    a->dirty = 1;
}

static void press_panel(const eb_hit *h, int px, int py)
{
    (void)py;
    switch (h->kind) {
    case EB_PH_SECTION:
        if (h->a == 100) G.advx = !G.advx; else G.open ^= 1u << h->a;
        G.prefs.open = G.open; G.prefs.advx = G.advx;
        save_settings();
        break;
    case EB_PH_OPT: panel_opt(h->a, h->b); break;
    case EB_PH_SLIDER:
        G.drag_slider = h->a;
        G.slider_x0 = h->x0 + 10;
        slider_set(h->a, (px - EB_VIEW_W - G.slider_x0) / 170.0);
        break;
    case EB_PH_LOGO:
        {
            double now = now_s();
            G.egg_clicks = (now - G.egg_last < 0.5 ? G.egg_clicks : 0) + 1;      /* seven clicks, at most half a second apart */
            G.egg_last = now;
            if (G.egg_clicks >= 7 && G.egg_t0 <= 0) {
                G.egg_clicks = 0;
                G.egg_t0 = now;
                eb_bear_frame(G.egg_buf, EB_LOGO_SIZE, 0.0);
                anim_kick();
            }
        }
        return;
    case EB_PH_CUE_PLAY: eb_app_toggle_cue(&G.app); break;
    case EB_PH_CUE_ADD:
        if (h->a == 0) eb_app_reset_cue(&G.app); else eb_app_add_cue(&G.app, h->a);
        save_settings();
        break;
    case EB_PH_CLOCK:
        {
            eb_hit t = *h;
            t.x0 += EB_VIEW_W + lw(); t.x1 += EB_VIEW_W + lw(); t.y0 -= G.scroll; t.y1 -= G.scroll;
            G.edit_kind = 1;
            G.edit_field = 0;
            start_edit(&t);
        }
        break;
    case EB_PH_QUIT: quit_app(); return;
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
        G.vol_x0 = h->x0 + 12;                 /* the hit box is the track plus 12 px on each side */
        G.vol_x1 = h->x1 - 12;
        break;
    case EB_HIT_BTN:
        switch (h->a) {
        case EB_BTN_GEAR: toggle_panel(EB_PANEL_SETT); return;
        case EB_BTN_HELP: toggle_panel(EB_PANEL_ABOUT); return;
        case EB_BTN_MINI: set_mini(!G.mini); return;
        case EB_BTN_RESET: eb_app_reset(&G.app, now); break;
        case EB_BTN_DOWN: eb_app_level(&G.app, -1, 5.0, now); break;
        case EB_BTN_UP: eb_app_level(&G.app, 1, 5.0, now); break;
        case EB_BTN_PLAY: eb_app_set_play(&G.app, !G.app.playing); break;
        case EB_BTN_TUNE: toggle_panel(EB_PANEL_EXT); return;
        case EB_BTN_TIMER: set_left(!G.left); return;
        case EB_BTN_TIMER_GO: pomo_act(0); return;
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
        if (G.dlg_user >= 0 && G.dlg_kind) {
            eb_pomo_save_preset(&G.prefs.pomo, G.dlg_user);
            save_settings();
        } else if (G.dlg_user >= 0) {
            eb_app_delete_user(&G.app, G.dlg_name, now_s());     /* by name: the list cannot have changed under a modal question */
            save_settings();
        }
        G.dlg_kind = 0;
        G.dlg_user = -1;
        break;
    case EB_HIT_DLG_NO:
        G.dlg_kind = 0;
        G.dlg_user = -1;
        break;
    case EB_HIT_PLUS:
        G.naming = !G.naming;
        G.name_buf[0] = 0;
        break;
    case EB_HIT_SLEEP_PLAY: eb_app_toggle_sleep(&G.app, now); save_settings(); break;
    case EB_HIT_SLEEP_ADD: eb_app_add_sleep(&G.app, h->a, now); save_settings(); break;
    case EB_HIT_SLEEP_RESET: eb_app_reset_sleep(&G.app, now); save_settings(); break;
    case EB_HIT_CLOCK: G.edit_kind = 0; start_edit(h); break;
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
        double t = (double)(lx - G.vol_x0) / (G.vol_x1 - G.vol_x0);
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
    if (G.app.playing)
        G.dev_paused = 0;                                   /* played by hand in the meantime: no automatic resume later */
    {   /* the timer: its own clock; a step over 2 s (sleep) is dropped inside */
        eb_pomo *pm = &G.prefs.pomo;
        eb_phase done;
        int ended = eb_pomo_tick(pm, dt, &done);
        if (ended) {
            pomo_phase_done(done);
            save_settings();
        }
        if (pm->cy.running || ended) {
            int sec = (int)((pm->cy.remaining_ms + 999) / 1000);
            if (sec != G.pomo_sec) {
                G.pomo_sec = sec;
                G.app.dirty = 1;
            }
        }
        eb_pomo_sound_tick();
        eb_pomo_taskbar_update(G.hwnd, pm);
    }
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
    eb_smtc_set_playing(G.app.playing);
    if (G.app.dirty && IsWindowVisible(G.hwnd) && !IsIconic(G.hwnd)) {
        G.app.dirty = 0;
        redraw();
    }
}

/* ---------------------------------------------------------------- window procedure */
/* ---------------------------------------------------------------- window messages: one small function per message */

/* A play/pause press can reach the program on three channels at once (media session, media-key hotkey, WM_APPCOMMAND): the first
 * counts, the same press arriving within 0.4 s on another channel is dropped. */
enum { MEDIA_PLAY, MEDIA_PAUSE, MEDIA_TOGGLE };
static int media_command(int cmd, const char *channel)
{
    double t = now_s();
    if (!G.prefs.media_keys || t - G.last_media < 0.4)
        return 0;
    G.last_media = t;
    eb_log("media button through %s: %d", channel, cmd);
    set_play(cmd == MEDIA_TOGGLE ? !G.app.playing : cmd == MEDIA_PLAY);
    redraw();
    return 1;
}

static void on_sizing(HWND h, WPARAM w, RECT *r)
{   /* keep the picture's proportions: the height follows the width */
    RECT fr = {0, 0, 0, 0};
    DWORD style = (DWORD)GetWindowLongPtrW(h, GWL_STYLE), ex = (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE);
    int ncw, nch, cw, chh;
    AdjustWindowRectEx(&fr, style, FALSE, ex);
    ncw = fr.right - fr.left;
    nch = fr.bottom - fr.top;
    cw = (r->right - r->left) - ncw;
    if (cw < tw() / 2) cw = tw() / 2;
    chh = (int)((double)cw * G.ch / tw() + 0.5);
    if (w == WMSZ_LEFT || w == WMSZ_TOPLEFT || w == WMSZ_BOTTOMLEFT) r->left = r->right - (cw + ncw);
    else r->right = r->left + cw + ncw;
    if (w == WMSZ_TOP || w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - (chh + nch);
    else r->bottom = r->top + chh + nch;
}

static void on_getminmax(HWND h, MINMAXINFO *mm)
{
    RECT fr = {0, 0, tw() / 2, G.ch / 2};
    AdjustWindowRectEx(&fr, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE));
    mm->ptMinTrackSize.x = fr.right - fr.left;
    mm->ptMinTrackSize.y = fr.bottom - fr.top;
}

static void on_lbuttondown(HWND h, LPARAM l)
{
    int lx, ly, i, pi, li;
    to_logical(GET_X_LPARAM(l), GET_Y_LPARAM(l), &lx, &ly);
    SetFocus(h);
    if (G.edit)
        end_edit(0);
    eb_pomo_sound_stop();                                   /* any click is an acknowledgement of a repeating sound */
    if (!continuous_at(lx, ly))
        xfade_begin();
    li = G.dlg_user < 0 ? lphit_at(lx, ly) : -1;
    if (li >= 0) {
        eb_hit hh = G.lhits[li];
        if (hh.kind == EB_PH_SECTION) {
            G.open ^= 1u << hh.a;
            G.prefs.open = G.open;
            save_settings();
        }
        if (hh.kind == EB_PH_OPT)
            spawn_fx(&hh, 2);
        if (hh.kind == EB_PH_OPT && hh.a == EB_OPT_POMO_TYPE) {
            hh.y0 -= G.lscroll; hh.y1 -= G.lscroll;
            G.edit_kind = 2;
            G.edit_field = hh.b;
            start_edit(&hh);
        } else if (hh.kind == EB_PH_OPT) {
            panel_opt(hh.a, hh.b);
        }
        redraw();
        return;
    }
    pi = G.dlg_user < 0 ? phit_at(lx, ly) : -1;
    if (pi >= 0) {
        int k = G.phits[pi].kind;
        SetCapture(h);
        if (k == EB_PH_OPT || k == EB_PH_CUE_PLAY || k == EB_PH_CUE_ADD)
            spawn_fx(&G.phits[pi], 1);
        press_panel(&G.phits[pi], lx, ly);
        redraw();
        return;
    }
    i = hit_at(lx, ly);
    if (i >= 0) {
        int k = G.hits[i].kind;
        SetCapture(h);
        if (k == EB_HIT_BAND || k == EB_HIT_VOL)
            anim_kick();
        else if (k != EB_HIT_CLOCK && k != EB_HIT_TRASH)
            spawn_fx(&G.hits[i], 0);                 /* every button-like control gives press feedback */
        press_hit(&G.hits[i], lx, ly);
        drag_to(lx, ly);
        G.mouse_in = 0;
    } else if (G.naming) {
        cancel_name();
    }
    redraw();
}

static void on_mousemove(HWND h, LPARAM l)
{
    int lx, ly;
    to_logical(GET_X_LPARAM(l), GET_Y_LPARAM(l), &lx, &ly);
    int entered = !G.mouse_in;
    G.mouse_x = lx; G.mouse_y = ly;
    if (!G.mouse_in) {
        TRACKMOUSEEVENT t;
        ZeroMemory(&t, sizeof t);
        t.cbSize = sizeof t; t.dwFlags = TME_LEAVE; t.hwndTrack = h;
        TrackMouseEvent(&t);
    }
    G.mouse_in = 1;
    if (G.drag_band >= 0 || G.drag_vol)
        drag_to(lx, ly);
    if (G.drag_slider >= 0)
        slider_set(G.drag_slider, (lx - EB_VIEW_W - G.slider_x0) / 170.0);
    {   /* a redraw costs 10 to 40 ms: only when something changed under the pointer (the control, and with it the tooltip) or while dragging */
        int k = lphit_at(lx, ly) >= 0 ? 3000 + lphit_at(lx, ly) : (phit_at(lx, ly) >= 0 ? 2000 + phit_at(lx, ly) : hit_at(lx, ly));
        int dragging = G.drag_band >= 0 || G.drag_vol || G.drag_slider >= 0;
        if (dragging || entered || k != G.hover_key) {
            if (!dragging && k != G.hover_key && !continuous_at(lx, ly))
                xfade_begin();
            G.hover_key = k;
            redraw();
        }
    }
}

static void end_drag(void)
{
    G.drag_band = -1;
    G.drag_vol = 0;
    G.drag_slider = -1;
}

static void on_lbuttonup(HWND h)
{
    int was = G.drag_band >= 0 || G.drag_vol || G.drag_slider >= 0;
    end_drag();
    if (GetCapture() == h)
        ReleaseCapture();
    if (was) {
        save_settings();
        redraw();
    }
}

static void on_rbuttondown(LPARAM l)
{
    int lx, ly, i, pi;
    to_logical(GET_X_LPARAM(l), GET_Y_LPARAM(l), &lx, &ly);
    if (G.dlg_user >= 0)
        return;
    pi = phit_at(lx, ly);
    if (pi >= 0 && G.phits[pi].kind == EB_PH_CUE_ADD && G.phits[pi].a > 0) {         /* right click on +5m ... subtracts */
        eb_app_add_cue(&G.app, -G.phits[pi].a);
        save_settings();
        redraw();
        return;
    }
    i = hit_at(lx, ly);
    if (i < 0)
        return;
    if (G.hits[i].kind == EB_HIT_SLEEP_ADD) {
        eb_app_add_sleep(&G.app, -G.hits[i].a, now_s());
        save_settings();
        redraw();
    } else if (G.hits[i].kind == EB_HIT_PRESET && G.hits[i].b == 2 && G.hits[i].a < G.app.n_user) {
        /* right click on a user preset: always asks first, inside the window */
        G.dlg_user = G.hits[i].a;
        snprintf(G.dlg_name, sizeof G.dlg_name, "%s", G.app.user[G.hits[i].a].name);
        snprintf(G.dlg_text, sizeof G.dlg_text, "Delete \"%s\"? This cannot be undone.", G.dlg_name);
        G.naming = 0;
        redraw();
    }
}

static void on_mousewheel(HWND h, WPARAM w, LPARAM l)
{
    POINT pt;
    int lx, ly, up = GET_WHEEL_DELTA_WPARAM(w) > 0;
    pt.x = GET_X_LPARAM(l); pt.y = GET_Y_LPARAM(l);
    ScreenToClient(h, &pt);
    to_logical(pt.x, pt.y, &lx, &ly);
    if (G.left && lx < 0) {                                 /* over the timer panel */
        scroll_wheel(1, GET_WHEEL_DELTA_WPARAM(w), G.lpanel_h - G.ch);
        anim_kick();
    } else if (G.panel && lx >= EB_VIEW_W) {                       /* over the panel: scroll it (or the changelog box) */
        int pi = phit_at(lx, ly);
        if (pi >= 0 && G.phits[pi].kind == EB_PH_LOG) {
            G.log_scroll += up ? -2 : 2;
            if (G.log_scroll < 0) G.log_scroll = 0;
        } else {
            scroll_wheel(0, GET_WHEEL_DELTA_WPARAM(w), G.panel_h - G.ch);
            anim_kick();
        }
        redraw();
    } else if (!G.naming && G.dlg_user < 0) {
        int i = hit_at(lx, ly), near_vol = 0, k;
        for (k = 0; k < G.n_hits; k++)                    /* the volume row, its label and its percent */
            if (G.hits[k].kind == EB_HIT_VOL && lx >= G.hits[k].x0 - 70 && lx <= G.hits[k].x1 + 100 && ly >= G.hits[k].y0 - 8 && ly <= G.hits[k].y1 + 8)
                near_vol = 1;
        if (i >= 0 && G.hits[i].kind == EB_HIT_BAND) {    /* over a bar: that bar goes up or down */
            int b = G.hits[i].a;
            double step = GetKeyState(VK_CONTROL) < 0 ? 0.5 : (GetKeyState(VK_SHIFT) < 0 ? 5.0 : 2.0);
            eb_app_set_band(&G.app, b, G.app.db[b] + (up ? step : -step));
            save_settings();
            redraw();
        } else if (near_vol) {
            eb_app_set_vol(&G.app, G.app.vol + (up ? 0.03 : -0.03));
            save_settings();
            redraw();
        }
    }
}

/* The hand over everything clickable, except the bear (a secret) and the changelog box (not a button). */
static int on_setcursor(HWND h)
{
    POINT p;
    int lx, ly, pi;
    GetCursorPos(&p);
    ScreenToClient(h, &p);
    to_logical(p.x, p.y, &lx, &ly);
    pi = G.dlg_user < 0 ? phit_at(lx, ly) : -1;
    if (pi >= 0 && (G.phits[pi].kind == EB_PH_LOGO || G.phits[pi].kind == EB_PH_LOG))
        pi = -1;
    if (lphit_at(lx, ly) >= 0 && G.dlg_user < 0)
        pi = 0;
    if (hit_at(lx, ly) < 0 && pi < 0)
        return 0;
    SetCursor(LoadCursorW(NULL, IDC_HAND));
    return 1;
}

static void on_keydown(WPARAM w)
{
    int ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    double vs = ctrl ? 0.01 : (shift ? 0.10 : 0.05), ls = ctrl ? 1.0 : (shift ? 10.0 : 5.0);
    if (G.dlg_user >= 0) {                                   /* the delete question: Esc cancels, Y confirms */
        if (w == VK_ESCAPE) { G.dlg_user = -1; G.dlg_kind = 0; redraw(); }
        else if (w == 'Y') {
            if (G.dlg_kind) eb_pomo_save_preset(&G.prefs.pomo, G.dlg_user);
            else eb_app_delete_user(&G.app, G.dlg_name, now_s());
            G.dlg_user = -1; G.dlg_kind = 0; save_settings(); redraw();
        }
        return;
    }
    if (G.naming)
        return;
    if (w == VK_ESCAPE && G.left) {
        set_left(0);
        return;
    }
    if (w == VK_ESCAPE && (G.panel == EB_PANEL_SETT || G.panel == EB_PANEL_ABOUT)) {
        toggle_panel(G.panel);
        redraw();
        return;
    }
    if (ctrl && w == 'Q') { quit_app(); return; }
    switch (w) {
    case VK_SPACE: set_play(!G.app.playing); break;
    case VK_RIGHT: eb_app_set_vol(&G.app, G.app.vol + vs); break;
    case VK_LEFT: eb_app_set_vol(&G.app, G.app.vol - vs); break;
    case VK_UP: eb_app_level(&G.app, 1, ls, now_s()); break;
    case VK_DOWN: eb_app_level(&G.app, -1, ls, now_s()); break;
    default: return;
    }
    save_settings();
    redraw();
}

static void on_char(WPARAM w)
{
    size_t n;
    if (!G.naming)
        return;
    n = wcslen(G.name_buf);
    if (w == '\r') commit_name();
    else if (w == 0x1b) cancel_name();
    else if (w == '\b') { if (n) G.name_buf[n - 1] = 0; redraw(); }
    else if (w >= 32 && w != 127 && !(w >= 0xD800 && w <= 0xDFFF) && n < EB_NAME_MAX) { G.name_buf[n] = (wchar_t)w; G.name_buf[n + 1] = 0; redraw(); }
}

static LRESULT on_ctlcolor_edit(WPARAM w)
{
    const eb_theme *t = theme();
    SetTextColor((HDC)w, cref(t->fg));
    SetBkColor((HDC)w, cref(t->chip));
    if (G.edit_brush) DeleteObject(G.edit_brush);
    G.edit_brush = CreateSolidBrush(cref(t->chip));
    return (LRESULT)G.edit_brush;
}

static void on_audio_event(WPARAM w)
{
    if (w == EB_AUDIO_DEVICE_CHANGED) {
        if (G.prefs.pause_dev && G.app.playing) {
            set_play(0);
            G.resume_hash = eb_audio_prev_device_hash();      /* the device we were playing on (the headphones): coming back resumes */
            G.dev_paused = G.resume_hash != 0;
            say("Paused: the output device changed", 6, 1);
        } else {
            say("Audio device changed", 4, 0);
        }
    } else if (w == EB_AUDIO_FAILED) {
        say("Audio unavailable: no output device could be opened (retrying)", 8, 2);
    } else if (w == EB_AUDIO_STARTED && G.dev_paused && G.prefs.pause_dev && !G.app.playing && eb_audio_device_hash() == G.resume_hash) {
        G.dev_paused = 0;                                /* the device that was playing is back: continue without pressing Play */
        set_play(1);
        say("Resumed: the output is back", 6, 0);
    } else if (w == EB_AUDIO_STARTED && G.app.toast_level == 2 && !strncmp(G.app.toast, "Audio unavailable", 17)) {
        G.app.toast[0] = 0;                              /* the error is over: do not leave it on screen */
        G.app.dirty = 1;
    }
    redraw();
}

static void on_tray(HWND h, LPARAM l)
{
    if (LOWORD(l) == WM_LBUTTONUP) {
        if (IsWindowVisible(h) && !IsIconic(h)) ShowWindow(h, SW_HIDE); else show_window();
    } else if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_CONTEXTMENU) {
        switch (eb_tray_menu(h, G.app.playing)) {
        case EB_CMD_OPEN: show_window(); break;
        case EB_CMD_PLAY: set_play(1); break;
        case EB_CMD_PAUSE: set_play(0); break;
        case EB_CMD_QUIT: quit_app(); break;
        }
    }
}

static void on_close(HWND h)
{
    if (eb_tray_present() && G.prefs.topmost == 2 && !G.mini) {   /* "always on top: Compact": closing the full window goes back to the compact view */
        set_mini(1);
        save_settings();
        return;
    }
    if (eb_tray_present()) {
        ShowWindow(h, SW_HIDE);                      /* keeps playing in the tray; Quit is in the tray menu */
        save_settings();
        write_now();
    } else {
        quit_app();
    }
}

static void on_destroy(HWND h)
{
    KillTimer(h, TIMER_TICK);
    eb_hotkeys_remove(h);
    eb_smtc_stop();
    eb_duck_stop();
    eb_tray_remove(h);
    eb_pomo_taskbar_release();
    SetThreadExecutionState(ES_CONTINUOUS);
    PostQuitMessage(0);
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == eb_pomo_taskbar_msg()) {                        /* the taskbar button exists (again): send the progress bar */
        eb_pomo_taskbar_created(h);
        eb_pomo_taskbar_update(h, &G.prefs.pomo);
        return 0;
    }
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
    case WM_TIMER: if (w == TIMER_TICK) on_tick(); else if (w == TIMER_ANIM) anim_step(); return 0;
    case WM_SIZING: on_sizing(h, w, (RECT *)l); return TRUE;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) {
            RECT rc;
            GetClientRect(h, &rc);
            if (rc.right > 0 && tw() > 0)
                G.scale = (double)rc.right / tw();
            if (G.edit)
                end_edit(0);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_GETMINMAXINFO: on_getminmax(h, (MINMAXINFO *)l); return 0;
    case WM_LBUTTONDOWN: on_lbuttondown(h, l); return 0;
    case WM_MOUSEMOVE: on_mousemove(h, l); return 0;
    case WM_MOUSELEAVE: G.mouse_in = 0; redraw(); return 0;
    case WM_LBUTTONUP: on_lbuttonup(h); return 0;
    case WM_CAPTURECHANGED: end_drag(); return 0;
    case WM_RBUTTONDOWN: on_rbuttondown(l); return 0;
    case WM_MOUSEWHEEL: on_mousewheel(h, w, l); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT && on_setcursor(h)) return TRUE; break;
    case WM_KEYDOWN: on_keydown(w); return 0;
    case WM_CHAR: on_char(w); return 0;
    case WM_KILLFOCUS: cancel_name(); return 0;
    case WM_APP + 5: end_edit(0); return 0;                      /* the time entry lost the focus */
    case WM_CTLCOLOREDIT: return on_ctlcolor_edit(w);
    case WM_APPCOMMAND: {       /* Windows sends media buttons to the focused window when nobody else takes them */
        int cmd = GET_APPCOMMAND_LPARAM(l);
        if (cmd == APPCOMMAND_MEDIA_PLAY_PAUSE || cmd == APPCOMMAND_MEDIA_PLAY || cmd == APPCOMMAND_MEDIA_PAUSE || cmd == APPCOMMAND_MEDIA_STOP) {
            if (G.prefs.media_keys) {
                media_command(cmd == APPCOMMAND_MEDIA_PLAY_PAUSE ? MEDIA_TOGGLE : (cmd == APPCOMMAND_MEDIA_PLAY ? MEDIA_PLAY : MEDIA_PAUSE), "WM_APPCOMMAND");
                return TRUE;
            }
        }
        break;
    }
    case EB_WM_SMTC:            /* a headphone or Windows media-control button; a lift-off pause comes this way */
        if (w != EB_SMTC_OTHER)
            media_command(w == EB_SMTC_PLAY ? MEDIA_PLAY : MEDIA_PAUSE, "the media session");
        return 0;
    case WM_HOTKEY:
        if (w == EB_HK_TOGGLE) { set_play(!G.app.playing); redraw(); }
        else if (w == EB_HK_MEDIA_TOGGLE) media_command(MEDIA_TOGGLE, "a media key");
        else if (w == EB_HK_MEDIA_STOP) media_command(MEDIA_PAUSE, "a media key");
        return 0;
    case WM_AUDIO_EVENT: on_audio_event(w); return 0;
    case EB_WM_EXPORT_PROGRESS: { char t[48]; snprintf(t, sizeof t, "Exporting WAV... %d%%", (int)w); say(t, 3, 0); return 0; }
    case EB_WM_EXPORT_DONE:
        if (w) {
            say("Exported", 8, 0);
        } else {
            char t[64];
            snprintf(t, sizeof t, "Export failed (error %lu)", (unsigned long)l);
            say(t, 10, 2);
        }
        return 0;
    case EB_WM_TRAY: on_tray(h, l); return 0;
    case WM_MOVE:
        if (!IsIconic(h) && !IsZoomed(h)) {
            RECT r;
            if (GetWindowRect(h, &r)) {
                if (G.mini) { G.prefs.mini_x = r.left; G.prefs.mini_y = r.top; G.prefs.has_mini = 1; }
                else { G.prefs.win_x = r.left; G.prefs.win_y = r.top; G.prefs.has_pos = 1; }
            }
        }
        return 0;
    case WM_SYSCOMMAND:                                  /* minimizing the full window with "Compact" selected goes to the compact view instead */
        if ((w & 0xFFF0) == SC_MINIMIZE && G.prefs.topmost == 2 && !G.mini) { set_mini(1); return 0; }
        break;
    case WM_CLOSE: on_close(h); return 0;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION: if (w) { save_settings(); write_now(); } return 0;
    case WM_DESTROY: on_destroy(h); return 0;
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

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);          /* the media session needs an apartment on the window's thread */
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
    G.drag_slider = -1;
    eb_app_init(&G.app, now_s(), (uint64_t)GetTickCount64() * 6364136223846793005ull + (uint64_t)GetCurrentProcessId());
    eb_prefs_default(&G.prefs);
    load_settings();
    resolve_theme();
    G.open = G.prefs.open;
    G.advx = G.prefs.advx;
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
    {   /* the changelog is inside the exe (resource 2) */
        HRSRC res = FindResourceW(inst, MAKEINTRESOURCEW(2), MAKEINTRESOURCEW(10));
        if (res) {
            DWORD n = SizeofResource(inst, res);
            const char *d = (const char *)LockResource(LoadResource(inst, res));
            if (d && n > 0 && (G.log_text = (char *)malloc((size_t)n + 1)) != NULL) {
                memcpy(G.log_text, d, n);
                G.log_text[n] = 0;
            }
        }
    }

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

    G.mini = G.prefs.topmost == 2;                       /* "always on top: Compact" starts in the compact view, as in Python */
    build_state(&st);
    hgt = eb_view_height(&G.text.ops, &st);
    if (hgt <= 0)
        hgt = 799;
    G.ch = 0;                                            /* the first render creates the canvas without resizing */
    r.left = 0; r.top = 0;
    r.right = (int)((G.mini ? EB_MINI_W : EB_VIEW_W) * G.scale + 0.5);
    r.bottom = (int)(hgt * G.scale + 0.5);
    AdjustWindowRectEx(&r, style, FALSE, 0);
    w = r.right - r.left;
    hgt = r.bottom - r.top;
    if (G.mini ? G.prefs.has_mini && on_screen(G.prefs.mini_x, G.prefs.mini_y) : G.prefs.has_pos && on_screen(G.prefs.win_x, G.prefs.win_y)) {
        x = G.mini ? G.prefs.mini_x : G.prefs.win_x;
        y = G.mini ? G.prefs.mini_y : G.prefs.win_y;
    }
    G.hwnd = CreateWindowExW(G.prefs.topmost ? WS_EX_TOPMOST : 0, CLASS_NAME, L"EarBear", style, x, y, w, hgt, NULL, NULL, inst, NULL);
    if (!G.hwnd)
        return 1;
    apply_titlebar();
    sync_tray();
    register_hotkeys();
    sync_smtc();
    eb_audio_set_pause_on_change(G.audio, G.prefs.pause_dev);
    eb_duck_enable(G.app.duck);
    eb_pomo_sound_init(G.audio);
    eb_duck_start();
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
