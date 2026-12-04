/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Test tool for Windows or Wine: draws the side panel (440 px wide) for one named case into a BMP, so it can be compared with the
 * mockups. Usage: render_panel.exe <case> <out.bmp> [scroll]   case: ext-closed | ext-shape-variation | ext-all | sett-closed |
 * sett-all | about */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "../src/panel.h"
#include "../src/win_text.h"

static void save_bmp(const char *path, int w, int h, const uint8_t *bgra)
{
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    ZeroMemory(&fh, sizeof fh); ZeroMemory(&ih, sizeof ih);
    fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)w * h * 4;
    ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 32;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(bgra, 4, (size_t)w * h, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    static eb_hit hits[400];
    eb_panel_state st;
    eb_win_text wt;
    HDC dc, mem;
    HBITMAP bmp, old;
    BITMAPINFO bi;
    void *bits = NULL;
    eb_canvas *cv;
    const char *which = argc > 1 ? argv[1] : "ext-closed";
    int h;
    memset(&st, 0, sizeof st);
    st.th = &EB_THEME_DARK;
    st.main_h = 799 - 27;
    st.hits = hits; st.max_hits = 400;
    st.focus_f = 1000; st.focus_slope = 24; st.spread = 1; st.cycle_every = 120;
    st.anim.depth = 8; st.anim.count = 2; st.anim.speed = 1; st.anim.down = 1;
    st.bin.carrier = 220; st.bin.beat = 10; st.bin.level = -22;
    st.sw.depth = 0.2; st.sw.period = 8; st.sw.on = 1;
    st.rh.on = 1; st.rh.pattern = EB_RH_CRACKLE; st.rh.drops = 9; st.rh.tone = 2200; st.rh.decay = 9; st.rh.level = -6; st.rh.bpm = 54;
    st.cue_secs = 1800; st.playing = 1; st.tray = 1; st.fade = 1; st.media = 1; st.hotkey = 1; st.export_min = 10;
    st.version = "0.1.0.0-b5";
    st.about_lines[0] = "Engine: 10-band spectral synthesis, 44100 Hz";
    st.about_lines[1] = "Output: Speakers (example device)";
    st.about_lines[2] = "C, Win32, GDI, WASAPI";
    st.about_lines[3] = "Data: C:\\Users\\<user>\\AppData\\Local\\earbearc";
    st.n_about = 4;
    st.log_text = "EARBEAR - CHANGELOG\n===================\n\n0.14.3.0  (2026-12-03)\n----------------------\nAdded\n- Automated tests for the audio engine: volume law, gradual rises above the protection threshold, fade-out on pause, loudness limiter.\n";
    if (!strncmp(which, "ext", 3)) st.kind = EB_PANEL_EXT;
    else if (!strncmp(which, "sett", 4)) st.kind = EB_PANEL_SETT;
    else st.kind = EB_PANEL_ABOUT;
    if (strstr(which, "shape")) st.open = (1u << EB_SEC_SHAPE) | (1u << EB_SEC_VARIATION);
    if (strstr(which, "all")) { st.open = (1u << EB_SEC_COUNT) - 1; st.advx = 1; }
    dc = GetDC(NULL);
    mem = CreateCompatibleDC(dc);
    if (eb_win_text_init(&wt, mem, 1.0)) return 2;
    h = eb_panel_height(&wt.ops, &st);
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = EB_PANEL_W; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp) return 4;
    old = (HBITMAP)SelectObject(mem, bmp);
    cv = eb_cv_attach(EB_PANEL_W, h, (uint8_t *)bits, &wt.ops);
    eb_panel_draw(cv, &st);
    GdiFlush();
    save_bmp(argc > 2 ? argv[2] : "panel.bmp", EB_PANEL_W, h, (const uint8_t *)bits);
    printf("height %d hits %d\n", h, st.n_hits);
    eb_cv_free(cv); SelectObject(mem, old); DeleteObject(bmp); eb_win_text_free(&wt); DeleteDC(mem); ReleaseDC(NULL, dc);
    return 0;
}
