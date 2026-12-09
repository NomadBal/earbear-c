/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The Windows side of the Pomodoro timer: the notification sounds (mixed into EarBear's own audio stream, so they work while the noise
 * is paused and open no second device) and the progress bar on the taskbar button. */
#ifndef EB_POMO_WIN_H
#define EB_POMO_WIN_H

#include <windows.h>
#include "pomo.h"
#include "audio.h"

void eb_pomo_sound_init(eb_audio *a);               /* the sounds are mixed into this audio stream */
void eb_pomo_sound_play(int sound, int loop);       /* EB_SND_*; a loop stops after 60 s by itself */
void eb_pomo_sound_stop(void);                      /* any click is an acknowledgement */
void eb_pomo_sound_tick(void);                      /* call about once a second: ends a loop that ran for 60 s */
int eb_pomo_sound_ringing(void);

UINT eb_pomo_taskbar_msg(void);                     /* "TaskbarButtonCreated": call eb_pomo_taskbar_created() when it arrives */
void eb_pomo_taskbar_created(HWND hwnd);
void eb_pomo_taskbar_update(HWND hwnd, const eb_pomo *p);     /* green bar while running, yellow while paused, none on a fresh phase */
void eb_pomo_taskbar_release(void);

#endif
