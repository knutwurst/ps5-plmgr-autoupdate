/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 */
#include "json.h"

#include <string.h>

#define MAX_DEPTH 32

static const char *
ws(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
        p++;
    return p;
}

static int
is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

static int
is_digit(char c) {
    return c >= '0' && c <= '9';
}

/* *p is at the opening quote, ends after the closing quote */
static int
skip_string(const char **pp, const char *end) {
    const char *p = *pp + 1;

    while (p < end) {
        unsigned char c = (unsigned char)*p;
        if (c == '"') { *pp = p + 1; return 0; }
        if (c < 0x20) return -1;
        if (c == '\\') {
            p++;
            if (p >= end) return -1;
            if (*p == 'u') {
                if (end - p < 5) return -1;
                for (int i = 1; i <= 4; i++)
                    if (!is_hex(p[i])) return -1;
                p += 4;
            } else if (!strchr("\"\\/bfnrt", *p) || *p == '\0') {
                return -1;
            }
        }
        p++;
    }
    return -1;
}

static int
skip_number(const char **pp, const char *end) {
    const char *p = *pp;

    if (p < end && *p == '-') p++;
    if (p >= end || !is_digit(*p)) return -1;
    if (*p == '0') p++;
    else while (p < end && is_digit(*p)) p++;
    if (p < end && *p == '.') {
        p++;
        if (p >= end || !is_digit(*p)) return -1;
        while (p < end && is_digit(*p)) p++;
    }
    if (p < end && (*p == 'e' || *p == 'E')) {
        p++;
        if (p < end && (*p == '+' || *p == '-')) p++;
        if (p >= end || !is_digit(*p)) return -1;
        while (p < end && is_digit(*p)) p++;
    }
    *pp = p;
    return 0;
}

static int
skip_literal(const char **pp, const char *end, const char *lit) {
    size_t n = strlen(lit);

    if ((size_t)(end - *pp) < n || memcmp(*pp, lit, n)) return -1;
    *pp += n;
    return 0;
}

static int
skip_value(const char **pp, const char *end, int depth) {
    const char *p = ws(*pp, end);

    if (depth > MAX_DEPTH || p >= end) return -1;

    switch (*p) {
    case '"':
        if (skip_string(&p, end)) return -1;
        break;
    case '{':
        p = ws(p + 1, end);
        if (p < end && *p == '}') { p++; break; }
        for (;;) {
            p = ws(p, end);
            if (p >= end || *p != '"' || skip_string(&p, end)) return -1;
            p = ws(p, end);
            if (p >= end || *p != ':') return -1;
            p++;
            if (skip_value(&p, end, depth + 1)) return -1;
            p = ws(p, end);
            if (p >= end) return -1;
            if (*p == ',') { p++; continue; }
            if (*p == '}') { p++; break; }
            return -1;
        }
        break;
    case '[':
        p = ws(p + 1, end);
        if (p < end && *p == ']') { p++; break; }
        for (;;) {
            if (skip_value(&p, end, depth + 1)) return -1;
            p = ws(p, end);
            if (p >= end) return -1;
            if (*p == ',') { p++; continue; }
            if (*p == ']') { p++; break; }
            return -1;
        }
        break;
    case 't': if (skip_literal(&p, end, "true"))  return -1; break;
    case 'f': if (skip_literal(&p, end, "false")) return -1; break;
    case 'n': if (skip_literal(&p, end, "null"))  return -1; break;
    default:
        if (skip_number(&p, end)) return -1;
    }
    *pp = p;
    return 0;
}

int
json_root(const char *s, size_t n, jspan *out) {
    const char *end = s + n, *p, *start;

    if (!s) return -1;
    start = p = ws(s, end);
    if (skip_value(&p, end, 0)) return -1;
    if (ws(p, end) != end) return -1;
    out->s = start;
    out->n = (size_t)(p - start);
    return 0;
}

int
json_obj_get(jspan obj, const char *key, jspan *out) {
    const char *end = obj.s + obj.n, *p = obj.s;
    size_t      klen = strlen(key);

    if (!obj.s || obj.n < 2 || *p != '{') return -1;
    p = ws(p + 1, end);
    if (p < end && *p == '}') return -1;

    for (;;) {
        const char *ks, *vs;
        int         match;

        p = ws(p, end);
        if (p >= end || *p != '"') return -1;
        ks = p + 1;
        if (skip_string(&p, end)) return -1;
        match = (size_t)(p - 1 - ks) == klen && !memcmp(ks, key, klen);
        p = ws(p, end);
        if (p >= end || *p != ':') return -1;
        p = ws(p + 1, end);
        vs = p;
        if (skip_value(&p, end, 1)) return -1;
        if (match) {
            out->s = vs;
            out->n = (size_t)(p - vs);
            return 0;
        }
        p = ws(p, end);
        if (p >= end) return -1;
        if (*p == ',') { p++; continue; }
        return -1; /* '}' : key not present */
    }
}

void
json_iter(jiter *it, jspan arr) {
    it->arr = arr;
    it->pos = 0;
    it->started = 0;
}

int
json_iter_next(jiter *it, jspan *out) {
    const char *base = it->arr.s, *end = base + it->arr.n, *p, *vs;

    if (!base || it->arr.n < 2) return -1;
    p = base + it->pos;
    if (!it->started) {
        if (*p != '[') return -1;
        p = ws(p + 1, end);
        if (p < end && *p == ']') { it->pos = it->arr.n; it->started = 1; return 0; }
        it->started = 1;
    } else {
        if (it->pos >= it->arr.n) return 0;
        p = ws(p, end);
        if (p >= end) return -1;
        if (*p == ']') { it->pos = it->arr.n; return 0; }
        if (*p != ',') return -1;
        p++;
    }
    p = ws(p, end);
    vs = p;
    if (skip_value(&p, end, 1)) return -1;
    out->s = vs;
    out->n = (size_t)(p - vs);
    it->pos = (size_t)(p - base);
    return 1;
}

int
json_str(jspan v, char *out, size_t cap) {
    const char *p = v.s, *end = v.s + v.n;
    size_t      o = 0;

    if (!cap) return -1;
    if (!p || v.n < 2 || *p != '"' || end[-1] != '"') return -1;
    p++;
    end--;
    while (p < end) {
        char c = *p++;
        if (c == '\\') {
            if (p >= end) return -1;
            c = *p++;
            switch (c) {
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'u': {
                unsigned cp = 0;
                if (end - p < 4) return -1;
                for (int i = 0; i < 4; i++) {
                    char h = p[i];
                    cp = cp * 16 + (unsigned)(h <= '9' ? h - '0' : (h | 32) - 'a' + 10);
                }
                p += 4;
                if (cp == 0) return -1;
                c = cp < 0x80 ? (char)cp : '?';
                break;
            }
            default: break; /* " \ / */
            }
        }
        if (o + 1 >= cap) return -1;
        out[o++] = c;
    }
    out[o] = '\0';
    return 0;
}

int
json_bool(jspan v, int *out) {
    if (v.n == 4 && !memcmp(v.s, "true", 4))  { *out = 1; return 0; }
    if (v.n == 5 && !memcmp(v.s, "false", 5)) { *out = 0; return 0; }
    return -1;
}
