/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 *
 * Host stand-ins so the whole program can run against a mock server.
 */
#include "platform.h"

#include <stdio.h>

void au_platform_set_name(const char *name) { (void)name; }
int  au_platform_other_running(const char *name) { (void)name; return 0; }
void au_platform_notify(const char *msg) { printf("NOTIFY: %s\n", msg); }
