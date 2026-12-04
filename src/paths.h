/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Resolves %LOCALAPPDATA%\earbearc, the only folder the program creates, and the file names inside it. */
#ifndef EB_PATHS_H
#define EB_PATHS_H

#include <windows.h>

#define EB_PATH_MAX 520

/* Folder of the local settings. The folder is created only when something is written (eb_paths_ensure). Returns 0 on success. */
int eb_paths_dir(wchar_t out[EB_PATH_MAX]);
int eb_paths_file(const wchar_t *name, wchar_t out[EB_PATH_MAX]);
int eb_paths_ensure(void);

#endif
