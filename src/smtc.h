/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Windows media session (System Media Transport Controls) for the window: this is the channel Bluetooth headphones use for play and
 * pause, including the pause some of them send when they are lifted off the head. The session is registered with Windows, kept in
 * step with the play state, and every button pressed is posted to the window as EB_WM_SMTC (wParam = EB_SMTC_*). WinRT is loaded at run
 * time: where it is missing the module just reports failure and the rest of the program works. */
#ifndef EB_SMTC_H
#define EB_SMTC_H

#include <windows.h>

#define EB_WM_SMTC (WM_APP + 6)
enum { EB_SMTC_PLAY, EB_SMTC_PAUSE, EB_SMTC_STOP, EB_SMTC_OTHER };

/* Call on the thread that runs the message loop. Returns 0 on success, otherwise the failing HRESULT (also in the log). */
long eb_smtc_start(HWND hwnd);
void eb_smtc_set_playing(int playing);       /* tells Windows the state, so the next media command is routed to this program */
void eb_smtc_stop(void);
int eb_smtc_active(void);

#endif
