/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Notification-area icon and its menu. The menu is the native Windows one. */
#ifndef EB_TRAY_H
#define EB_TRAY_H

#include <windows.h>

#define EB_WM_TRAY (WM_APP + 1)
enum { EB_CMD_OPEN = 1001, EB_CMD_PLAY = 1002, EB_CMD_PAUSE = 1003, EB_CMD_EXPORT = 1004, EB_CMD_QUIT = 1005 };

int eb_tray_add(HWND hwnd, HICON icon, const wchar_t *tip);       /* 0 on success */
void eb_tray_remove(HWND hwnd);
int eb_tray_present(void);
/* Shows the menu at the cursor and returns the chosen EB_CMD_* (0 = none). */
int eb_tray_menu(HWND hwnd, int playing);

#endif
