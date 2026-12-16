/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 */
#include "au.h"
#include "json.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int
get_str(jspan obj, const char *key, char *out, size_t cap) {
    jspan v;

    out[0] = '\0';
    if (json_obj_get(obj, key, &v) || json_str(v, out, cap)) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

static int
get_bool(jspan obj, const char *key) {
    jspan v;
    int   b = 0;

    if (json_obj_get(obj, key, &v) || json_bool(v, &b)) return 0;
    return b;
}

static void
set_err(char *err, size_t cap, const char *code) {
    size_t i = 0;

    if (!err || !cap) return;
    for (; code[i] && i + 1 < cap; i++) err[i] = code[i];
    err[i] = '\0';
}

/* reads "ok", and on false the "error" code */
static int
check_ok(jspan root, char *err, size_t ecap) {
    jspan v;
    int   ok = 0;
    char  code[AU_CODE_MAX];

    if (json_obj_get(root, "ok", &v) || json_bool(v, &ok)) {
        set_err(err, ecap, "bad_response");
        return -1;
    }
    if (!ok) {
        if (get_str(root, "error", code, sizeof(code)) || !code[0])
            set_err(err, ecap, "unknown_error");
        else
            set_err(err, ecap, code);
        return -1;
    }
    return 0;
}

int
au_parse_info(const char *body, size_t n, int *enabled, char *version,
              size_t vcap) {
    jspan root;
    char  err[AU_CODE_MAX];
    jspan v;

    *enabled = 0;
    if (vcap) version[0] = '\0';
    if (json_root(body, n, &root) || check_ok(root, err, sizeof(err)))
        return -1;
    if (json_obj_get(root, "enabled", &v) || json_bool(v, enabled))
        return -1;
    if (vcap) get_str(root, "version", version, vcap);
    return 0;
}

int
au_id_valid(const char *id) {
    size_t n = strlen(id);

    if (!n || n >= AU_ID_MAX) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!(isalnum(c) || c == '-' || c == '_' || c == '.')) return 0;
    }
    return 1;
}

int
au_slot_valid(const char *slot) {
    size_t n = strlen(slot);

    if (!n || n >= AU_SLOT_MAX) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)slot[i];
        if (!(isalnum(c) || c == '-' || c == '_' || c == '.' || c == '/' ||
              c == '@'))
            return 0;
    }
    return 1;
}

int
au_parse_installed(const char *body, size_t n, au_item *out, int max,
                   int *count, int *truncated) {
    jspan root, items, el;
    jiter it;
    int   r;

    *count = 0;
    *truncated = 0;
    if (json_root(body, n, &root) || json_obj_get(root, "items", &items))
        return -1;

    json_iter(&it, items);
    while ((r = json_iter_next(&it, &el)) > 0) {
        char    kind[16], id[AU_ID_MAX];
        au_item *d;
        int     dup = 0;

        if (get_str(el, "kind", kind, sizeof(kind)) || strcmp(kind, "repo"))
            continue;
        if (get_str(el, "id", id, sizeof(id)) || !au_id_valid(id))
            continue;
        for (int i = 0; i < *count; i++)
            if (!strcmp(out[i].id, id)) dup = 1;
        if (dup) continue;
        if (*count >= max) { *truncated = 1; continue; }
        d = &out[(*count)++];
        memcpy(d->id, id, sizeof(d->id));
        if (get_str(el, "source_url", d->source_url, sizeof(d->source_url)))
            d->source_url[0] = '\0';
    }
    return r < 0 ? -1 : 0;
}

