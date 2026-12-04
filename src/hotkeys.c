/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hotkeys.h"

void eb_hotkeys_remove(HWND hwnd)
{
    int i;
    for (i = EB_HK_TOGGLE; i <= EB_HK_MEDIA_PREV; i++)
        UnregisterHotKey(hwnd, i);
}

int eb_hotkeys_apply(HWND hwnd, int choice, int media_keys)
{
    static const UINT vk[4] = {0, 0x4E, 0x50, 0x20};
    int bad = 0;
    eb_hotkeys_remove(hwnd);
    if (choice >= 1 && choice <= 3 && !RegisterHotKey(hwnd, EB_HK_TOGGLE, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, vk[choice]))
        bad |= 1;
    if (media_keys) {
        if (!RegisterHotKey(hwnd, EB_HK_MEDIA_TOGGLE, MOD_NOREPEAT, VK_MEDIA_PLAY_PAUSE))
            bad |= 2;
        RegisterHotKey(hwnd, EB_HK_MEDIA_STOP, MOD_NOREPEAT, VK_MEDIA_STOP);     /* best effort */
    }
    return bad;
}
