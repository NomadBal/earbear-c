/* SPDX-License-Identifier: GPL-3.0-or-later */
/* earbear.log in the local settings folder, size-capped (the old log is replaced by a fresh one past 256 KB). */
#ifndef EB_LOG_H
#define EB_LOG_H

void eb_log(const char *fmt, ...);

#endif
