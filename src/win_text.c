/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include "win_text.h"

static int CALLBACK has_font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp)
{
    (void)lf; (void)tm; (void)type;
    *(int *)lp = 1;
    return 0;
}

static int font_exists(HDC dc, const wchar_t *name)
{
    LOGFONTW lf;
    int found = 0;
    ZeroMemory(&lf, sizeof lf);
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, name, LF_FACESIZE);
    EnumFontFamiliesExW(dc, &lf, (FONTENUMPROCW)has_font_cb, (LPARAM)&found, 0);
    return found;
}

static wchar_t *widen(const char *s, wchar_t *buf, int cap)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, buf, cap);
    if (n <= 0)
        buf[0] = 0;
    return buf;
}

static int w_measure(void *ctx, int font, const char *s)
{
    eb_win_text *t = (eb_win_text *)ctx;
    wchar_t buf[512];
    SIZE sz;
    HGDIOBJ old;
    widen(s, buf, 512);
    old = SelectObject(t->dc, t->font[font]);
    GetTextExtentPoint32W(t->dc, buf, lstrlenW(buf), &sz);
    SelectObject(t->dc, old);
    return sz.cx;
}

static int w_line_height(void *ctx, int font)
{
    return ((eb_win_text *)ctx)->tm[font].tmHeight;
}

static void w_draw(void *ctx, eb_canvas *cv, int font, int x, int top, const char *s, eb_rgb c)
{
    eb_win_text *t = (eb_win_text *)ctx;
    wchar_t buf[512];
    HGDIOBJ old;
    (void)cv;
    widen(s, buf, 512);
    old = SelectObject(t->dc, t->font[font]);
    SetBkMode(t->dc, TRANSPARENT);
    SetTextColor(t->dc, RGB(c.r, c.g, c.b));
    SetTextAlign(t->dc, TA_LEFT | TA_TOP);
    TextOutW(t->dc, x, top, buf, lstrlenW(buf));
    SelectObject(t->dc, old);
}

int eb_win_text_init(eb_win_text *t, HDC dc, double px_scale)
{
    static const struct { int px; int bold; } spec[EB_FONTS] = {
        {19, 1}, {12, 1}, {13, 0}, {11, 0}, {10, 0}, {17, 1}, {20, 1}, {30, 1}, {11, 0}};
    const wchar_t *family = font_exists(dc, L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
    int i;
    ZeroMemory(t, sizeof *t);
    t->dc = dc;
    for (i = 0; i < EB_FONTS; i++) {
        LOGFONTW lf;
        HGDIOBJ old;
        ZeroMemory(&lf, sizeof lf);
        lf.lfHeight = -(int)(spec[i].px * px_scale + 0.5);
        lf.lfWeight = spec[i].bold ? FW_BOLD : FW_NORMAL;
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfQuality = DEFAULT_QUALITY;
        lstrcpynW(lf.lfFaceName, i == EB_FONT_MONO ? L"Consolas" : family, LF_FACESIZE);
        t->font[i] = CreateFontIndirectW(&lf);
        if (!t->font[i])
            return 1;
        old = SelectObject(dc, t->font[i]);
        GetTextMetricsW(dc, &t->tm[i]);
        SelectObject(dc, old);
    }
    t->ops.ctx = t;
    t->ops.measure = w_measure;
    t->ops.line_height = w_line_height;
    t->ops.draw = w_draw;
    return 0;
}

void eb_win_text_free(eb_win_text *t)
{
    int i;
    for (i = 0; i < EB_FONTS; i++)
        if (t->font[i])
            DeleteObject(t->font[i]);
}

int eb_win_text_measure(eb_win_text *t, int font, const char *utf8)
{
    return w_measure(t, font, utf8);
}
