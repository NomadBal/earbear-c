/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tiny test helper: CHECK(cond) counts failures, the runner prints the total. */
#ifndef EB_CHECK_H
#define EB_CHECK_H

#include <stdio.h>

extern int eb_checks, eb_failures;

#define CHECK(cond) do { eb_checks++; if (!(cond)) { eb_failures++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#endif
