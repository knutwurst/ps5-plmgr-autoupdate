/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 *
 * Parsing of the Payload Manager's answers and the update decision.
 * No I/O in here, so it runs unchanged in the host tests.
 */
#ifndef AU_AU_H
#define AU_AU_H

#include <stddef.h>

#define AU_ID_MAX    64
#define AU_VER_MAX   64
#define AU_SLOT_MAX  128
#define AU_URL_MAX   256
#define AU_CODE_MAX  48
#define AU_MAX_ITEMS 128
#define AU_MAX_SKIP  64
#define AU_MAX_SLOTS 8

typedef struct {
    char id[AU_ID_MAX];
    char source_url[AU_URL_MAX];
} au_item;

typedef struct {
    char slot[AU_SLOT_MAX];
    char installed[AU_VER_MAX];
    char latest[AU_VER_MAX];
    char reason[AU_CODE_MAX];
    int  is_repo;
    int  update_available;
    int  updatable;
    int  stale;
} au_slot;

typedef struct {
    int  updated;
    char slot[AU_SLOT_MAX];
    char previous[AU_VER_MAX];
    char version[AU_VER_MAX];
} au_update;

/* /info: 0 = ok. *enabled is set when the reply parsed. */
int au_parse_info(const char *body, size_t n, int *enabled, char *version,
                  size_t vcap);

/* GET /list_payloads: collects catalog ids of "repo" items, once per id.
 * Items of other kinds, without an id or with an invalid id are ignored.
 * *truncated is set when more than max distinct ids exist. 0 = ok. */
int au_parse_installed(const char *body, size_t n, au_item *out, int max,
                       int *count, int *truncated);

/* GET /api/v1/status. 0 = ok:true. -1 = anything else, err gets the error
 * code (or "bad_response"). */
int au_parse_status(const char *body, size_t n, au_slot *out, int max,
                    int *count, char *err, size_t ecap);

/* POST /api/v1/update. 0 = ok:true. -1 = failure, err gets the error code. */
int au_parse_update(const char *body, size_t n, au_update *out, char *err,
                    size_t ecap);

/* the decision: only repo copies the manager says it can update, with a
 * fresh catalog, and a slot key that is safe to put into a URL */
int au_should_update(const au_slot *s);

int au_id_valid(const char *id);
int au_slot_valid(const char *slot);

/* percent-encodes everything except [A-Za-z0-9._-]. 0 = ok */
int au_urlencode(const char *in, char *out, size_t cap);

/* one catalog id per line, "#" starts a comment, blanks ignored, invalid
 * lines dropped. returns the number of ids stored */
int au_parse_skiplist(const char *text, size_t n,
                      char ids[][AU_ID_MAX], int max);

int au_is_skipped(const char *id, const char ids[][AU_ID_MAX], int count);

/* strip headers from a raw HTTP/1.x reply. 0 = ok. Refuses chunked bodies. */
int au_http_split(const char *raw, size_t n, int *status, const char **body,
                  size_t *blen);

#endif
