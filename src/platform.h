/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 */
#ifndef AU_PLATFORM_H
#define AU_PLATFORM_H

void au_platform_set_name(const char *name);
/* 1 if another process or thread already carries this name */
int  au_platform_other_running(const char *name);
void au_platform_notify(const char *msg);

#endif
