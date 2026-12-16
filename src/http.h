/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 */
#ifndef AU_HTTP_H
#define AU_HTTP_H

#include <stddef.h>

#ifndef AU_PM_PORT
#define AU_PM_PORT 8084
#endif

/* one request to the Payload Manager on loopback. path is relative to
 * http://127.0.0.1:<port>/ . POST adds the X-PLDMGR-Request header and never
 * sends Origin or Referer. buf receives the raw reply (NUL-terminated).
 * Returns 0 and fills status/body/blen, or -1 on connect, I/O, timeout,
 * oversized or malformed replies. */
int au_http(const char *method, const char *path, int timeout_s, char *buf,
            size_t cap, int *status, const char **body, size_t *blen);

#endif
