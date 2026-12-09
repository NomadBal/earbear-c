/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <windows.h>
#include <shobjidl.h>
#include <mmsystem.h>
#include "pomo_win.h"

/* ---- sounds ---- */
#define REPEAT_CAP_MS 60000                         /* a repeating sound stops by itself after a minute, in case you are away */
static uint8_t wav[3][44 + EB_SND_MAX_SAMPLES * 2];
static size_t wav_len[3];
static ULONGLONG loop_since;

void eb_pomo_sound_init(void)
{
    int k;
    for (k = EB_SND_DING; k <= EB_SND_PLIP; k++)
        wav_len[k] = eb_pomo_sound_wav(k, wav[k], sizeof wav[k]);
}

void eb_pomo_sound_play(int sound, int loop)
{
    if (sound < EB_SND_DING || sound > EB_SND_PLIP || wav_len[sound] == 0)
        return;
    PlaySoundW((LPCWSTR)wav[sound], NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | (loop ? SND_LOOP : 0));
    loop_since = loop ? GetTickCount64() : 0;
}

void eb_pomo_sound_stop(void)
{
    if (!loop_since)
        return;
    PlaySoundW(NULL, NULL, 0);
    loop_since = 0;
}

int eb_pomo_sound_ringing(void) { return loop_since != 0; }

void eb_pomo_sound_tick(void)
{
    if (loop_since && GetTickCount64() - loop_since >= REPEAT_CAP_MS)
        eb_pomo_sound_stop();
}

/* ---- taskbar progress (the official ITaskbarList3 API, it touches nothing of other programs) ---- */
static ITaskbarList3 *tbl;
static int tb_state = -1, tb_value = -1;

UINT eb_pomo_taskbar_msg(void)
{
    static UINT m;
    if (!m)
        m = RegisterWindowMessageW(L"TaskbarButtonCreated");
    return m;
}

void eb_pomo_taskbar_created(HWND hwnd)
{
    (void)hwnd;
    if (!tbl && SUCCEEDED(CoCreateInstance(&CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, &IID_ITaskbarList3, (void **)&tbl)) && FAILED(ITaskbarList3_HrInit(tbl))) {
        ITaskbarList3_Release(tbl);
        tbl = NULL;
    }
    tb_state = tb_value = -1;                       /* a new button needs everything sent again */
}

void eb_pomo_taskbar_update(HWND hwnd, const eb_pomo *p)
{
    int state, value;
    if (!tbl)
        return;
    value = eb_cycle_progress_permille(&p->cy);
    if (!eb_pomo_active(p))
        state = TBPF_NOPROGRESS;
    else if (p->cy.running)
        state = TBPF_NORMAL;
    else if (p->cy.remaining_ms < eb_cycle_duration_ms(&p->cy))
        state = TBPF_PAUSED;
    else
        state = TBPF_NOPROGRESS;
    if (state != tb_state) {
        ITaskbarList3_SetProgressState(tbl, hwnd, (TBPFLAG)state);
        tb_state = state;
        tb_value = -1;
    }
    if (state != TBPF_NOPROGRESS && value != tb_value) {
        ITaskbarList3_SetProgressValue(tbl, hwnd, (ULONGLONG)value, 1000);
        tb_value = value;
    }
}

void eb_pomo_taskbar_release(void)
{
    if (tbl) {
        ITaskbarList3_Release(tbl);
        tbl = NULL;
    }
}
