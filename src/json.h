/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 *
 * Minimal JSON reader. It never reads outside the (pointer, length) span it
 * is given and never allocates. Values are handed out as raw spans.
 */
#ifndef AU_JSON_H
#define AU_JSON_H

#include <stddef.h>

typedef struct {
    const char *s;
    size_t      n;
} jspan;

typedef struct {
    jspan  arr;
    size_t pos;
    int    started;
} jiter;

/* the whole input must be exactly one JSON value plus whitespace. 0 = ok */
int json_root(const char *s, size_t n, jspan *out);

/* top-level key of an object span. 0 = found, -1 = missing or malformed.
 * The first of duplicate keys wins. */
int json_obj_get(jspan obj, const char *key, jspan *out);

/* array iteration: 1 = element in *out, 0 = end, -1 = malformed */
void json_iter(jiter *it, jspan arr);
int  json_iter_next(jiter *it, jspan *out);

/* decode a string span into out (NUL-terminated). 0 = ok, -1 = not a string,
 * too long for cap, or contains a NUL. Escapes above U+007F become '?'. */
int json_str(jspan v, char *out, size_t cap);

/* 0 = ok, -1 = not a boolean */
int json_bool(jspan v, int *out);

#endif