int
au_parse_status(const char *body, size_t n, au_slot *out, int max,
                int *count, char *err, size_t ecap) {
    jspan root, slots, el;
    jiter it;
    int   r;

    *count = 0;
    if (json_root(body, n, &root)) {
        set_err(err, ecap, "bad_response");
        return -1;
    }
    if (check_ok(root, err, ecap)) return -1;
    if (json_obj_get(root, "slots", &slots)) {
        set_err(err, ecap, "bad_response");
        return -1;
    }
    json_iter(&it, slots);
    while ((r = json_iter_next(&it, &el)) > 0) {
        char     kind[16];
        au_slot *d;

        char     key[AU_SLOT_MAX];
        int      dup = 0;

        if (get_str(el, "slot", key, sizeof(key))) continue;
        for (int i = 0; i < *count; i++)
            if (!strcmp(out[i].slot, key)) dup = 1;
        if (dup) continue;
        if (*count >= max) {
            set_err(err, ecap, "too_many_slots");
            return -1;
        }
        d = &out[*count];
        memset(d, 0, sizeof(*d));
        memcpy(d->slot, key, sizeof(key) < sizeof(d->slot) ? sizeof(key) : sizeof(d->slot));
        if (!get_str(el, "kind", kind, sizeof(kind)))
            d->is_repo = !strcmp(kind, "repo");
        get_str(el, "installed_version", d->installed, sizeof(d->installed));
        get_str(el, "latest_version", d->latest, sizeof(d->latest));
        get_str(el, "reason", d->reason, sizeof(d->reason));
        d->update_available = get_bool(el, "update_available");
        d->updatable = get_bool(el, "updatable");
        d->stale = get_bool(el, "stale");
        (*count)++;
    }
    if (r < 0) {
        set_err(err, ecap, "bad_response");
        return -1;
    }
    return 0;
}

int
au_parse_update(const char *body, size_t n, au_update *out, char *err,
                size_t ecap) {
    jspan root, v;
    int   b = 0;

    memset(out, 0, sizeof(*out));
    if (json_root(body, n, &root)) {
        set_err(err, ecap, "bad_response");
        return -1;
    }
    if (check_ok(root, err, ecap)) return -1;
    if (!json_obj_get(root, "updated", &v) && !json_bool(v, &b))
        out->updated = b;
    get_str(root, "slot", out->slot, sizeof(out->slot));
    get_str(root, "previous_version", out->previous, sizeof(out->previous));
    get_str(root, "version", out->version, sizeof(out->version));
    return 0;
}

int
au_should_update(const au_slot *s) {
    return s->is_repo && s->updatable && s->update_available && !s->stale &&
           au_slot_valid(s->slot);
}

int
au_urlencode(const char *in, char *out, size_t cap) {
    size_t o = 0;

    for (; *in; in++) {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c) || c == '.' || c == '-' || c == '_') {
            if (o + 1 >= cap) return -1;
            out[o++] = (char)c;
        } else {
            if (o + 3 >= cap) return -1;
            out[o++] = '%';
            out[o++] = "0123456789ABCDEF"[c >> 4];
            out[o++] = "0123456789ABCDEF"[c & 15];
        }
    }
    if (o >= cap) return -1;
    out[o] = '\0';
    return 0;
}

static int
list_has(const char ids[][AU_ID_MAX], int count, const char *id) {
    for (int i = 0; i < count; i++)
        if (!strcmp(id, ids[i])) return 1;
    return 0;
}

/* appends the ids found in v (len bytes) to ids */
static void
add_ids(const char *v, size_t len, char ids[][AU_ID_MAX], int *count,
        int *ignored, int *overflow) {
    size_t i = 0;

    while (i < len) {
        size_t start;
        char   tok[AU_ID_MAX];

        while (i < len && (isspace((unsigned char)v[i]) || v[i] == ',')) i++;
        start = i;
        while (i < len && !isspace((unsigned char)v[i]) && v[i] != ',') i++;
        if (i == start) break;
        if (i - start >= sizeof(tok)) { (*ignored)++; continue; }
        memcpy(tok, v + start, i - start);
        tok[i - start] = '\0';
        if (!au_id_valid(tok)) { (*ignored)++; continue; }
        if (list_has(ids, *count, tok)) continue;
        if (*count >= AU_MAX_SKIP) { (*ignored)++; *overflow = 1; continue; }
        memcpy(ids[*count], tok, strlen(tok) + 1);
        (*count)++;
    }
}

