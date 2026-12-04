/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Global hotkeys: Ctrl+Alt+N / P / Space toggle play and pause from anywhere, and the media keys (also what Bluetooth
 * headphones send for a tap on the earcup) when enabled. WM_HOTKEY ids are the EB_HK_* values. */
#ifndef EB_HOTKEYS_H
#define EB_HOTKEYS_H

#include <windows.h>

enum { EB_HK_TOGGLE = 1, EB_HK_MEDIA_TOGGLE = 2, EB_HK_MEDIA_STOP = 3, EB_HK_MEDIA_NEXT = 4, EB_HK_MEDIA_PREV = 5 };

/* choice: 0 none, 1 N, 2 P, 3 Space. Returns a bit mask of what could not be registered (1 = the Ctrl+Alt key, 2 = media keys),
 * 0 when everything worked. Calling it again replaces the previous registrations. */
int eb_hotkeys_apply(HWND hwnd, int choice, int media_keys);
void eb_hotkeys_remove(HWND hwnd);

#endif
