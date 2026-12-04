/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdarg.h>
#include <stdio.h>
#include <windows.h>
#include "log.h"
#include "paths.h"

#define LOG_MAX (256 * 1024)

void eb_log(const char *fmt, ...)
{
    wchar_t path[EB_PATH_MAX];
    char line[600], text[512];
    SYSTEMTIME t;
    HANDLE f;
    DWORD wrote, size;
    va_list ap;
    int n;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    if (eb_paths_file(L"earbear.log", path) || eb_paths_ensure())
        return;
    f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    size = GetFileSize(f, NULL);
    if (size != INVALID_FILE_SIZE && size > LOG_MAX) {
        CloseHandle(f);
        f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE)
            return;
    }
    GetLocalTime(&t);
    n = snprintf(line, sizeof line, "%04d-%02d-%02d %02d:%02d:%02d  %s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, text);
    if (n > 0)
        WriteFile(f, line, (DWORD)n, &wrote, NULL);
    CloseHandle(f);
}