void
au_parse_config(const char *text, size_t n, au_config *c) {
    const char *p = text, *end = text + n;

    memset(c, 0, sizeof(*c));
    c->mode = AU_MODE_ALL;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        const char *le = eol ? eol : end, *hash, *eq, *ke, *vs;
        char        key[16];

        hash = memchr(p, '#', (size_t)(le - p));
        if (hash) le = hash;
        while (p < le && isspace((unsigned char)*p)) p++;
        while (le > p && isspace((unsigned char)le[-1])) le--;
        eq = p < le ? memchr(p, '=', (size_t)(le - p)) : NULL;
        if (p < le && !eq) {
            c->ignored++;
        } else if (eq) {
            size_t kl, vl;
            ke = eq;
            while (ke > p && isspace((unsigned char)ke[-1])) ke--;
            vs = eq + 1;
            while (vs < le && isspace((unsigned char)*vs)) vs++;
            kl = (size_t)(ke - p);
            vl = (size_t)(le - vs);
            if (kl >= sizeof(key)) kl = 0;
            for (size_t i = 0; i < kl; i++)
                key[i] = (char)tolower((unsigned char)p[i]);
            key[kl] = '\0';
            if (!strcmp(key, "mode")) {
                if (vl == 3 && !strncasecmp(vs, "all", 3)) c->mode = AU_MODE_ALL;
                else if (vl == 4 && !strncasecmp(vs, "only", 4)) c->mode = AU_MODE_ONLY;
                else c->mode = AU_MODE_INVALID;
            } else if (!strcmp(key, "skip")) {
                add_ids(vs, vl, c->skip, &c->nskip, &c->ignored, &c->overflow);
            } else if (!strcmp(key, "only")) {
                add_ids(vs, vl, c->only, &c->nonly, &c->ignored, &c->overflow);
            } else {
                c->ignored++;
            }
        }
        p = eol ? eol + 1 : end;
    }
}

au_verdict
au_check_allowed(const au_config *c, const char *id) {
    if (list_has(c->skip, c->nskip, id)) return AU_SKIPPED;
    if (c->mode == AU_MODE_ONLY && !list_has(c->only, c->nonly, id))
        return AU_NOT_LISTED;
    return AU_ALLOW;
}

static int
ci_prefix(const char *s, const char *end, const char *pre) {
    size_t n = strlen(pre);

    if ((size_t)(end - s) < n) return 0;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)s[i]) != pre[i]) return 0;
    return 1;
}

int
au_http_split(const char *raw, size_t n, int *status, const char **body,
              size_t *blen) {
    const char *end = raw + n, *p, *hdr_end = NULL;
    size_t      clen = 0;
    int         have_clen = 0, code;

    if (n < 12 || memcmp(raw, "HTTP/1.", 7) || raw[8] != ' ') return -1;
    if (!isdigit((unsigned char)raw[9]) || !isdigit((unsigned char)raw[10]) ||
        !isdigit((unsigned char)raw[11]))
        return -1;
    code = (raw[9] - '0') * 100 + (raw[10] - '0') * 10 + (raw[11] - '0');

    for (p = raw; p + 3 < end; p++)
        if (!memcmp(p, "\r\n\r\n", 4)) { hdr_end = p; break; }
    if (!hdr_end) return -1;

    /* header lines sit between the status line and hdr_end */
    p = memchr(raw, '\n', (size_t)(hdr_end - raw) + 1);
    while (p && p < hdr_end + 2) {
        const char *ls = p + 1;
        if (ci_prefix(ls, end, "transfer-encoding:")) return -1;
        if (ci_prefix(ls, end, "content-length:")) {
            const char *v = ls + 15;
            char        num[16];
            size_t      i = 0;
            while (v < end && (*v == ' ' || *v == '\t')) v++;
            while (v < end && isdigit((unsigned char)*v) && i < sizeof(num) - 1)
                num[i++] = *v++;
            num[i] = '\0';
            if (!i) return -1;
            clen = (size_t)strtoul(num, NULL, 10);
            have_clen = 1;
        }
        p = memchr(ls, '\n', (size_t)(end - ls));
    }

    *status = code;
    *body = hdr_end + 4;
    *blen = (size_t)(end - *body);
    if (have_clen) {
        if (clen > *blen) return -1; /* cut off */
        *blen = clen;
    }
    return 0;
}
