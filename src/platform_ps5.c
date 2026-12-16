/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 *
 * Process name and notification code follows the PS5 payload projects that
 * use the same kernel offsets (ftpsrv, PatchDL).
 */
#include "platform.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/syscall.h>
#include <sys/sysctl.h>

/* kinfo_proc offsets on the PS5 kernel, same as ftpsrv */
#define KINFO_OFF_STRUCTSIZE 0
#define KINFO_OFF_PID        72
#define KINFO_OFF_TDNAME     447

typedef struct {
    char useless1[45];
    char message[3075];
} notify_request_t;

extern int sceKernelSendNotificationRequest(int, notify_request_t *,
                                            unsigned long, int);

void
au_platform_set_name(const char *name) {
    syscall(SYS_thr_set_name, -1, name); /* -1 = current thread */
}

int
au_platform_other_running(const char *name) {
    int      mib[4] = {1, 14, 8, 0}; /* CTL_KERN, KERN_PROC, KERN_PROC_ALL */
    pid_t    mypid = getpid();
    int      found = 0;
    size_t   buf_size;
    uint8_t *buf;

    if (sysctl(mib, 4, 0, &buf_size, 0, 0)) return 0;
    if (!(buf = malloc(buf_size)))          return 0;
    if (sysctl(mib, 4, buf, &buf_size, 0, 0)) { free(buf); return 0; }

    for (uint8_t *ptr = buf; ptr + KINFO_OFF_TDNAME < buf + buf_size; ) {
        int    ki_structsize = *(int *)(ptr + KINFO_OFF_STRUCTSIZE);
        char  *ki_tdname;
        size_t name_max;

        if (ki_structsize <= KINFO_OFF_TDNAME) break;
        if (ptr + ki_structsize > buf + buf_size) break;

        ki_tdname = (char *)(ptr + KINFO_OFF_TDNAME);
        name_max  = (size_t)(ptr + ki_structsize - (uint8_t *)ki_tdname);
        if (!strncmp(name, ki_tdname, name_max) &&
            *(pid_t *)(ptr + KINFO_OFF_PID) != mypid)
            found = 1;
        ptr += ki_structsize;
    }
    free(buf);
    return found;
}

void
au_platform_notify(const char *msg) {
    notify_request_t req;

    memset(&req, 0, sizeof(req));
    snprintf(req.message, sizeof(req.message), "%s", msg);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}
