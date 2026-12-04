/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <string.h>
#include "export.h"
#include "log.h"
#include "wavfile.h"

#define FS 44100

typedef struct {
    HWND notify;
    wchar_t path[MAX_PATH * 2];
    eb_export_job job;
} ctx;

static volatile LONG running;

int eb_export_running(void) { return running != 0; }

static DWORD WINAPI worker(LPVOID arg)
{
    ctx *c = (ctx *)arg;
    eb_engine *e = eb_engine_new(FS, (uint64_t)GetTickCount64() * 40503u + 7u);
    HANDLE f = INVALID_HANDLE_VALUE;
    float *blk = (float *)malloc(sizeof(float) * EB_HOP * 2);
    uint8_t *pcm = (uint8_t *)malloc(sizeof(uint8_t) * EB_HOP * 4);
    DWORD err = 0, wrote;
    int ok = 0;
    long hops = (long)((double)c->job.minutes * 60.0 * FS / EB_HOP), n;
    double db[EB_BANDS];
    int i;
    if (!e || !blk || !pcm || hops < 1) {
        err = ERROR_NOT_ENOUGH_MEMORY;
        goto end;
    }
    for (i = 0; i < EB_BANDS; i++)
        db[i] = c->job.db[i];
    f = CreateFileW(c->path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        err = GetLastError();
        goto end;
    }
    {
        uint8_t h[44];
        eb_wav_header(h, FS, (uint32_t)(hops * EB_HOP));
        if (!WriteFile(f, h, 44, &wrote, NULL) || wrote != 44) {
            err = GetLastError();
            goto end;
        }
    }
    for (n = 0; n < hops; n++) {
        double fade = (double)n * EB_HOP / (3.0 * FS), tail = (double)(hops - n) * EB_HOP / (3.0 * FS);
        if (tail < fade) fade = tail;
        if (fade > 1.0) fade = 1.0;
        if (eb_engine_render_block(e, db, c->job.loud, c->job.tape, c->job.width, &c->job.bin, &c->job.sw, &c->job.rh, fade, blk)) {
            err = ERROR_INVALID_DATA;
            goto end;
        }
        eb_wav_pcm16(blk, EB_HOP * 2, pcm);
        if (!WriteFile(f, pcm, EB_HOP * 4, &wrote, NULL) || wrote != EB_HOP * 4) {
            err = GetLastError();
            if (!err) err = ERROR_DISK_FULL;
            goto end;
        }
        if (n % 150 == 0)
            PostMessageW(c->notify, EB_WM_EXPORT_PROGRESS, (WPARAM)(100 * n / hops), 0);
    }
    ok = 1;
end:
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    if (!ok && f != INVALID_HANDLE_VALUE)
        DeleteFileW(c->path);                    /* never leave a half file that looks like a real export */
    if (!ok)
        eb_log("export failed, error %lu", (unsigned long)err);
    free(blk); free(pcm);
    eb_engine_free(e);
    PostMessageW(c->notify, EB_WM_EXPORT_DONE, (WPARAM)ok, (LPARAM)err);
    free(c);
    InterlockedExchange(&running, 0);
    return 0;
}

int eb_export_start(HWND notify, const wchar_t *path, const eb_export_job *job)
{
    ctx *c;
    HANDLE t;
    if (InterlockedCompareExchange(&running, 1, 0) != 0)
        return 1;
    c = (ctx *)calloc(1, sizeof *c);
    if (!c) {
        InterlockedExchange(&running, 0);
        return 1;
    }
    c->notify = notify;
    lstrcpynW(c->path, path, ARRAYSIZE(c->path));
    c->job = *job;
    t = CreateThread(NULL, 0, worker, c, 0, NULL);
    if (!t) {
        free(c);
        InterlockedExchange(&running, 0);
        return 1;
    }
    CloseHandle(t);
    return 0;
}
