/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Test tool for Windows (or Wine): draws the player for a few named states into a BMP file, so that the result can be
 * compared with the mockups. Usage: render_demo.exe <state> <out.bmp>   state: main-playing | parse-error | name-entry */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "../src/view.h"
#include "../src/win_text.h"

static void save_bmp(const char *path, int w, int h, const uint8_t *bgra)
{
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    ZeroMemory(&fh, sizeof fh);
    ZeroMemory(&ih, sizeof ih);
    fh.bfType = 0x4d42;
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + (DWORD)w * h * 4;
    ih.biSize = sizeof ih;
    ih.biWidth = w;
    ih.biHeight = -h;       /* top-down */
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&ih, sizeof ih, 1, f);
    fwrite(bgra, 4, (size_t)w * h, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    static const double db[EB_BANDS] = {-3, -5, -7.5, -7.5, -17, -24, -33, -43.5, -58, -60};
    eb_view_state st;
    eb_win_text wt;
    HDC dc, mem;
    HBITMAP bmp, oldbmp;
    BITMAPINFO bi;
    void *bits = NULL;
    eb_canvas *cv;
    int h, i;
    const char *which = argc > 1 ? argv[1] : "main-playing";

    eb_view_state_default(&st, &EB_THEME_DARK);
    for (i = 0; i < EB_BANDS; i++)
        st.db[i] = db[i];
    st.vol = 0.30;
    st.playing = 1;
    if (!strcmp(which, "parse-error")) {
        st.vol = 0.33;
        st.msg = "Time not understood.\nAccepted formats: 1:30 or 1:30:00 (hours:minutes), 2h, 1h30, 1h 30m, 90m.";
        for (i = 0; i < 10; i++)
            snprintf(st.user[i], sizeof st.user[i], "%d", i + 1);
        st.n_user = 10;
        st.cur_preset = "10";
    } else if (!strcmp(which, "name-entry")) {
        st.vol = 0.36;
        st.naming = 1;
    }
    dc = GetDC(NULL);
    mem = CreateCompatibleDC(dc);
    if (eb_win_text_init(&wt, mem, 1.0))
        return 2;
    h = eb_view_height(&wt.ops, &st);
    if (h <= 0)
        return 3;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = EB_VIEW_W;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits)
        return 4;
    oldbmp = (HBITMAP)SelectObject(mem, bmp);
    cv = eb_cv_attach(EB_VIEW_W, h, (uint8_t *)bits, &wt.ops);
    if (!cv)
        return 5;
    eb_view_player(cv, &st);
    GdiFlush();
    save_bmp(argc > 2 ? argv[2] : "out.bmp", EB_VIEW_W, h, (const uint8_t *)bits);
    printf("height %d\n", h);
    eb_cv_free(cv);
    SelectObject(mem, oldbmp);
    DeleteObject(bmp);
    eb_win_text_free(&wt);
    DeleteDC(mem);
    ReleaseDC(NULL, dc);
    return 0;
}
