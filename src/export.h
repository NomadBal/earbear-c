/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Offline WAV export on its own thread. It owns a private engine, so playback is not disturbed. Progress and the result are
 * posted to the window as EB_WM_EXPORT_PROGRESS (wParam = percent) and EB_WM_EXPORT_DONE (wParam = 1 ok, 0 failed;
 * lParam = Windows error code or 0). */
#ifndef EB_EXPORT_H
#define EB_EXPORT_H

#include <windows.h>
#include "engine.h"

#define EB_WM_EXPORT_PROGRESS (WM_APP + 2)
#define EB_WM_EXPORT_DONE (WM_APP + 3)

typedef struct {
    double db[EB_BANDS];            /* -60 = off */
    double tape, width;
    eb_binaural bin; eb_swell sw; eb_rhythm rh;
    int minutes;
    int loud;                       /* same loudness rule as live playback */
} eb_export_job;

/* Starts the export to `path`. Returns 0 if the thread started, 1 if one is already running or the thread failed. */
int eb_export_start(HWND notify, const wchar_t *path, const eb_export_job *job);
int eb_export_running(void);

#endif
