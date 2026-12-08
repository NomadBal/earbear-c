/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <string.h>
#include "duck.h"

static const char *const APPS[] = {
    "chrome.exe", "msedge.exe", "firefox.exe", "brave.exe", "opera.exe", "vivaldi.exe", "librewolf.exe", "waterfox.exe", "floorp.exe", "zen.exe",
    "arc.exe", "chromium.exe", "iexplore.exe", "vlc.exe", "mpv.exe", "mpc-hc.exe", "mpc-hc64.exe", "mpc-be.exe", "mpc-be64.exe", "potplayer.exe",
    "potplayermini.exe", "potplayermini64.exe", "wmplayer.exe", "microsoft.media.player.exe", "video.ui.exe", "spotify.exe", "applemusic.exe",
    "itunes.exe", "foobar2000.exe", "aimp.exe", "musicbee.exe", "winamp.exe", "tidal.exe", "deezer.exe", "plex.exe", "kodi.exe", "stremio.exe",
};

int eb_duck_app(const char *exe)
{
    size_t i, n;
    char low[64];
    if (!exe)
        return 0;
    n = strlen(exe);
    if (n == 0 || n >= sizeof low)
        return 0;
    for (i = 0; i < n; i++)
        low[i] = (char)tolower((unsigned char)exe[i]);
    low[n] = 0;
    for (i = 0; i < sizeof APPS / sizeof *APPS; i++)
        if (!strcmp(low, APPS[i]))
            return 1;
    return 0;
}
