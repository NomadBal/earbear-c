/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <shlobj.h>
#include "paths.h"

int eb_paths_dir(wchar_t out[EB_PATH_MAX])
{
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", out, EB_PATH_MAX - 16);
    if (n == 0 || n >= EB_PATH_MAX - 16)
        return 1;
    lstrcatW(out, L"\\earbearc");
    return 0;
}

int eb_paths_file(const wchar_t *name, wchar_t out[EB_PATH_MAX])
{
    if (eb_paths_dir(out) || lstrlenW(out) + 1 + lstrlenW(name) >= EB_PATH_MAX)
        return 1;
    lstrcatW(out, L"\\");
    lstrcatW(out, name);
    return 0;
}

int eb_paths_ensure(void)
{
    wchar_t d[EB_PATH_MAX];
    if (eb_paths_dir(d))
        return 1;
    if (!CreateDirectoryW(d, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return 1;
    return 0;
}
