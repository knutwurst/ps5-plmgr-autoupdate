/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 */
#include "http.h"
#include "au.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int
au_http(const char *method, const char *path, int timeout_s, char *buf,
        size_t cap, int *status, const char **body, size_t *blen) {
    struct sockaddr_in addr;
    struct timeval     tv;
    char               req[512];
    size_t             total = 0;
    int                fd, n;

    n = snprintf(req, sizeof(req),
                 "%s /%s HTTP/1.0\r\nHost: 127.0.0.1:%d\r\n"
                 "%sConnection: close\r\n\r\n",
                 method, path, AU_PM_PORT,
                 strcmp(method, "POST") ? "" :
                 "X-PLDMGR-Request: 1\r\nContent-Length: 0\r\n");
    if (n <= 0 || (size_t)n >= sizeof(req) || cap < 64) return -1;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    tv.tv_sec = timeout_s;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(AU_PM_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr))) {
        close(fd);
        return -1;
    }
    if (write(fd, req, (size_t)n) != n) {
        close(fd);
        return -1;
    }
    for (;;) {
        ssize_t r;
        if (total + 1 >= cap) break; /* au_http_split rejects a cut-off body */
        r = read(fd, buf + total, cap - 1 - total);
        if (r > 0) { total += (size_t)r; continue; }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) { close(fd); return -1; } /* timeout or reset */
        break;
    }
    close(fd);
    buf[total] = '\0';
    return au_http_split(buf, total, status, body, blen);
}
