/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "tray.h"
#include <shellapi.h>

static int present;

int eb_tray_present(void) { return present; }

void eb_tray_balloon(HWND hwnd, const wchar_t *title, const wchar_t *info)
{
    NOTIFYICONDATAW n;
    if (!present)
        return;
    ZeroMemory(&n, sizeof n);
    n.cbSize = sizeof n;
    n.hWnd = hwnd;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    lstrcpynW(n.szInfoTitle, title, ARRAYSIZE(n.szInfoTitle));
    lstrcpynW(n.szInfo, info, ARRAYSIZE(n.szInfo));
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

int eb_tray_add(HWND hwnd, HICON icon, const wchar_t *tip)
{
    NOTIFYICONDATAW n;
    if (present)
        return 0;
    ZeroMemory(&n, sizeof n);
    n.cbSize = sizeof n;
    n.hWnd = hwnd;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.uCallbackMessage = EB_WM_TRAY;
    n.hIcon = icon;
    lstrcpynW(n.szTip, tip, ARRAYSIZE(n.szTip));
    present = Shell_NotifyIconW(NIM_ADD, &n) ? 1 : 0;
    return present ? 0 : 1;
}

void eb_tray_remove(HWND hwnd)
{
    NOTIFYICONDATAW n;
    if (!present)
        return;
    ZeroMemory(&n, sizeof n);
    n.cbSize = sizeof n;
    n.hWnd = hwnd;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
    present = 0;
}

int eb_tray_menu(HWND hwnd, int playing)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    int cmd;
    if (!m)
        return 0;
    AppendMenuW(m, MF_STRING, EB_CMD_OPEN, L"Open EarBear");
    AppendMenuW(m, MF_STRING | (playing ? MF_GRAYED : 0), EB_CMD_PLAY, L"Play");
    AppendMenuW(m, MF_STRING | (playing ? 0 : MF_GRAYED), EB_CMD_PAUSE, L"Pause");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, EB_CMD_QUIT, L"Quit");
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);              /* required so the menu closes when the user clicks elsewhere */
    cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, NULL);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    return cmd;
}
